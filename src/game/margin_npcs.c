/* Widescreen: NPCs of neighbouring map areas in the margins.
 *
 * The game keeps one object list per map area, and the list entries share
 * the object slots: when the player walks into another area, slot i is
 * re-initialised with that area's entry i. So an NPC of the next area does
 * not exist until the player crosses into it. At 4:3 that is out of sight;
 * in the wider view it popped in.
 *
 * Here those NPCs are kept as shadow records outside the game's memory.
 * They are created and ticked by the game's own object code, run in a
 * sandbox: all RAM, WRAM and banks are saved and restored around it, so
 * the game (its RNG included) is not affected. When the player enters the
 * area, the real object takes over the shadow's position and facing.
 *
 * Shadows are only drawn in the wide margins: inside the 4:3 picture the
 * original shows only this area's objects, and another area can list the
 * same person elsewhere (Ninten's house lists Mom and Minnie per area), so
 * a shadow there would be a second copy.
 *
 * The game's window (B31_01d4) is also only as tall as the screen, so an
 * NPC above or below it sleeps and appeared only once part of it was
 * already in view (a TV's overscan hid that). This area's sleeping objects
 * in view are drawn where they stand. */
#include "game/margin_npcs.h"
#include "game/port.h"
#include "game/field.h"
#include "game/ui_layer.h"
#include "engine/nmi.h"
#include "gfx/render.h"
#include "game/run.h"
#include <string.h>

#define MAX_SHADOWS 24
#define SLOT_BASE (RAM_object_memory + 0x80)

typedef struct Shadow {
    uint8_t used, seen, area, index;
    uint8_t handed;            /* the real object took over; shown until drawn */
    unsigned handed_until;
    uint16_t data;
    uint8_t rec[32];
    uint16_t prev_x, prev_y;   /* position before the last tick */
    unsigned tick_frame, glide; /* when it was last ticked; frames to glide */
    uint8_t run_half;          /* Running: Fixed: halfway through a move */
} Shadow;

static Shadow s_sh[MAX_SHADOWS];
static unsigned s_step_frame, s_step_len = 16;
unsigned g_margin_frame;   /* NMI count, for interpolation */

/* The shadows' own random numbers: the game's state is restored after
 * each sandboxed tick, so they cannot advance it. */
static uint8_t s_rng[2] = { 0x31, 0x7a };

static uint8_t s_ram[sizeof(g_ram)], s_wram[sizeof(g_wram)], s_bank[8], s_ticked[44];

static void sandbox_enter(void) {
    memcpy(s_ticked, g_obj_ticked, sizeof(s_ticked));
    memcpy(s_ram, g_ram, sizeof(g_ram));
    memcpy(s_wram, g_wram, sizeof(g_wram));
    memcpy(s_bank, g_hw.bank, sizeof(s_bank));
}
static void sandbox_leave(void) {
    memcpy(g_obj_ticked, s_ticked, sizeof(s_ticked));
    memcpy(g_ram, s_ram, sizeof(g_ram));
    memcpy(g_wram, s_wram, sizeof(g_wram));
    memcpy(g_hw.bank, s_bank, sizeof(s_bank));
}

/* The object list bank and index for an area (SetObjectBank). */
static uint8_t list_bank(uint8_t area, uint8_t *i) {
    if (area >= 0x2b) { *i = (uint8_t)(area - 0x2b); return 0x12; }
    if (area >= 0x1a) { *i = (uint8_t)(area - 0x1a); return 0x11; }
    *i = area;
    return 0x10;
}
static uint8_t brd(uint8_t bank, uint16_t a) {
    return a >= 0xc000 ? cpu_read(a) : prg8(bank, a);
}
static uint16_t brd16(uint8_t bank, uint16_t a) {
    return (uint16_t)(brd(bank, a) | (brd(bank, (uint16_t)(a + 1)) << 8));
}

/* NPC behaviours that are safe to run here: stationary, wandering and
 * spinning NPCs and their flag-checking variants. */
static int npc_type(uint8_t t) {
    t &= 0x3f;
    return (t >= 0x10 && t <= 0x17) || t == 0x22;
}

/* The same window the game uses to keep objects awake (B31_01d4). */
static int in_window(uint16_t x, uint16_t y) {
    if ((uint16_t)(y - ZW(player_y)) > 0x3c0) return 0;
    const uint16_t e = (uint16_t)(g_ws_extra_cells * 0x40);
    return (uint16_t)(x - (uint16_t)(ZW(player_x) - 0x40 - e)) <= 0x480 + 2 * e;
}

/* Where an object's sprite can be in view: the window a cell further up
 * and down, and as wide as the whole picture, a cell to spare. */
static int in_view(uint16_t x, uint16_t y) {
    if ((uint16_t)(y - (uint16_t)(ZW(player_y) - 0x40)) > 0x3c0 + 0x80) return 0;
    const uint16_t e = (uint16_t)((g_ws_requested_cells + 1) * 0x40);
    return (uint16_t)(x - (uint16_t)(ZW(player_x) - 0x40 - e)) <= 0x480 + 2 * e;
}

static int is_real(uint8_t area, uint16_t data) {
    for (int i = 0; i < 0x28; i++) {
        const uint8_t *o = &g_wram[SLOT_BASE - 0x6000 + i * 32];
        if ((o[0] & 0x3f) && o[1] == area && (o[2] | (o[3] << 8)) == data) return 1;
    }
    return 0;
}

static Shadow *find(uint8_t area, uint8_t index) {
    for (int i = 0; i < MAX_SHADOWS; i++)
        if (s_sh[i].used && !s_sh[i].handed && s_sh[i].area == area && s_sh[i].index == index) return &s_sh[i];
    return 0;
}

/* Run fn on the shadow's record in its own slot, as its own area. */
static void run_in_slot(Shadow *s, int init) {
    const uint16_t slot = (uint16_t)(SLOT_BASE + s->index * 32);
    sandbox_enter();
    if (!init) memcpy(&g_wram[slot - 0x6000], s->rec, 32);
    Z(random_num) = s_rng[0];
    Z1(random_num) = s_rng[1];
    Z(map_area) = s->area;
    ZW_SET(object_pointer, slot);
    ZW_SET(object_data, s->data);
    if (init) {
        Z(UNK_37) = 2;
        SetObjectBank(s->area);
        InitializeObject();
    } else {
        const uint8_t t = s->rec[0];
        if (t && !(t & 0x80)) {
            Z(UNK_36) = (uint8_t)(0x28 - s->index); /* the tick loop's stamp */
            TickObject(t);
            B30_1ef9();
        }
    }
    memcpy(s->rec, &g_wram[slot - 0x6000], 32);
    s_rng[0] = Z(random_num);
    s_rng[1] = Z1(random_num);
    sandbox_leave();
}

void margin_npcs_step(void) {
    s_step_len = g_margin_frame - s_step_frame;
    if (s_step_len < 1 || s_step_len > 64) s_step_len = 16;
    s_step_frame = g_margin_frame;
    for (int i = 0; i < MAX_SHADOWS; i++) s_sh[i].seen = s_sh[i].handed;
    if (!g_ws_extra_cells) {
        memset(s_sh, 0, sizeof(s_sh));
        return;
    }
    const uint8_t here = Z(map_area);
    for (uint8_t area = 0; area < 0x40; area++) {
        if (area == here) continue;
        uint8_t li;
        const uint8_t bank = list_bank(area, &li);
        uint16_t list = brd16(bank, (uint16_t)(0x8000 + li * 2));
        for (uint8_t idx = 0; idx < 0x28; idx++, list = (uint16_t)(list + 2)) {
            if (!brd(bank, (uint16_t)(list + 1))) break;
            const uint16_t data = brd16(bank, list);
            const uint8_t d0 = brd(bank, data);
            if (!npc_type(d0)) continue;
            const uint16_t x = (uint16_t)((d0 & 0xc0) | (brd(bank, (uint16_t)(data + 1)) << 8));
            const uint16_t y = (uint16_t)((brd(bank, (uint16_t)(data + 2)) & 0xc0) |
                                          (brd(bank, (uint16_t)(data + 3)) << 8));
            Shadow *s = find(area, idx);
            if (s && s->handed) continue;
            /* Judge by where it is now once it exists. */
            const uint16_t cx = s ? (uint16_t)(s->rec[OBJM_XPOS] | (s->rec[OBJM_XPOS + 1] << 8)) : x;
            const uint16_t cy = s ? (uint16_t)(s->rec[OBJM_YPOS] | (s->rec[OBJM_YPOS + 1] << 8)) : y;
            if (!in_window(cx, cy) || is_real(area, data)) continue;
            if (!s) {
                for (int i = 0; i < MAX_SHADOWS && !s; i++) if (!s_sh[i].used) s = &s_sh[i];
                if (!s) continue;
                memset(s, 0, sizeof(*s));
                s->used = 1;
                s->area = area;
                s->index = idx;
                s->data = data;
                run_in_slot(s, 1);
            }
            s->seen = 1;
            /* Running: Fixed: like the real NPCs, a new step only every
             * other running step, glided over both. */
            if (g_run_fixed_active && s->run_half) { s->run_half = 0; continue; }
            s->run_half = (uint8_t)(g_run_fixed_active != 0);
            s->prev_x = (uint16_t)(s->rec[OBJM_XPOS] | (s->rec[OBJM_XPOS + 1] << 8));
            s->prev_y = (uint16_t)(s->rec[OBJM_YPOS] | (s->rec[OBJM_YPOS + 1] << 8));
            s->tick_frame = g_margin_frame;
            s->glide = g_run_fixed_active ? s_step_len * 2 : s_step_len;
            run_in_slot(s, 0);
            if (!s->rec[0]) s->used = 0; /* despawned by its story flag */
        }
    }
    for (int i = 0; i < MAX_SHADOWS; i++) if (!s_sh[i].seen) s_sh[i].used = 0;
}

void margin_npcs_handoff(uint8_t index) {
    Shadow *s = find(Z(map_area), index);
    if (!s) return;
    /* Keep showing it until the game first draws the real one. */
    s->handed = 1;
    s->handed_until = g_margin_frame + 30;
    if ((uint16_t)(s->rec[2] | (s->rec[3] << 8)) != (uint16_t)(OBJ_RD(OBJM_DATA_PTR) | (OBJ_RD(OBJM_DATA_PTR + 1) << 8)))
        return;
    /* Continue from where the player saw it. */
    OBJ_WR(OBJM_DIRECTION, s->rec[OBJM_DIRECTION]);
    OBJ_WR16(OBJM_SPRITE_BASE, s->rec[OBJM_SPRITE_BASE] | (s->rec[OBJM_SPRITE_BASE + 1] << 8));
    OBJ_WR16(OBJM_SPRITE, s->rec[OBJM_SPRITE] | (s->rec[OBJM_SPRITE + 1] << 8));
    OBJ_WR(OBJM_TILES, s->rec[OBJM_TILES]);
    const uint16_t x = (uint16_t)(s->rec[OBJM_XPOS] | (s->rec[OBJM_XPOS + 1] << 8));
    const uint16_t y = (uint16_t)(s->rec[OBJM_YPOS] | (s->rec[OBJM_YPOS + 1] << 8));
    if (x != OBJ_RD16(OBJM_XPOS) || y != OBJ_RD16(OBJM_YPOS)) {
        OBJ_WR16(OBJM_XPOS, x);
        OBJ_WR16(OBJM_YPOS, y);
        ZW_SET(UNK_AA, x);
        ZW_SET(UNK_AC, y);
        B30_155d();
        OBJ_WR(OBJM_COL_OFFSET, Z(UNK_A1));
        OBJ_WR(OBJM_COL_POINTER, Z(UNK_A6));
        OBJ_WR(OBJM_COL_POINTER + 1, Z1(UNK_A6));
    }
}

/* The sprite pieces of an object record at screen position sx, sy. */
static int emit_record(MarginPiece *out, int n, int max, const uint8_t *rec, int sx, int sy, uint8_t page,
                       uint8_t id) {
    const uint8_t tiles = rec[OBJM_TILES];
    uint8_t count = tiles & 0x3f;
    uint16_t sp = (uint16_t)(rec[OBJM_SPRITE] | (rec[OBJM_SPRITE + 1] << 8));
    if (!sp) sp = (uint16_t)(rec[OBJM_SPRITE_BASE] | (rec[OBJM_SPRITE_BASE + 1] << 8));
    const uint16_t def = (uint16_t)(sp + ((tiles & 0x40) ? 4 : 0));
    const uint16_t tp = brd16(0x15, def);
    const uint8_t base = brd(0x15, (uint16_t)(def + 2));
    const uint8_t pals = brd(0x15, (uint16_t)(def + 3));
    for (uint8_t y = 0; count--; y = (uint8_t)(y + 4)) {
        if (n >= max) return n;
        const int8_t px = (int8_t)brd(0x15, (uint16_t)(tp + y));
        const int8_t py = (int8_t)brd(0x15, (uint16_t)(tp + y + 1));
        const uint8_t rattr = brd(0x15, (uint16_t)(tp + y + 2));
        const uint8_t rtile = brd(0x15, (uint16_t)(tp + y + 3));
        uint8_t pal = pals;
        if (rattr & 1) pal >>= 2;
        if (rattr & 2) pal >>= 4;
        const uint8_t attr = (uint8_t)((rattr & 0xfc) | (pal & 3));
        MarginPiece *m = &out[n++];
        m->x = sx + px;
        m->y = sy + py;
        m->tile = (uint8_t)(((attr & 0x10) ? base : 0) + rtile);
        m->attr = attr;
        m->page = page;
        m->id = id;
    }
    return n;
}

/* CheckObjectNoSpawn without its side effect: 1 if the object's story
 * flag hides it (types that check one). */
static int sleeping_hidden(const uint8_t *o) {
    const uint8_t t = o[0] & 0x3f;
    if (!((t >= 0x14 && t <= 0x17) || (t >= 0x1c && t <= 0x1f) || t == 0x21 || t == 0x2d)) return 0;
    uint8_t li;
    const uint8_t bank = list_bank(o[OBJM_AREA], &li);
    const uint16_t od = (uint16_t)(o[OBJM_DATA_PTR] | (o[OBJM_DATA_PTR + 1] << 8));
    const uint8_t y = o[OBJM_BITFIELD1] & 0x0f;
    const uint8_t mode = brd(bank, (uint16_t)(od + y));
    if (mode != 5 && mode != 6) return 0;
    const uint8_t d = brd(bank, (uint16_t)(od + y + 1));
    const int set = (g_wram[RAM_event_flags - 0x6000 + (d >> 3)] & fixed_rd((uint16_t)(CPU_All_Bits + (d & 7)))) != 0;
    return mode == 5 ? set : !set;
}

/* Never ticked: its sprite pointer is stale, so use the frame its first
 * tick would pick: B31_0577's facing frame for NPCs, OBJTICK_Present's
 * open or shut box, B31_0720's base for standing objects. 0 for other
 * types (not drawn). */
static int first_frame(uint8_t *rec) {
    const uint8_t t = rec[0] & 0x3f;
    uint16_t sp = (uint16_t)(rec[OBJM_SPRITE_BASE] | (rec[OBJM_SPRITE_BASE + 1] << 8));
    if ((t >= 0x10 && t <= 0x17) || t == 0x22) {
        sp = (uint16_t)(sp + fixed_rd((uint16_t)(CPU_xy_unknown + (uint8_t)((rec[OBJM_DIRECTION] << 3) + 4))));
    } else if (t == 0x20) {
        uint8_t li;
        const uint8_t bank = list_bank(rec[OBJM_AREA], &li);
        const uint16_t od = (uint16_t)(rec[OBJM_DATA_PTR] | (rec[OBJM_DATA_PTR + 1] << 8));
        const int c = (brd(bank, (uint16_t)(od + 6)) & 0x80) != 0; /* GetPresentFlag */
        const uint8_t d = brd(bank, (uint16_t)(od + 7));
        const uint8_t idx = (uint8_t)(((d >> 1) | (c << 7)) >> 2);
        if (g_wram[RAM_present_flags - 0x6000 + idx] & fixed_rd((uint16_t)(CPU_All_Bits + (d & 7)))) sp = (uint16_t)(sp + 4);
    } else if (!((t >= 0x18 && t <= 0x1f) || (t >= 0x23 && t <= 0x25) || t == 0x2d)) {
        return 0;
    }
    rec[OBJM_SPRITE] = (uint8_t)sp;
    rec[OBJM_SPRITE + 1] = (uint8_t)(sp >> 8);
    return 1;
}

/* A person this area already has: one of its objects uses the same sprite
 * definitions with the same NPC graphics page (AREA_CHR_TABLE). Another
 * area's copy of them is not shown (one Mom at a time). */
static int already_here(const uint8_t *rec, uint8_t area) {
    const uint8_t here = g_ram[RAM_map_area];
    if (cpu_read((uint16_t)(CPU_AREA_CHR_TABLE + area)) != cpu_read((uint16_t)(CPU_AREA_CHR_TABLE + here))) return 0;
    for (int i = 4; i < 44; i++) {
        const uint8_t *o = &g_wram[RAM_object_memory - 0x6000 + i * 32];
        if (!(o[0] & 0x3f) || o[OBJM_AREA] != here) continue;
        if (o[OBJM_SPRITE_BASE] == rec[OBJM_SPRITE_BASE] && o[OBJM_SPRITE_BASE + 1] == rec[OBJM_SPRITE_BASE + 1]) return 1;
    }
    return 0;
}

int margin_npcs_pieces(MarginPiece *out, int max, uint16_t cam_x, uint16_t cam_y) {
    int n = 0;
    if (!g_field_visible) return 0;
    for (int i = 0; i < MAX_SHADOWS; i++) {
        Shadow *s = &s_sh[i];
        const unsigned glide = s->glide ? s->glide : s_step_len;
        unsigned t = g_margin_frame - s->tick_frame;
        if (t > glide) t = glide;
        if (!s->used || !s->rec[0] || (s->rec[0] & 0x80)) continue;
        if (s->handed) {
            const uint8_t *o = &g_wram[SLOT_BASE - 0x6000 + s->index * 32];
            int drawn = 0;
            for (int k = 0; k < g_native_sprites_shown_count && !drawn; k++)
                drawn = g_native_sprites_shown[k].object == ((o[OBJM_OAM2] >> 3) & 31) && (o[0] & 0x3f) && !(o[0] & 0x80);
            if (drawn || (int)(g_margin_frame - s->handed_until) > 0) { s->used = 0; continue; }
        }
        const uint8_t tiles = s->rec[OBJM_TILES];
        uint8_t count = tiles & 0x3f;
        if (!count) continue;
        if (field_point_blanked((uint16_t)(s->rec[OBJM_XPOS] | (s->rec[OBJM_XPOS + 1] << 8)),
                                (uint16_t)(s->rec[OBJM_YPOS] | (s->rec[OBJM_YPOS + 1] << 8))))
            continue;
        /* Glide between the last two positions like a real NPC. */
        const int x1 = s->rec[OBJM_XPOS] | (s->rec[OBJM_XPOS + 1] << 8);
        const int y1 = s->rec[OBJM_YPOS] | (s->rec[OBJM_YPOS + 1] << 8);
        int dx = (int16_t)(uint16_t)(x1 - s->prev_x), dy = (int16_t)(uint16_t)(y1 - s->prev_y);
        if (dx > 0x80 || dx < -0x80 || dy > 0x80 || dy < -0x80) dx = dy = 0;
        const int wx = s->prev_x + dx * (int)t / (int)glide;
        const int wy = s->prev_y + dy * (int)t / (int)glide;
        /* Same placement as SpriteObjects (matched against real NPCs). */
        const int sx = (int)(int16_t)(uint16_t)(wx - cam_x) / 4 - 0x10;
        const int sy = (int)(int16_t)(uint16_t)(wy - cam_y) / 4 - 0x28;
        /* Only in the margins: its middle (pieces at +16..+31) outside
         * the 4:3 picture. */
        if (sx + 24 >= 0 && sx + 24 < 256 && !s->handed) continue;
        if (!s->handed && already_here(s->rec, s->area)) continue;
        n = emit_record(out, n, max, s->rec, sx, sy, cpu_read((uint16_t)(CPU_AREA_CHR_TABLE + s->area)),
                        (uint8_t)(64 + i));
    }
    /* This area's objects asleep in view: outside the game's window
     * (B31_01d4), above or below it, or past the 6 extra map cells a side
     * it can keep awake (its 32-cell map cache). They wait where they
     * stand, as they would off screen on the NES; draw them there instead
     * of letting them pop in when they wake. */
    for (int i = 4; i < 44; i++) {
        const uint8_t *o = &g_wram[RAM_object_memory - 0x6000 + i * 32];
        if (!(o[0] & 0x80) || !(o[0] & 0x3f) || o[OBJM_AREA] != g_ram[RAM_map_area]) continue;
        if (!(o[OBJM_TILES] & 0x3f)) continue;
        const uint16_t ox = (uint16_t)(o[OBJM_XPOS] | (o[OBJM_XPOS + 1] << 8));
        const uint16_t oy = (uint16_t)(o[OBJM_YPOS] | (o[OBJM_YPOS + 1] << 8));
        /* Inside the window, asleep means its story flag hid it. */
        if (in_window(ox, oy) || !in_view(ox, oy)) continue;
        if (sleeping_hidden(o) || field_point_blanked(ox, oy)) continue;
        uint8_t rec[32];
        memcpy(rec, o, sizeof(rec));
        if (!g_obj_ticked[i] && !first_frame(rec)) continue;
        const int sx = (int)(int16_t)(uint16_t)(ox - cam_x) / 4 - 0x10;
        const int sy = (int)(int16_t)(uint16_t)(oy - cam_y) / 4 - 0x28;
        n = emit_record(out, n, max, rec, sx, sy, 0, (uint8_t)(128 + i));
    }
    return n;
}
