/* Mod scripts: Lua 5.4 in a sandbox, the `game` API (docs/MODDING.md),
 * actors drawn over the field, and the game's hook points
 * (scripting.h). Everything here is the port's own; the game's state is
 * only read and written through the same RAM the ported code uses. */
#include "mods/scripting.h"
#include "game/port.h"
#include "game/game.h"
#include "game/map.h"
#include "game/battle.h"
#include "game/overworld.h"
#include "game/ui_layer.h"
#include "engine/hw.h"
#include "gfx/render.h"
#include "game/enemy_art.h"
#include "mods/moddata.h"
#include "rom/rom.h"
#include <SDL3/SDL.h>
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* (MAX_SPRITES: the mods' own pictures, and two sizes of each enemy
 * group's, enemy_sprite.) */
enum { MAX_MODS = 32, MAX_SPRITES = 512, MAX_QUEUE = 16, MSG_LEN = 1001 };
/* Instructions one call into a script may run before it is stopped (a
 * script stuck in a loop must not hang the game), counted this many at a
 * time over every coroutine the call runs. */
#define CALL_BUDGET 20000000
#define BUDGET_STEP 10000

static lua_State *L;
static int s_mod_n;
static char s_mod_name[MAX_MODS][64], s_mod_dir[MAX_MODS][1024];
static int s_cur_mod = -1; /* the mod whose code is running */

/* Field state the hooks keep. */
static int s_live;   /* the party walks freely: actors move */
static int s_field;  /* the area is loaded: actors drawn */
static uint8_t s_queued_battle;
static char s_queued_msg[MAX_QUEUE][MSG_LEN];
static int s_msg_n;

typedef struct { int w, h, fw, fh, frames; uint32_t *px; } Sprite;
static Sprite s_sprites[MAX_SPRITES];
static int s_sprite_n;

/* ---- Calling into Lua ---------------------------------------------- */

static int s_spent; /* what this call has run */
static int s_calls; /* calls into a script under way (one inside another) */

/* Each Lua thread counts on its own: a coroutine takes this hook from the
 * thread that made it, and its count goes on from one resume to the next.
 * So the hook only adds up, and what is added up starts at 0 with each
 * call: a coroutine kept for the whole game isn't stopped for what it ran
 * in earlier ones. */
static void budget_hook(lua_State *l, lua_Debug *ar) {
    (void)ar;
    const int step = lua_gethookcount(l);
    s_spent += step;
    if (s_spent < CALL_BUDGET) {
        if (step != BUDGET_STEP) lua_sethook(l, budget_hook, LUA_MASKCOUNT, BUDGET_STEP);
        return;
    }
    /* Used up: every instruction from here on fails, so a loop around a
     * pcall ends too. */
    s_spent = CALL_BUDGET;
    lua_sethook(l, budget_hook, LUA_MASKCOUNT, 1);
    if (l != L) lua_sethook(L, budget_hook, LUA_MASKCOUNT, 1);
    luaL_where(l, 0); /* (the function running, not its caller) */
    lua_pushliteral(l, "the script ran too long (an endless loop?)");
    lua_concat(l, 2);
    lua_error(l);
}

static const char *mod_label(void) { return s_cur_mod >= 0 ? s_mod_name[s_cur_mod] : "script"; }

/* lua_pcall, within the budget of the call under way or its own. */
static int guarded(lua_State *l, int nargs, int nres) {
    if (!s_calls++) {
        s_spent = 0;
        lua_sethook(L, budget_hook, LUA_MASKCOUNT, BUDGET_STEP);
    }
    const int r = lua_pcall(l, nargs, nres, 0);
    if (!--s_calls) lua_sethook(L, NULL, 0, 0);
    return r;
}

/* An error's text (scripts may raise anything). */
static const char *error_text(lua_State *l) {
    const char *e = lua_tostring(l, -1);
    return e ? e : "an error that isn't text";
}

/* Calls the function on the stack below its nargs arguments; nres
 * results are left on success. 0 on error (logged, nothing left). */
static char s_error[256]; /* the last one */
static int pcall(int nargs, int nres) {
    if (guarded(L, nargs, nres) != LUA_OK) {
        snprintf(s_error, sizeof(s_error), "%s", error_text(L));
        fprintf(stderr, "[mods] %s: %s\n", mod_label(), error_text(L));
        lua_pop(L, 1);
        return 0;
    }
    return 1;
}

/* Handlers: registry table "handlers"[event] = { {fn, mod}, ... }. */
static int push_handlers(const char *event) {
    lua_getfield(L, LUA_REGISTRYINDEX, "pp_handlers");
    lua_getfield(L, -1, event);
    lua_remove(L, -2);
    if (lua_istable(L, -1)) return 1;
    lua_pop(L, 1);
    return 0;
}

/* Runs every handler of an event with `nargs` arguments pushed by push(),
 * and gives each one's first result to take() (which may stop the rest by
 * returning 1). */
typedef void (*PushArgs)(void *ud);
typedef int (*TakeResult)(void *ud);
static void fire(const char *event, int nargs, PushArgs push, int nres, TakeResult take, void *ud) {
    if (!L || !push_handlers(event)) return;
    const int t = lua_gettop(L);
    const lua_Integer n = luaL_len(L, t);
    for (lua_Integer i = 1; i <= n; i++) {
        lua_geti(L, t, i);
        lua_getfield(L, -1, "mod");
        s_cur_mod = (int)lua_tointeger(L, -1);
        lua_pop(L, 1);
        lua_getfield(L, -1, "fn");
        lua_remove(L, -2);
        if (push) push(ud);
        const int ok = pcall(nargs, nres);
        int stop = 0;
        if (ok) {
            if (take) stop = take(ud);
            lua_pop(L, nres);
        }
        s_cur_mod = -1;
        if (stop) break;
    }
    lua_settop(L, t - 1);
}

static void fire0(const char *event) { fire(event, 0, NULL, 0, NULL, NULL); }

/* ---- Sandbox ----------------------------------------------------------- */

static int l_print(lua_State *l) {
    const int n = lua_gettop(l);
    fprintf(stderr, "[%s]", mod_label());
    for (int i = 1; i <= n; i++) fprintf(stderr, " %s", luaL_tolstring(l, i, NULL)), lua_pop(l, 1);
    fputc('\n', stderr);
    return 0;
}

static void open_sandbox(void) {
    L = luaL_newstate();
    static const luaL_Reg libs[] = {
        { LUA_GNAME, luaopen_base }, { LUA_TABLIBNAME, luaopen_table }, { LUA_STRLIBNAME, luaopen_string },
        { LUA_MATHLIBNAME, luaopen_math }, { LUA_UTF8LIBNAME, luaopen_utf8 }, { LUA_COLIBNAME, luaopen_coroutine },
    };
    for (size_t i = 0; i < sizeof(libs) / sizeof(libs[0]); i++) {
        luaL_requiref(L, libs[i].name, libs[i].func, 1);
        lua_pop(L, 1);
    }
    /* No loading code or files from scripts. */
    static const char *const drop[] = { "dofile", "loadfile", "load", "require", "collectgarbage" };
    for (size_t i = 0; i < sizeof(drop) / sizeof(drop[0]); i++) {
        lua_pushnil(L);
        lua_setglobal(L, drop[i]);
    }
    lua_pushcfunction(L, l_print);
    lua_setglobal(L, "print");
    lua_newtable(L);
    lua_setfield(L, LUA_REGISTRYINDEX, "pp_handlers");
    lua_newtable(L);
    lua_setfield(L, LUA_REGISTRYINDEX, "pp_actors");
    /* Whose each actor is: [actor] = mod, for as long as it's in use. */
    lua_newtable(L);
    lua_createtable(L, 0, 1);
    lua_pushliteral(L, "k");
    lua_setfield(L, -2, "__mode");
    lua_setmetatable(L, -2);
    lua_setfield(L, LUA_REGISTRYINDEX, "pp_owners");
}

/* ---- The game API ------------------------------------------------------ */

static int l_on(lua_State *l) {
    const char *event = luaL_checkstring(l, 1);
    luaL_checktype(l, 2, LUA_TFUNCTION);
    lua_getfield(l, LUA_REGISTRYINDEX, "pp_handlers");
    if (lua_getfield(l, -1, event) != LUA_TTABLE) {
        lua_pop(l, 1);
        lua_newtable(l);
        lua_pushvalue(l, -1);
        lua_setfield(l, -3, event);
    }
    lua_createtable(l, 0, 2);
    lua_pushvalue(l, 2);
    lua_setfield(l, -2, "fn");
    lua_pushinteger(l, s_cur_mod);
    lua_setfield(l, -2, "mod");
    lua_seti(l, -2, luaL_len(l, -2) + 1);
    return 0;
}

/* The point under the party's feet in world pixels (player_x/y are the
 * screen's corner; the party is drawn 136, 120 in from it). */
static double party_x(void) { return rd16(RAM_player_x) / 4.0 + 136; }
static double party_y(void) { return rd16(RAM_player_y) / 4.0 + 120; }

static int l_party(lua_State *l) {
    lua_pushnumber(l, party_x());
    lua_pushnumber(l, party_y());
    return 2;
}

static int l_area(lua_State *l) {
    lua_pushinteger(l, g_ram[RAM_map_area]);
    return 1;
}

/* Whether the 16x16 cell at world pixel (x, y) can be walked onto: its
 * Map_TileProperties entry (GetMapTileProperty) blocks no quarter and is
 * not a solid cell ($10, refused in every direction by movement_check). */
static int walkable_at(double x, double y) {
    if (!(x >= 0 && y >= 0 && x < 16384 && y < 16384)) return 0; /* (nor NaN) */
    const MapTile t = map_tile_at((uint16_t)(x * 4), (uint16_t)(y * 4));
    const MapSector sec = map_sector_at((uint16_t)(x * 4), (uint16_t)(y * 4));
    const uint8_t ts = (t.metatile & 0x80) ? sec.ts2 : sec.ts1;
    const unsigned cpu = (((unsigned)(ts >> 1) + (CPU_Map_TileProperties >> 8)) << 8) | ((ts & 1u) << 7) | (t.metatile & 0x7fu);
    const uint8_t prop = rom_at(ROM_Map_TileProperties + (cpu - CPU_Map_TileProperties));
    return (prop & 0x1f) == 0;
}

static int l_walkable(lua_State *l) {
    lua_pushboolean(l, walkable_at(luaL_checknumber(l, 1), luaL_checknumber(l, 2)));
    return 1;
}

/* The enemy groups there are (0 is none): battles.txt's numbers. */
static int is_group(lua_Integer g) { return g > 0 && g < g_battle_count; }
static uint8_t group_arg(lua_State *l) {
    const lua_Integer g = luaL_checkinteger(l, 1);
    if (!is_group(g)) luaL_argerror(l, 1, lua_pushfstring(l, "enemy group 1-%d", g_battle_count - 1));
    return (uint8_t)g;
}

static int l_battle(lua_State *l) {
    s_queued_battle = group_arg(l);
    return 0;
}

static int l_message(lua_State *l) {
    const char *s = luaL_checkstring(l, 1);
    luaL_argcheck(l, strlen(s) < MSG_LEN, 1, "too long (at most 1000 characters)");
    if (s_msg_n < MAX_QUEUE) {
        snprintf(s_queued_msg[s_msg_n++], MSG_LEN, "%s", s);
    } else {
        static int told;
        if (!told++) fprintf(stderr, "[mods] %s: game.message: %d are waiting already, the rest are left out\n", mod_label(), MAX_QUEUE);
    }
    return 0;
}

static uint8_t all_bits(int bit) { return fixed_rd((uint16_t)(CPU_All_Bits + (bit & 7))); }

static int l_flag(lua_State *l) {
    const lua_Integer n = luaL_checkinteger(l, 1);
    luaL_argcheck(l, n >= 0 && n < 256, 1, "flag 0-255");
    lua_pushboolean(l, (g_wram[RAM_event_flags - 0x6000 + (n >> 3)] & all_bits((int)n)) != 0);
    return 1;
}

static int l_set_flag(lua_State *l) {
    const lua_Integer n = luaL_checkinteger(l, 1);
    luaL_argcheck(l, n >= 0 && n < 256, 1, "flag 0-255");
    uint8_t *b = &g_wram[RAM_event_flags - 0x6000 + (n >> 3)];
    if (lua_toboolean(l, 2)) *b |= all_bits((int)n);
    else *b &= (uint8_t)~all_bits((int)n);
    return 0;
}

static int l_money(lua_State *l) {
    lua_pushinteger(l, W(wallet_money) | (g_wram[CPU_wallet_money - 0x6000 + 1] << 8));
    return 1;
}

static int l_set_money(lua_State *l) {
    lua_Integer v = luaL_checkinteger(l, 1);
    if (v < 0) v = 0;
    if (v > 0xffff) v = 0xffff;
    W(wallet_money) = (uint8_t)v;
    g_wram[CPU_wallet_money - 0x6000 + 1] = (uint8_t)(v >> 8);
    return 0;
}

/* Raw memory, for what the API does not cover: RAM $0000-$07FF and the
 * cartridge RAM $6000-$7FFF (save data, objects, flags). */
static uint8_t *mem_at(lua_State *l, int arg) {
    const lua_Integer a = luaL_checkinteger(l, arg);
    if (a >= 0 && a < 0x800) return &g_ram[a];
    if (a >= 0x6000 && a < 0x8000) return &g_wram[a - 0x6000];
    luaL_argerror(l, arg, "address must be $0000-$07FF or $6000-$7FFF");
    return NULL;
}

static int l_read(lua_State *l) {
    lua_pushinteger(l, *mem_at(l, 1));
    return 1;
}

static int l_write(lua_State *l) {
    uint8_t *p = mem_at(l, 1);
    *p = (uint8_t)luaL_checkinteger(l, 2);
    return 0;
}

/* ---- The game's data (moddata.h) ------------------------------------
 * Read at any time; changed only while the script first runs (the game
 * reads its data as it goes, so a change later could land half-way). */

static int s_loading; /* a script's first run */

static void check_loading(lua_State *l) {
    if (!s_loading) luaL_error(l, "the game's data can only be changed while the mod loads (at the top of main.lua)");
}

static int table_id(lua_State *l, int t) {
    const lua_Integer id = luaL_checkinteger(l, 1);
    if (id < md_first(t) || id >= md_first(t) + md_count(t))
        luaL_error(l, "no such %s (%d-%d)", md_table_head(t), md_first(t), md_first(t) + md_count(t) - 1);
    return (int)id;
}

/* game.enemy(id), game.item(id): every field and the name, as a table. */
static int push_row(lua_State *l, int t) {
    const int id = table_id(l, t);
    char name[64];
    lua_createtable(l, 0, md_field_count(t) + 1);
    if (t == MD_ENEMY || t == MD_ITEM || t == MD_PSI) {
        md_name(t, id, name, sizeof(name));
        lua_pushstring(l, name);
        lua_setfield(l, -2, "name");
    }
    for (int f = 0; f < md_field_count(t); f++) {
        lua_pushinteger(l, md_get(t, id, f));
        lua_setfield(l, -2, md_field_name(t, f));
    }
    return 1;
}
static int l_enemy(lua_State *l) { return push_row(l, MD_ENEMY); }
static int l_item(lua_State *l) { return push_row(l, MD_ITEM); }
static int l_group(lua_State *l) { return push_row(l, MD_BATTLE); }
static int l_psi(lua_State *l) { return push_row(l, MD_PSI); }
static int l_growth(lua_State *l) { return push_row(l, MD_GROWTH); }
static int l_character(lua_State *l) { return push_row(l, MD_CHAR); }

/* game.set_enemy(id, {hp = 50, ...}): the fields given. */
static int set_row(lua_State *l, int t) {
    check_loading(l);
    const int id = table_id(l, t);
    luaL_checktype(l, 2, LUA_TTABLE);
    lua_pushnil(l);
    while (lua_next(l, 2)) {
        const char *k = lua_type(l, -2) == LUA_TSTRING ? lua_tostring(l, -2) : NULL;
        const char *e = NULL;
        if (!k) e = "fields are named";
        else if (!strcmp(k, "name")) e = md_set_name(t, id, luaL_checkstring(l, -1));
        else {
            const int f = md_field_find(t, k);
            if (f < 0) e = "no such field";
            else if (!lua_isinteger(l, -1)) e = "not a whole number";
            else {
                /* (long is 32 bits on Windows: nothing past it fits a field) */
                const lua_Integer v = lua_tointeger(l, -1);
                e = md_set(t, id, f, v < 0 || v > 0xffff ? -1 : (long)v);
            }
        }
        if (e) return luaL_error(l, "%s: %s", k ? k : "?", e);
        lua_pop(l, 1);
    }
    return 0;
}
static int l_set_enemy(lua_State *l) { return set_row(l, MD_ENEMY); }
static int l_set_item(lua_State *l) { return set_row(l, MD_ITEM); }
static int l_set_group(lua_State *l) { return set_row(l, MD_BATTLE); }
static int l_set_psi(lua_State *l) { return set_row(l, MD_PSI); }
static int l_set_growth(lua_State *l) { return set_row(l, MD_GROWTH); }
static int l_set_character(lua_State *l) { return set_row(l, MD_CHAR); }

/* A message by number or name (text.txt's headings). */
static int msg_arg(lua_State *l) {
    int id;
    if (lua_type(l, 1) == LUA_TNUMBER) {
        const lua_Integer n = luaL_checkinteger(l, 1);
        id = n >= 0 && n < g_msg_count ? (int)n : -1;
    } else {
        id = md_msg_find(luaL_checkstring(l, 1));
    }
    luaL_argcheck(l, id >= 0, 1, "no such message");
    return id;
}
static int l_text(lua_State *l) {
    static char t[8192];
    md_message(msg_arg(l), t, sizeof(t));
    lua_pushstring(l, t);
    return 1;
}
static int l_set_text(lua_State *l) {
    check_loading(l);
    const int id = msg_arg(l);
    const char *e = md_set_message(id, luaL_checkstring(l, 2));
    if (e) return luaL_error(l, "%s", e);
    return 0;
}

/* game.tile(bank, n): an 8x8 tile of CHR bank 0-31 (n 0-511) as 64
 * numbers 0-3, row by row; game.set_tile(bank, n, pixels). */
static void tile_args(lua_State *l, int *bank, int *n) {
    const lua_Integer b = luaL_checkinteger(l, 1), t = luaL_checkinteger(l, 2);
    luaL_argcheck(l, b >= 0 && b < 32, 1, "bank 0-31");
    luaL_argcheck(l, t >= 0 && t < 512, 2, "tile 0-511");
    *bank = (int)b;
    *n = (int)t;
}
static int l_tile(lua_State *l) {
    int b, n;
    tile_args(l, &b, &n);
    uint8_t px[64];
    md_tile(b, n, px);
    lua_createtable(l, 64, 0);
    for (int i = 0; i < 64; i++) {
        lua_pushinteger(l, px[i]);
        lua_rawseti(l, -2, i + 1);
    }
    return 1;
}
static int l_set_tile(lua_State *l) {
    check_loading(l);
    int b, n;
    tile_args(l, &b, &n);
    luaL_checktype(l, 3, LUA_TTABLE);
    uint8_t px[64];
    for (int i = 0; i < 64; i++) {
        int is_int = 0;
        lua_rawgeti(l, 3, i + 1);
        const lua_Integer v = lua_tointegerx(l, -1, &is_int);
        lua_pop(l, 1);
        if (!is_int || v < 0 || v > 3) return luaL_error(l, "pixel %d: 0-3", i + 1);
        px[i] = (uint8_t)v;
    }
    md_set_tile(b, n, px);
    return 0;
}

/* game.chunk(x, y): the map's chunk at chunk column x, row y (32-255). */
static int l_chunk(lua_State *l) {
    const int v = md_chunk((int)luaL_checkinteger(l, 1), (int)luaL_checkinteger(l, 2));
    if (v < 0) lua_pushnil(l);
    else lua_pushinteger(l, v);
    return 1;
}
static int l_set_chunk(lua_State *l) {
    check_loading(l);
    const char *e = md_set_chunk((int)luaL_checkinteger(l, 1), (int)luaL_checkinteger(l, 2), (int)luaL_checkinteger(l, 3));
    if (e) return luaL_error(l, "%s", e);
    return 0;
}

/* A path inside the mod's folder (no absolute paths, no "..").
 * Returns 0 when it is not. */
static int mod_path(int mod, const char *rel, char *out, size_t n) {
    if (mod < 0 || !rel[0] || rel[0] == '/' || rel[0] == '\\' || strchr(rel, ':') || strstr(rel, "..")) return 0;
    snprintf(out, n, "%s/%s", s_mod_dir[mod], rel);
    return 1;
}

/* game.sprite("file.png", frame_w, frame_h): a sprite sheet from the
 * mod's folder, cut into frames left to right, top to bottom. */
static int l_sprite(lua_State *l) {
    const char *file = luaL_checkstring(l, 1);
    char path[1200];
    if (!mod_path(s_cur_mod, file, path, sizeof(path))) return luaL_argerror(l, 1, "a file inside the mod's folder");
    if (s_sprite_n >= MAX_SPRITES) return luaL_error(l, "too many sprites (%d)", MAX_SPRITES);
    SDL_Surface *png = SDL_LoadPNG(path);
    if (!png) return luaL_error(l, "can't load %s: %s", file, SDL_GetError());
    SDL_Surface *s = SDL_ConvertSurface(png, SDL_PIXELFORMAT_ARGB8888);
    SDL_DestroySurface(png);
    if (!s) return luaL_error(l, "can't convert %s", file);
    Sprite *sp = &s_sprites[s_sprite_n];
    sp->w = s->w;
    sp->h = s->h;
    sp->fw = (int)luaL_optinteger(l, 2, s->w);
    sp->fh = (int)luaL_optinteger(l, 3, s->h);
    if (sp->fw <= 0 || sp->fw > sp->w) sp->fw = sp->w;
    if (sp->fh <= 0 || sp->fh > sp->h) sp->fh = sp->h;
    sp->frames = (sp->w / sp->fw) * (sp->h / sp->fh);
    sp->px = malloc((size_t)s->w * s->h * 4);
    if (!sp->px) { SDL_DestroySurface(s); return luaL_error(l, "out of memory"); }
    for (int y = 0; y < s->h; y++) memcpy(&sp->px[y * s->w], (uint8_t *)s->pixels + y * s->pitch, (size_t)s->w * 4);
    SDL_DestroySurface(s);
    lua_createtable(l, 0, 3);
    lua_pushinteger(l, s_sprite_n);
    lua_setfield(l, -2, "id");
    lua_pushinteger(l, sp->frames);
    lua_setfield(l, -2, "frames");
    lua_pushinteger(l, sp->fw);
    lua_setfield(l, -2, "width");
    lua_pushinteger(l, sp->fh);
    lua_setfield(l, -2, "height");
    s_sprite_n++;
    return 1;
}

/* game.enemy_sprite(group, scale): the group's first enemy as the battle
 * draws it (enemy_art.c), scaled by 1 (default) or 0.5. Each is made once
 * (asked for again, it's the same one), or a long game would run out of
 * sprites; not while the mods load, as one may still change the art. */
static int l_enemy_sprite(lua_State *l) {
    static int made[2][256]; /* [half][group]: its sprite + 1 */
    const uint8_t g = group_arg(l);
    const int half = luaL_optnumber(l, 2, 1.0) < 0.75;
    int id = made[half][g] - 1;
    if (id < 0) {
        static uint32_t art[ENEMY_ART_MAX * ENEMY_ART_MAX];
        int w, h;
        if (!enemy_art_for_group(g, art, &w, &h)) { lua_pushnil(l); return 1; }
        if (s_sprite_n >= MAX_SPRITES) return luaL_error(l, "too many sprites (%d)", MAX_SPRITES);
        const int ow = half ? (w + 1) / 2 : w, oh = half ? (h + 1) / 2 : h;
        Sprite *sp = &s_sprites[s_sprite_n];
        sp->px = malloc((size_t)ow * oh * 4);
        if (!sp->px) return luaL_error(l, "out of memory");
        for (int y = 0; y < oh; y++)
            for (int x = 0; x < ow; x++) sp->px[y * ow + x] = art[(half ? y * 2 : y) * ENEMY_ART_MAX + (half ? x * 2 : x)];
        sp->w = sp->fw = ow;
        sp->h = sp->fh = oh;
        sp->frames = 1;
        id = s_sprite_n++;
        if (!s_loading) made[half][g] = id + 1;
    }
    lua_createtable(l, 0, 4);
    lua_pushinteger(l, id);
    lua_setfield(l, -2, "id");
    lua_pushinteger(l, 1);
    lua_setfield(l, -2, "frames");
    lua_pushinteger(l, s_sprites[id].w);
    lua_setfield(l, -2, "width");
    lua_pushinteger(l, s_sprites[id].h);
    lua_setfield(l, -2, "height");
    return 1;
}

/* ---- Actors ------------------------------------------------------------ */
/* An actor is a Lua table in the registry list "pp_actors" with fields
 * x, y (world pixels, the point under its feet), sprite, frame, flip,
 * visible, area and removed, plus anything the script adds: it may have a
 * metatable too. The game's own mark on it (removed) is read and written
 * without that, and whose it is ("pp_owners") isn't in it. */

/* A field of the table at t as it is in it, pushed. Returns its type. */
static int own_field(lua_State *l, int t, const char *k) {
    t = lua_absindex(l, t);
    lua_pushstring(l, k);
    return lua_rawget(l, t);
}
/* Sets it to the value on top (popped). */
static void set_own(lua_State *l, int t, const char *k) {
    t = lua_absindex(l, t);
    lua_pushstring(l, k);
    lua_insert(l, -2);
    lua_rawset(l, t);
}
static int own_bool(lua_State *l, int t, const char *k) {
    own_field(l, t, k);
    const int v = lua_toboolean(l, -1);
    lua_pop(l, 1);
    return v;
}

/* The mod whose the actor at t is. */
static int owner_of(lua_State *l, int t) {
    t = lua_absindex(l, t);
    lua_getfield(l, LUA_REGISTRYINDEX, "pp_owners");
    lua_pushvalue(l, t);
    const int m = lua_rawget(l, -2) == LUA_TNUMBER ? (int)lua_tointeger(l, -1) : -1;
    lua_pop(l, 2);
    return m;
}

static int l_index(lua_State *l) {
    lua_gettable(l, 1);
    return 1;
}
/* A field as the script would read it, pushed: the actor's own, or what
 * its metatable gives. An __index that fails (a table strict about the
 * names it knows) is a field that isn't set: the game reads these outside
 * any call of the script's, where an error would end it. (s_cur_mod is the
 * actor's, for what an __index function calls.) */
static int actor_field(lua_State *l, int t, const char *k) {
    t = lua_absindex(l, t);
    const int type = own_field(l, t, k);
    if (type != LUA_TNIL || luaL_getmetafield(l, t, "__index") == LUA_TNIL) return type;
    lua_pop(l, 2);
    lua_pushcfunction(l, l_index);
    lua_pushvalue(l, t);
    lua_pushstring(l, k);
    if (guarded(l, 2, 1) != LUA_OK) {
        static char told[MAX_MODS + 1];
        if (!told[s_cur_mod + 1]++) fprintf(stderr, "[mods] %s: an actor's \"%s\", taken as not set: %s\n", mod_label(), k, error_text(l));
        lua_pop(l, 1);
        lua_pushnil(l);
    }
    return lua_type(l, -1);
}

static int l_actor_remove(lua_State *l) {
    luaL_checktype(l, 1, LUA_TTABLE);
    lua_pushboolean(l, 1);
    set_own(l, 1, "removed");
    return 0;
}

/* Puts an actor on the map: a new one, or one taken off before. */
static int l_spawn(lua_State *l) {
    luaL_checktype(l, 1, LUA_TTABLE);
    lua_settop(l, 1);
    if (actor_field(l, 1, "area") == LUA_TNIL) {
        lua_pushinteger(l, g_ram[RAM_map_area]);
        set_own(l, 1, "area");
    }
    if (actor_field(l, 1, "frame") == LUA_TNIL) {
        lua_pushinteger(l, 1);
        set_own(l, 1, "frame");
    }
    if (actor_field(l, 1, "visible") == LUA_TNIL) {
        lua_pushboolean(l, 1);
        set_own(l, 1, "visible");
    }
    lua_getfield(l, LUA_REGISTRYINDEX, "pp_owners");
    lua_pushvalue(l, 1);
    lua_pushinteger(l, s_cur_mod);
    lua_rawset(l, -3);
    lua_pop(l, 1);
    lua_pushcfunction(l, l_actor_remove);
    set_own(l, 1, "remove");
    lua_pushnil(l);
    set_own(l, 1, "removed");
    /* Not twice in the list (one just taken off is in it until the next
     * step). */
    lua_getfield(l, LUA_REGISTRYINDEX, "pp_actors");
    const lua_Integer n = luaL_len(l, -1);
    int listed = 0;
    for (lua_Integer i = 1; i <= n && !listed; i++) {
        lua_rawgeti(l, -1, i);
        listed = lua_rawequal(l, -1, 1);
        lua_pop(l, 1);
    }
    if (!listed) {
        lua_pushvalue(l, 1);
        lua_rawseti(l, -2, n + 1);
    }
    lua_settop(l, 1);
    return 1;
}

/* Drops removed actors from the list. Only between steps: scripting_draw
 * and touches go through it, and scripts may run on the way. */
static void sweep_actors(void) {
    lua_getfield(L, LUA_REGISTRYINDEX, "pp_actors");
    const lua_Integer n = luaL_len(L, -1);
    lua_Integer w = 1;
    for (lua_Integer i = 1; i <= n; i++) {
        lua_rawgeti(L, -1, i);
        if (own_bool(L, -1, "removed")) lua_pop(L, 1);
        else lua_rawseti(L, -2, w++);
    }
    for (lua_Integer i = w; i <= n; i++) {
        lua_pushnil(L);
        lua_rawseti(L, -2, i);
    }
    lua_pop(L, 1);
}

static int l_actors(lua_State *l) {
    lua_newtable(l);
    lua_getfield(l, LUA_REGISTRYINDEX, "pp_actors");
    const lua_Integer n = luaL_len(l, -1);
    lua_Integer w = 1;
    for (lua_Integer i = 1; i <= n; i++) {
        lua_rawgeti(l, -1, i);
        if (own_bool(l, -1, "removed")) lua_pop(l, 1);
        else lua_rawseti(l, -3, w++);
    }
    lua_pop(l, 1);
    return 1;
}

static double num_field(int t, const char *k, double def) {
    actor_field(L, t, k);
    const double v = lua_isnumber(L, -1) ? lua_tonumber(L, -1) : def;
    lua_pop(L, 1);
    return v;
}

/* A number as an int; far off (or not a number at all): -1000000. */
static int to_int(double v) { return v > -1e6 && v < 1e6 ? (int)floor(v) : -1000000; }

static int bool_field(int t, const char *k) {
    actor_field(L, t, k);
    const int v = lua_toboolean(L, -1);
    lua_pop(L, 1);
    return v;
}

static int sprite_field(int t) {
    int id = -1;
    if (actor_field(L, t, "sprite") == LUA_TTABLE) {
        actor_field(L, -1, "id"); /* (a table around a sprite will do) */
        if (lua_isinteger(L, -1)) id = (int)lua_tointeger(L, -1);
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
    return id >= 0 && id < s_sprite_n ? id : -1;
}

static void blit(const Sprite *sp, int frame, int flip, int x0, int y0) {
    const int per_row = sp->w / sp->fw;
    if (frame < 0 || frame >= sp->frames) frame = 0;
    const int fx = (frame % per_row) * sp->fw, fy = (frame / per_row) * sp->fh;
    for (int y = 0; y < sp->fh; y++) {
        const int dy = y0 + y;
        if (dy < 0 || dy >= g_fb.h) continue;
        const uint32_t *row = &sp->px[(fy + y) * sp->w + fx];
        for (int x = 0; x < sp->fw; x++) {
            const int dx = x0 + x;
            if (dx < 0 || dx >= g_fb.w) continue;
            const uint32_t c = row[flip ? sp->fw - 1 - x : x];
            const unsigned a = c >> 24;
            if (a == 0) continue;
            uint32_t *d = &g_fb.px[dy * g_fb.w + dx];
            if (a == 255) { *d = c; continue; }
            const uint32_t s = *d;
            const unsigned r = (((c >> 16) & 255) * a + ((s >> 16) & 255) * (255 - a)) / 255;
            const unsigned g = (((c >> 8) & 255) * a + ((s >> 8) & 255) * (255 - a)) / 255;
            const unsigned b = ((c & 255) * a + (s & 255) * (255 - a)) / 255;
            *d = 0xff000000u | (r << 16) | (g << 8) | b;
        }
    }
}

/* The map can't be seen: a battle's flash, or all of its colours (and the
 * text's) are one: faded out, or PSI Teleport's plain screen. */
static int blank_screen(void) {
    if (g_swirl_progress == 0x7fff) return 1;
    for (int i = 1; i < 14; i++)
        if (g_hw.palette[i] != g_hw.palette[0]) return 0;
    return 1;
}

void scripting_draw(int off, uint16_t cx, uint16_t cy) {
    if (!L || !s_field || blank_screen()) return;
    lua_getfield(L, LUA_REGISTRYINDEX, "pp_actors");
    const int t = lua_gettop(L);
    const lua_Integer n = luaL_len(L, t);
    const int area = g_ram[RAM_map_area];
    for (lua_Integer i = 1; i <= n; i++) {
        lua_rawgeti(L, t, i);
        const int a = lua_gettop(L);
        s_cur_mod = owner_of(L, a);
        if (!own_bool(L, a, "removed") && bool_field(a, "visible") && to_int(num_field(a, "area", -1)) == area) {
            const int id = sprite_field(a);
            if (id >= 0) {
                const Sprite *sp = &s_sprites[id];
                /* An actor's (x, y) is its feet point, the frame centred on
                 * it; the camera (field_camera) is the screen's corner. */
                const double x = num_field(a, "x", 0), y = num_field(a, "y", 0);
                const int sx = off + to_int(x - cx / 4.0), sy = to_int(y - cy / 4.0);
                blit(sp, to_int(num_field(a, "frame", 1)) - 1, bool_field(a, "flip"), sx - sp->fw / 2, sy - sp->fh);
            }
        }
        s_cur_mod = -1;
        lua_settop(L, t);
    }
    lua_pop(L, 1);
}

/* ---- Loading ------------------------------------------------------------- */

static void register_api(void) {
    static const luaL_Reg api[] = {
        { "on", l_on }, { "party", l_party }, { "area", l_area }, { "walkable", l_walkable },
        { "battle", l_battle }, { "message", l_message }, { "flag", l_flag }, { "set_flag", l_set_flag },
        { "money", l_money }, { "set_money", l_set_money }, { "read", l_read }, { "write", l_write },
        { "sprite", l_sprite }, { "enemy_sprite", l_enemy_sprite }, { "spawn", l_spawn }, { "actors", l_actors },
        { "enemy", l_enemy }, { "set_enemy", l_set_enemy }, { "item", l_item }, { "set_item", l_set_item },
        { "text", l_text }, { "set_text", l_set_text }, { "tile", l_tile }, { "set_tile", l_set_tile },
        { "chunk", l_chunk }, { "set_chunk", l_set_chunk }, { "group", l_group }, { "set_group", l_set_group },
        { "psi", l_psi }, { "set_psi", l_set_psi }, { "growth", l_growth }, { "set_growth", l_set_growth },
        { "character", l_character }, { "set_character", l_set_character }, { NULL, NULL },
    };
    luaL_newlib(L, api);
    lua_setglobal(L, "game");
}

int scripting_active(void) { return s_mod_n > 0; }

/* luaL_loadfilex, for a UTF-8 path (its fopen isn't, on Windows): text
 * only; a UTF-8 mark at the start and a first line of # are skipped. */
static int load_script(const char *path) {
    size_t n = 0;
    char *text = SDL_LoadFile(path, &n);
    if (!text) { lua_pushfstring(L, "cannot open %s", path); return LUA_ERRFILE; }
    size_t at = n >= 3 && !memcmp(text, "\xef\xbb\xbf", 3) ? 3 : 0;
    if (text[at] == '#') while (at < n && text[at] != '\n') at++;
    char name[2048 + 8];
    snprintf(name, sizeof(name), "@%s", path);
    const int r = luaL_loadbufferx(L, text + at, n - at, name, "t");
    SDL_free(text);
    return r;
}

/* The error in s_error as Settings has room for it: from the script's own
 * name on ("main.lua:3: ..."), without the folders before it. */
static const char *short_error(const char *script_path) {
    const char *f = script_path + strlen(script_path);
    while (f > script_path && f[-1] != '/' && f[-1] != '\\') f--;
    const char *e = strstr(s_error, f);
    return e && e[strlen(f)] == ':' ? e : s_error;
}

const char *scripting_load(const char *mod_name, const char *dir, const char *script_path) {
    if (s_mod_n >= MAX_MODS) return "Too many scripts";
    if (!L) {
        open_sandbox();
        register_api();
    }
    const int m = s_mod_n++;
    snprintf(s_mod_name[m], sizeof(s_mod_name[m]), "%s", mod_name);
    snprintf(s_mod_dir[m], sizeof(s_mod_dir[m]), "%s", dir);
    s_cur_mod = m;
    if (load_script(script_path) != LUA_OK) {
        snprintf(s_error, sizeof(s_error), "%s", error_text(L));
        fprintf(stderr, "[mods] %s: %s\n", mod_name, error_text(L));
        lua_pop(L, 1);
        s_cur_mod = -1;
        return short_error(script_path);
    }
    /* Its own globals, falling back to the shared ones. */
    lua_newtable(L);
    lua_createtable(L, 0, 1);
    lua_pushglobaltable(L);
    lua_setfield(L, -2, "__index");
    lua_setmetatable(L, -2);
    lua_setupvalue(L, -2, 1);
    s_loading = 1;
    const int ok = pcall(0, 0);
    if (ok) fprintf(stderr, "[mods] %s: script loaded\n", mod_name);
    s_loading = 0;
    s_cur_mod = -1;
    return ok ? NULL : short_error(script_path);
}

/* ---- Hooks ----------------------------------------------------------- */

typedef struct { int group; } Enc; /* a group or area number for handlers */
static void push_group(void *ud) { lua_pushinteger(L, ((Enc *)ud)->group); }

void scripting_reset(void) {
    s_live = s_field = 0;
    s_queued_battle = 0;
    s_msg_n = 0;
    if (!L) return;
    lua_newtable(L);
    lua_setfield(L, LUA_REGISTRYINDEX, "pp_actors");
    fire0("reset");
}

void scripting_frame(void) {
    if (!L || !s_live) return;
    fire0("frame");
}

void scripting_leave_area(void) { s_field = 0; }

void scripting_area(void) {
    s_field = 1;
    if (!L) return;
    Enc a = { g_ram[RAM_map_area] };
    fire("area", 1, push_group, 0, NULL, &a);
}

void scripting_pause(void) { s_live = 0; }

/* Touches: an actor of this area whose feet are within 12 pixels of the
 * party's, given to its own mod's handlers. (Theirs may take actors off:
 * they stay in the list, marked, until sweep_actors.) */
static void touches(void) {
    const double px = party_x(), py = party_y();
    const int area = g_ram[RAM_map_area];
    lua_getfield(L, LUA_REGISTRYINDEX, "pp_actors");
    const int t = lua_gettop(L);
    const lua_Integer n = luaL_len(L, t);
    for (lua_Integer i = 1; i <= n; i++) {
        lua_rawgeti(L, t, i);
        const int a = lua_gettop(L), mod = owner_of(L, a);
        s_cur_mod = mod;
        if (!own_bool(L, a, "removed") && to_int(num_field(a, "area", -1)) == area &&
            fabs(num_field(a, "x", -1e9) - px) < 12 && fabs(num_field(a, "y", -1e9) - py) < 12 && push_handlers("touch")) {
            const int h = lua_gettop(L);
            const lua_Integer hn = luaL_len(L, h);
            for (lua_Integer k = 1; k <= hn; k++) {
                lua_geti(L, h, k);
                lua_getfield(L, -1, "mod");
                const lua_Integer of = lua_tointeger(L, -1);
                lua_pop(L, 1);
                if (of != mod) { lua_pop(L, 1); continue; }
                lua_getfield(L, -1, "fn");
                lua_remove(L, -2);
                lua_pushvalue(L, a);
                pcall(1, 0);
            }
        }
        s_cur_mod = -1;
        lua_settop(L, t);
    }
    lua_pop(L, 1);
}

void scripting_step(int free_walk) {
    s_field = 1;
    if (!L) return;
    fire0("step");
    if (!free_walk) return;
    touches();
    sweep_actors();
    if (VER_JP) s_msg_n = 0; /* messages are written in the US font */
    for (int i = 0; i < s_msg_n; i++) ScriptMessage(s_queued_msg[i]);
    s_msg_n = 0;
    if (s_queued_battle && !g_ram[RAM_enemy_group]) {
        g_ram[RAM_enemy_group] = s_queued_battle;
        g_battle_random = 1;
    }
    s_queued_battle = 0;
    s_live = !g_ram[RAM_enemy_group];
}

/* A handler's number, rounded down and at most max: scripts work these out
 * (exp * 1.5), so a fraction is fine. -1 when it isn't one, or is
 * negative. */
static long number_result(int idx, long max) {
    if (lua_type(L, idx) != LUA_TNUMBER) return -1;
    const double v = floor(lua_tonumber(L, idx));
    return v >= 0 ? v < max ? (long)v : max : -1; /* (NaN is neither) */
}

/* Encounter: handlers get the group; false cancels, a number replaces it. */
static int take_encounter(void *ud) {
    Enc *e = ud;
    if (lua_isboolean(L, -1) && !lua_toboolean(L, -1)) { e->group = 0; return 1; }
    if (lua_type(L, -1) == LUA_TNUMBER) {
        const long g = number_result(-1, 0xffff);
        if (g && !is_group(g)) {
            fprintf(stderr, "[mods] %s: encounter: there's no enemy group %s (1-%d)\n", mod_label(), lua_tostring(L, -1), g_battle_count - 1);
            return 0;
        }
        e->group = (int)g;
        return e->group == 0;
    }
    return 0;
}

uint8_t scripting_encounter(uint8_t group) {
    if (!L || !group) return group;
    Enc e = { group };
    fire("encounter", 1, push_group, 1, take_encounter, &e);
    return (uint8_t)e.group;
}

/* (Actors stay on the map until the battle covers it.) */
void scripting_battle_start(uint8_t group) {
    s_live = 0;
    if (!L) return;
    Enc e = { group };
    fire("battle_start", 1, push_group, 0, NULL, &e);
}

typedef struct { int group, lost; } End;
static void push_end(void *ud) {
    lua_pushinteger(L, ((End *)ud)->group);
    lua_pushstring(L, ((End *)ud)->lost ? "lost" : "won");
}

void scripting_battle_end(uint8_t group, int lost) {
    if (lost) s_field = 0; /* another area next (field_loop.c's lost_to_area) */
    if (!L) return;
    End e = { group, lost };
    fire("battle_end", 2, push_end, 0, NULL, &e);
}

typedef struct { int enemy; unsigned exp, money; } Kill;
static void push_kill(void *ud) {
    Kill *k = ud;
    lua_pushinteger(L, k->enemy);
    lua_pushinteger(L, k->exp);
    lua_pushinteger(L, k->money);
}
static int take_kill(void *ud) {
    Kill *k = ud;
    /* Results: exp, money (either may be nil to keep it). */
    const long exp = number_result(-2, 0xffffff), money = number_result(-1, 0xffff);
    if (exp >= 0) k->exp = (unsigned)exp;
    if (money >= 0) k->money = (unsigned)money;
    return 0;
}

void scripting_enemy_defeated(uint8_t enemy, unsigned *exp, unsigned *money) {
    if (!L) return;
    Kill k = { enemy, *exp, *money };
    fire("enemy_defeated", 3, push_kill, 2, take_kill, &k);
    *exp = k.exp > 0xffffff ? 0xffffff : k.exp;
    *money = k.money > 0xffff ? 0xffff : k.money;
}
