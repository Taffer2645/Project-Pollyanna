/* Visible enemies (port option, EarthBound Features): EarthBound's
 * enemies on the map in place of MOTHER's random battles. The rules are
 * EarthBound's (its disassembly, ebsrc, and Phase Distorter's port of
 * it), on MOTHER's own data:
 *
 * - Spawning (SPAWN_HORIZONTAL / SPAWN_VERTICAL, SPAWN_ENEMIES_FROM_GROUP):
 *   when the party has moved a 64-pixel cell, the cells of the line just
 *   past the screen edge each roll for an encounter. MOTHER's area chance
 *   and spawn set give the odds and the battle group (its per-step chance
 *   spread over the line), and every enemy the group shows is put on the
 *   map, each on a walkable spot of the cell (20 tries), at most 10 at
 *   once (OVERWORLD_ENEMY_MAXIMUM); one group per cell.
 * - Despawning (UNKNOWN_C0C6B6): outside the box 192 pixels left and
 *   right of the party (plus the widescreen margin), 176 above, 208 below.
 * - Movement (EVENT_19 / EVENT_21, UNKNOWN_C0C363): within a Manhattan
 *   distance of 128 an enemy heads for the party in 8-pixel bursts,
 *   re-aiming after each; further away it stands or wanders. Weak enemies
 *   run the other way (UNKNOWN_C0C524): the party's level total L against
 *   the enemy's level E and its random weakness byte w: L > 10E, L > 8E
 *   with w < 192, or L > 6E with w < 128. MOTHER's enemies have no level;
 *   E is the square root of the EXP they give, which tracks the party
 *   level they are met at.
 * - Contact (UNKNOWN_C0D5B0, UNKNOWN_C0D19B): touching an enemy starts its
 *   group's battle. Initiative from the angle between them: the enemy
 *   walking at the party and the party facing away is a red swirl
 *   (enemies first); neither (or the enemy standing) a green swirl (the
 *   party first); else normal.
 * - After a battle (INIT_BATTLE_OVERWORLD): the enemies that fought blink
 *   three times and go; the party can't be touched for 120 frames and
 *   blinks (hidden on even frames, then one in four for the last 45).
 *
 * Speeds are EarthBound's in pixels a frame scaled by 0.8 (EarthBound
 * walks about 1.6 a frame, MOTHER 1; a strict 1/1.6 felt sluggish), so a
 * chaser still outpaces the walking party. The game's random numbers are
 * not used. */
#include "game/visible_enemies.h"
#include "game/ui_layer.h"
#include "game/enemy_art.h"
#include "game/port.h"
#include "game/map.h"
#include "game/battle.h"
#include "game/field.h"
#include "game/overworld.h"
#include "gfx/render.h"
#include "platform/video.h"
#include "platform/config.h"
#include "rom/rom.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ENEMY_CAP: no group is placed while this many enemies are about (MAX_ENEMIES
 * leaves room for the group that reaches it). */
enum { ENEMY_CAP = 6 };
enum { BLINK_FRAMES = 30, MAX_ENEMIES = 10, CELL = 64, MAX_ART = 256 * 4, JOIN_RANGE = 256 };
#define EB_TO_MOTHER 0.8 /* EarthBound walks ~1.6 px/frame, MOTHER 1; a little quicker */
#define PI 3.14159265358979323846 /* (MSVC has no M_PI by default) */

int g_battle_initiative;

typedef struct {
    int used;
    double x, y;          /* feet point, world pixels */
    uint8_t group;
    int member, cluster;  /* which of its group; spawned together */
    uint8_t weak;         /* EarthBound's random weakness byte */
    int wanderer;         /* EVENT_21 (wanders) or EVENT_19 (stands) */
    double vx, vy;        /* the current burst */
    double burst;         /* pixels left in it */
    int pause;            /* frames to stand */
    int moved;            /* moved this frame */
    int dir;              /* the way it last moved, 0-7, or -1 never (the swirl's colour) */
    int chasing;          /* noticed the party */
    int walked;           /* EVENT_21: walked its 32 pixels, now looks round */
    int cell_x, cell_y;   /* the cell that placed it */
    int arrived;          /* a joiner that reached the party during the swirl */
    int slot;             /* its pair in the group's battle data (0-3) */
    int fighting;         /* in the battle being fought */
    int joining;          /* walking to the party during the swirl to join */
    int blink;            /* frames of blinking left before going */
    uint8_t area;
} Enemy;

static Enemy s_e[MAX_ENEMIES];
static int s_live, s_field, s_frozen, s_swirl;
static int s_next_cluster;
static uint8_t s_pending;            /* a group touched, to fight */
static int s_intangible;             /* frames the party can't be touched */
static int s_repel_broke;            /* the Repel Ring's last charge was used */
static int s_cell_x = -1, s_cell_y = -1;
static unsigned s_frame;

typedef struct { int w, h; uint32_t *px; float dw, dh; } Art; /* dw x dh: shown size, NES pixels */
static Art *s_art[MAX_ART];

int visible_enemies_on(void) { return g_config.visible_enemies && !VER_JP; }

static double rnd(void) { return rand() / (RAND_MAX + 1.0); }

/* ---- Pictures ----------------------------------------------------------- */

/* The battle picture as it is (cropped), shown smaller: scaled to about
 * just over the party's size (the longer side 19 pixels, the party being
 * 16x16; small ones as they are) and filtered by
 * the video at the window's resolution, so it looks like the picture in
 * battle rather than a redrawing of it at NES size. In battle colour 0 is
 * the black background, and pictures use it for their dark parts too: on
 * the map, colour 0 enclosed by the picture is black, and only what joins
 * the picture's edge (the outside) is see-through. A black border about a
 * map pixel wide goes round it all, coloured by what the enemy is doing
 * (visible_enemies_finish). */
enum { ART_FIT = 19 }; /* the party is 16x16: about a fifth bigger */

/* The pictures take their colours from the NES palette in use (Colours,
 * the colour filter): when it changes, they are made again. */
static void art_follow_palette(void) {
    static uint32_t s_key;
    uint32_t key = 2166136261u;
    for (int i = 0; i < 64; i++) key = (key ^ g_nes_rgb[i]) * 16777619u;
    if (key == s_key) return;
    s_key = key;
    for (int i = 0; i < MAX_ART; i++) {
        if (s_art[i]) free(s_art[i]->px);
        free(s_art[i]);
        s_art[i] = NULL;
    }
}

static const Art *art(uint8_t group, int member) {
    art_follow_palette();
    const int k = group * 4 + (member & 3);
    if (s_art[k]) return s_art[k]->px ? s_art[k] : NULL;
    Art *a = calloc(1, sizeof(Art));
    if (!a) return NULL;
    s_art[k] = a;
    static uint32_t buf[ENEMY_ART_MAX * ENEMY_ART_MAX];
    int sw, sh;
    if (!enemy_art_member(group, member, buf, &sw, &sh)) return NULL;
    const int big = sw > sh ? sw : sh;
    const double sc = big > ART_FIT ? (double)ART_FIT / big : 1.0;
    const int bd = (int)fmax(1.0, floor(1.0 / sc + 0.5)); /* border, picture pixels */
    const int w = sw + 4 * bd + 2, h = sh + 4 * bd + 2, o = 2 * bd + 1;
    uint32_t *px = calloc((size_t)w * h, 4);
    uint8_t *out = calloc((size_t)w * h, 1);
    int *queue = malloc((size_t)w * h * sizeof(int));
    if (!px || !out || !queue) { free(px); free(out); free(queue); return NULL; }
    for (int y = 0; y < sh; y++)
        for (int x = 0; x < sw; x++) px[(y + o) * w + x + o] = buf[y * ENEMY_ART_MAX + x];
    /* The outside: see-through pixels joined to the edge. */
    int head = 0, tail = 0;
    out[0] = 1;
    queue[tail++] = 0;
    while (head < tail) {
        const int i = queue[head++], x = i % w, y = i / w;
        static const int d[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
        for (int j = 0; j < 4; j++) {
            const int nx = x + d[j][0], ny = y + d[j][1];
            if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
            const int n = ny * w + nx;
            if (out[n] || (px[n] >> 24)) continue;
            out[n] = 1;
            queue[tail++] = n;
        }
    }
    for (int i = 0; i < w * h; i++)
        if (!out[i] && !(px[i] >> 24)) px[i] = 0xff000000u; /* enclosed colour 0: black */
    /* The border: outside pixels within bd of the picture (black), and a
     * ring as wide round that, coloured by what the enemy does. */
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            queue[y * w + x] = 0;
            if (!out[y * w + x]) continue;
            int near = 0;
            for (int dy = -2 * bd; dy <= 2 * bd; dy++)
                for (int dx = -2 * bd; dx <= 2 * bd; dx++) {
                    const int nx = x + dx, ny = y + dy, d2 = dx * dx + dy * dy;
                    if (nx < 0 || ny < 0 || nx >= w || ny >= h || out[ny * w + nx]) continue;
                    if (d2 <= bd * bd + bd) near = 2;
                    else if (d2 <= 4 * bd * bd + 2 * bd && !near) near = 1;
                }
            queue[y * w + x] = near;
        }
    for (int i = 0; i < w * h; i++) {
        if (out[i] && queue[i] == 2) px[i] = 0xfe000000u; /* the border: alpha $FE marks it (visible_enemies_finish) */
        else if (out[i] && queue[i] == 1) px[i] = 0xfd000000u; /* the ring: alpha $FD */
    }
    free(out);
    free(queue);
    a->px = px;
    a->w = w;
    a->h = h;
    a->dw = (float)(w * sc);
    a->dh = (float)(h * sc);
    return a;
}

/* ---- The map --------------------------------------------------------- */

/* The point under the party's feet in world pixels. player_x/y are the
 * screen's corner: the party stands in the cell the game samples at
 * +$200/+$1C0 (SwapPatternTables), drawn with its feet at (128, 120). */
static void party_pos(double *x, double *y) {
    *x = rd16(RAM_player_x) / 4.0 + 136;
    *y = rd16(RAM_player_y) / 4.0 + 120;
}

/* The 16x16 cell's Map_TileProperties entry, with its own sector's
 * tilesets (as GetMapTileProperty with the loaded pair). */
static uint8_t cell_prop(double x, double y) {
    const MapTile t = map_tile_at((uint16_t)(x * 4), (uint16_t)(y * 4));
    const MapSector sec = map_sector_at((uint16_t)(x * 4), (uint16_t)(y * 4));
    const uint8_t ts = (t.metatile & 0x80) ? sec.ts2 : sec.ts1;
    const unsigned cpu = (((unsigned)(ts >> 1) + (CPU_Map_TileProperties >> 8)) << 8) | ((ts & 1u) << 7) | (t.metatile & 0x7fu);
    return rom_at(ROM_Map_TileProperties + (cpu - CPU_Map_TileProperties));
}
/* The cell is open: no quarter blocked and not solid ($10, which
 * movement_check refuses in every direction: trees, walls). */
/* Open ground, not a door, stairs or hole (the party would take it
 * instead of touching the enemy on it). */
static int walkable(double x, double y) {
    return x >= 0 && y >= 0 && x < 16384 && y < 16384 && (cell_prop(x, y) & 0x1f) == 0 &&
           !map_door_at((uint16_t)(x * 4), (uint16_t)(y * 4));
}

int field_cell_open(double x, double y) { return walkable(x, y); }
int field_cell_passable(double x, double y) {
    if (x < 0 || y < 0 || x >= 16384 || y >= 16384) return 0;
    const uint8_t p = cell_prop(x, y);
    return !(p & 0x10) && (p & 0x0f) != 0x0f && !map_door_at((uint16_t)(x * 4), (uint16_t)(y * 4));
}
int field_cell_door(double x, double y) {
    return x >= 0 && y >= 0 && x < 16384 && y < 16384 && map_door_at((uint16_t)(x * 4), (uint16_t)(y * 4));
}

/* An enemy here could walk to the party: open 16x16 cells join them, so
 * none appear on roofs, inside walls or in pockets among trees, and the
 * way is not much longer than the straight one (at most 8 cells more), so
 * none appear beyond a wall with only a way round (another floor of a
 * cave, reached by a ladder). One search out from the party per frame
 * (the map round it, 32 cells each way) answers every cell: a search per
 * cell made arriving in a new area take tens of milliseconds. */
enum { REACH_R = 32, REACH_W = 2 * REACH_R + 1, REACH_FAR = 0xffff };
static uint16_t s_reach[REACH_W * REACH_W];
static int s_reach_qx = -1, s_reach_qy = -1;
static uint32_t s_reach_frame;

static void reach_search(int qx, int qy) {
    static int queue[REACH_W * REACH_W];
    for (int i = 0; i < REACH_W * REACH_W; i++) s_reach[i] = REACH_FAR;
    int head = 0, tail = 0;
    s_reach[REACH_R * REACH_W + REACH_R] = 0;
    queue[tail++] = REACH_R * REACH_W + REACH_R;
    static const int dirs[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
    while (head < tail) {
        const int i = queue[head++], cx = i % REACH_W, cy = i / REACH_W;
        for (int d = 0; d < 4; d++) {
            const int nx = cx + dirs[d][0], ny = cy + dirs[d][1];
            if (nx < 0 || ny < 0 || nx >= REACH_W || ny >= REACH_W || s_reach[ny * REACH_W + nx] != REACH_FAR) continue;
            const int wx = nx + qx - REACH_R, wy = ny + qy - REACH_R;
            if (!walkable(wx * 16 + 8, wy * 16 + 8)) { s_reach[ny * REACH_W + nx] = REACH_FAR - 1; continue; }
            s_reach[ny * REACH_W + nx] = (uint16_t)(s_reach[i] + 1);
            queue[tail++] = ny * REACH_W + nx;
        }
    }
}

static int reaches_party(double x, double y) {
    double px, py;
    party_pos(&px, &py);
    const int ex = (int)floor(x / 16), ey = (int)floor(y / 16), qx = (int)floor(px / 16), qy = (int)floor(py / 16);
    if (abs(ex - qx) > REACH_R || abs(ey - qy) > REACH_R) return 0;
    if (qx != s_reach_qx || qy != s_reach_qy || g_game_frames != s_reach_frame) {
        reach_search(qx, qy);
        s_reach_qx = qx;
        s_reach_qy = qy;
        s_reach_frame = g_game_frames;
    }
    const uint16_t d = s_reach[(ey - qy + REACH_R) * REACH_W + ex - qx + REACH_R];
    return d < REACH_FAR - 1 && d <= abs(ex - qx) + abs(ey - qy) + 8;
}

/* The same map as the party's (the overworld, a town, a building...): its
 * sectors share the palette (other maps show their null chunk). */
static int same_map(double x, double y) {
    double px, py;
    party_pos(&px, &py);
    return map_sector_at((uint16_t)(x * 4), (uint16_t)(y * 4)).palette == map_sector_at((uint16_t)(px * 4), (uint16_t)(py * 4)).palette;
}

/* An area's encounter chance per step and its spawn set (DoWalkingStep's
 * tables, read from the ROM), or 0 for none. Each cell uses its own
 * sector's area, as EarthBound each sector's enemy table. */
static int area_encounters(uint8_t area, unsigned *chance, unsigned *set) {
    uint8_t a = rom_at(ROM_AREA_ENCOUNTER_LIST + area);
    for (int guard = 0; guard < 8; guard++) {
        if (!a) return 0;
        if (a & 7) break;
        a = GetMetaSaveA((uint8_t)(a >> 3));
    }
    if (!(a & 7)) return 0;
    unsigned c = rom_at(ROM_AREA_FREQ_TABLE - 1 + (a & 7));
    c = c * (unsigned)g_config.encounter_rate / 100u;
    *chance = c > 255 ? 255 : c;
    *set = ROM_SPAWN_SETS + (a & 0xf8) * 2u;
    return *chance > 0;
}

static int count_enemies(void) {
    int n = 0;
    for (int i = 0; i < MAX_ENEMIES; i++) n += s_e[i].used;
    return n;
}

/* SPAWN_ENEMIES_FROM_GROUP's check: the cell's group is not placed again
 * while an enemy it placed there is still about. */
static int still_about(int cx, int cy, uint8_t group) {
    for (int i = 0; i < MAX_ENEMIES; i++)
        if (s_e[i].used && s_e[i].group == group && s_e[i].cell_x == cx && s_e[i].cell_y == cy) return 1;
    return 0;
}

/* Each kind of enemy moves its own way, as EarthBound's enemy_data
 * event_script: MOTHER's enemies have none, so the kind picks EVENT_19
 * (stands, then chases) or EVENT_21 (wanders, then chases). */
static int wanders(uint8_t group, int member) {
    const int id = enemy_group_member(group, member);
    return id >= 0 && ((id * 0x9e3779b1u) >> 31);
}

/* The battle data pair (0-3) of the group's n-th member that appears on
 * the map (enemy_group_member's order). */
static int group_slot(uint8_t group, int n) {
    const unsigned g = ROM_BATTLES_START + group * 10u;
    for (int k = 0; k < 4; k++)
        if (rom_at(g + k * 2) != 0xff && !(rom_at(g + k * 2 + 1) & 0x80) && n-- == 0) return k;
    return 0;
}

/* SPAWN_ENEMIES_FROM_GROUP for one cell (cx, cy in 64-pixel cells). */
static void spawn_cell(int cx, int cy, int arriving) {
    if (cx < 0 || cy < 0 || count_enemies() >= ENEMY_CAP) return;
    unsigned chance, set;
    const uint8_t area = map_sector_at((uint16_t)(cx * CELL * 4 + 128), (uint16_t)(cy * CELL * 4 + 128)).area;
    if (!area_encounters(area, &chance, &set)) return;
    /* The area's chance per step, spread over a line of about 5 cells
     * crossed every 4 steps, doubled: enemies on the map can be avoided. */
    const double p = fmin(0.9, chance / 256.0 * 4.0 / 5.0 * 2.0);
    if (rnd() >= p) return;
    uint8_t group = 0;
    for (int tries = 0; tries < 16 && !group; tries++) group = rom_at(set + (unsigned)(rnd() * 16));
    if (!group || still_about(cx, cy, group)) return;
    double px, py;
    party_pos(&px, &py);
    const int n = enemy_group_count(group);
    if (n <= 0) return;
    const int cluster = ++s_next_cluster;
    int placed = 0;
    for (int m = 0; m < n && count_enemies() < MAX_ENEMIES; m++) {
        for (int t = 0; t < 20; t++) {
            const double x = cx * CELL + (int)(rnd() * 4) * 16 + 8, y = cy * CELL + (int)(rnd() * 4) * 16 + 8;
            if (!walkable(x, y) || !same_map(x, y) || !reaches_party(x, y)) continue;
            if (arriving && hypot(x - px, y - py) < 48) continue; /* not on top of the party */
            for (int i = 0; i < MAX_ENEMIES; i++)
                if (!s_e[i].used) {
                    Enemy *e = &s_e[i];
                    memset(e, 0, sizeof(*e));
                    e->used = 1;
                    e->x = x;
                    e->y = y;
                    e->group = group;
                    e->member = m;
                    e->slot = group_slot(group, m);
                    e->cluster = cluster;
                    e->weak = (uint8_t)(rnd() * 256);
                    e->wanderer = wanders(group, m);
                    e->dir = e->wanderer ? -1 : 4; /* EVENT_19 stands facing down */
                    e->cell_x = cx;
                    e->cell_y = cy;
                    e->area = g_ram[RAM_map_area];
                    placed++;
                    break;
                }
            break;
        }
    }
    (void)placed;
}

/* REFRESH_MAP_AT_POSITION's spawning: the line of cells just past the
 * edge the party moved toward, 64-128 pixels past the right or bottom
 * edge and 0-64 past the left or top (EarthBound's offsets). On arriving
 * in an area (LOAD_MAP_AT_POSITION, after a door or teleport), the whole
 * view and its margins at once. */
static void spawn_lines(void) {
    double px, py;
    party_pos(&px, &py);
    const int cx = (int)floor(px / CELL), cy = (int)floor(py / CELL);
    const int half_w = g_fb.w / 2;
    if (s_cell_x < 0) {
        s_cell_x = cx;
        s_cell_y = cy;
        const int c0 = (int)floor((px - half_w - CELL) / CELL), c1 = (int)floor((px + half_w + CELL) / CELL);
        const int r0 = (int)floor((py - 120 - CELL) / CELL), r1 = (int)floor((py + 120 + CELL) / CELL);
        for (int r = r0; r <= r1; r++)
            for (int c = c0; c <= c1; c++) spawn_cell(c, r, 1);
        return;
    }
    const int dx = cx - s_cell_x, dy = cy - s_cell_y;
    s_cell_x = cx;
    s_cell_y = cy;
    if (!dx && !dy) return;
    if (dx) {
        const int col = (int)floor((dx > 0 ? px + half_w + CELL : px - half_w - 1) / CELL);
        const int r0 = (int)floor((py - 120 - 1) / CELL), r1 = (int)floor((py + 120 + CELL) / CELL);
        for (int r = r0; r <= r1; r++) spawn_cell(col, r, 0);
    }
    if (dy) {
        const int row = (int)floor((dy > 0 ? py + 120 + CELL : py - 120 - 1) / CELL);
        const int c0 = (int)floor((px - half_w - 1) / CELL), c1 = (int)floor((px + half_w + CELL) / CELL);
        for (int c = c0; c <= c1; c++) spawn_cell(c, row, 0);
    }
    /* Indoors the screen's edges are mostly the dark round the rooms, so a
     * cell in view is tried too (away from the party, as on arriving). */
    const uint8_t pal = g_ram[RAM_map_current_palette] & 0x3f;
    if (pal != 1 && pal != 2) {
        const int c0 = (int)floor((px - half_w) / CELL), r0 = (int)floor((py - 120) / CELL);
        const int nc = (int)ceil(2.0 * half_w / CELL), nr = (int)ceil(240.0 / CELL);
        spawn_cell(c0 + (int)(rnd() * nc), r0 + (int)(rnd() * nr), 1);
    }
}

/* ---- Behaviour -------------------------------------------------------- */

/* UNKNOWN_C0C524's question, whether the party is far too strong for it,
 * asked as Instant win does in MOTHER's terms: the weakest blow of the
 * party's standing members fells it at once (a weaker enemy, weak below
 * 128, already flees from the strongest member's). */
static int runs_away(const Enemy *e) {
    const int id = enemy_group_member(e->group, e->member);
    if (id < 0) return 0;
    const unsigned s = ROM_STATS_START + (unsigned)id * 32u;
    const unsigned hp = (rom_at(s + 3) | (rom_at(s + 4) << 8)) & 0x3ff, def = (rom_at(s + 9) | (rom_at(s + 10) << 8)) & 0x3ff;
    unsigned lo = 0xffff, hi = 0;
    for (int i = 0; i < 4; i++) {
        const uint8_t pid = g_wram[CPU_party_members - 0x6000 + i];
        if (pid < 1 || pid > 7) continue;
        const uint8_t *p = &g_wram[CPU_party_data - 0x6000 - 0x40 + pid * 0x40];
        if (p[1] & 0xc0) continue; /* down or stone */
        const unsigned d = battle_bash_damage((p[7] | (p[8] << 8)) & 0x3ff, def);
        if (d < lo) lo = d;
        if (d > hi) hi = d;
    }
    return hi && (lo >= hp || (e->weak < 128 && hi >= hp));
}

static int touching(const Enemy *e, double px, double py);

/* While the party can't be touched (after a battle), enemies and the party
 * don't walk into each other: they would end up overlapping and start a
 * battle the moment that ends. Moving apart is always allowed. */
static int walks_into(const Enemy *e, double ex, double ey, double px, double py, double qx, double qy) {
    if (!s_intangible || e->fighting || e->blink) return 0;
    Enemy at = *e;
    at.x = ex;
    at.y = ey;
    return touching(&at, qx, qy) && !touching(e, px, py);
}

/* Whether ground has random battles (its sector's area does): as in
 * EarthBound, enemies keep to such ground and stop at the edge of a town
 * or any other enemy-free area instead of following the party in. */
static int enemy_ground(double x, double y) {
    unsigned chance, set;
    return area_encounters(map_sector_at((uint16_t)(x * 4), (uint16_t)(y * 4)).area, &chance, &set);
}

static int try_move(Enemy *e, double dx, double dy) {
    const double x = e->x + dx, y = e->y + dy;
    /* Off its ground (but one standing off it already may walk back). */
    if (!enemy_ground(x, y) && enemy_ground(e->x, e->y)) {
        if (getenv("M1_DEBUG")) fprintf(stderr, "[enemies] kept off enemy-free ground at %.0f,%.0f%s\n", x, y, e->chasing ? " (chasing)" : "");
        return 0;
    }
    /* The feet and either side of them (a picture is wider than a point,
     * and would hang over a cliff's edge). */
    if (!walkable(x, y) || !walkable(x - 6, y) || !walkable(x + 6, y) || !same_map(x, y)) return 0;
    double px, py;
    party_pos(&px, &py);
    if (walks_into(e, x, y, px, py, px, py)) return 0;
    e->x = x;
    e->y = y;
    return 1;
}

/* The way to the party round trees and walls: a breadth-first search over
 * open 16x16 cells, from the party, within the box round both (as
 * reaches_party); the enemy heads for the centre of the neighbouring cell
 * nearest the party (EarthBound's chasers path round obstacles too).
 * Returns 0 when there is no way (then it heads straight). */
static int path_step(const Enemy *e, double px, double py, double *ax, double *ay) {
    enum { MAXW = 64, MARGIN = 6, FAR = 0xffff };
    const int ex = (int)floor(e->x / 16), ey = (int)floor(e->y / 16), qx = (int)floor(px / 16), qy = (int)floor(py / 16);
    if (ex == qx && ey == qy) return 0;
    const int x0 = (ex < qx ? ex : qx) - MARGIN, y0 = (ey < qy ? ey : qy) - MARGIN;
    const int w = abs(ex - qx) + 2 * MARGIN + 1, h = abs(ey - qy) + 2 * MARGIN + 1;
    if (w > MAXW || h > MAXW) return 0;
    static uint16_t dist[MAXW * MAXW];
    static int queue[MAXW * MAXW];
    for (int i = 0; i < w * h; i++) dist[i] = FAR;
    int head = 0, tail = 0;
    dist[(qy - y0) * w + qx - x0] = 0;
    queue[tail++] = (qy - y0) * w + qx - x0;
    static const int d4[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
    while (head < tail) {
        const int i = queue[head++], cx = i % w, cy = i / w;
        if (cx + x0 == ex && cy + y0 == ey) break;
        for (int d = 0; d < 4; d++) {
            const int nx = cx + d4[d][0], ny = cy + d4[d][1];
            if (nx < 0 || ny < 0 || nx >= w || ny >= h || dist[ny * w + nx] != FAR) continue;
            const int wx = nx + x0, wy = ny + y0;
            if (!(wx == ex && wy == ey) && !walkable(wx * 16 + 8, wy * 16 + 8)) continue;
            dist[ny * w + nx] = (uint16_t)(dist[i] + 1);
            queue[tail++] = ny * w + nx;
        }
    }
    const int here = (ey - y0) * w + ex - x0;
    if (dist[here] == FAR) return 0;
    int best = -1;
    for (int d = 0; d < 4; d++) {
        const int nx = ex - x0 + d4[d][0], ny = ey - y0 + d4[d][1];
        if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
        if (dist[ny * w + nx] < dist[here] && (best < 0 || dist[ny * w + nx] < dist[best])) best = ny * w + nx;
    }
    if (best < 0) return 0;
    if (dist[best] == 0) { *ax = px - e->x; *ay = py - e->y; return 1; } /* the party's cell: at it */
    *ax = (best % w + x0) * 16 + 8 - e->x;
    *ay = (best / w + y0) * 16 + 8 - e->y;
    return 1;
}

/* The enemy movement scripts (EVENT_19, EVENT_21 and their chase,
 * C0C363 / C0C48F / C46B65): within 128 pixels (Manhattan) of a party
 * that can be touched, an enemy chases in 8-pixel bursts, at 2.0 (EVENT_19)
 * or 1.5 (EVENT_21), or runs from a much stronger party; an EVENT_21 that
 * notices the party first stops for 15 frames (V0 = 2). Otherwise EVENT_19
 * stands, looking again every 8 frames, and EVENT_21 walks 32 pixels at
 * 1.0 one way, then looks left and right for 80 frames. Chasers here find
 * their way round trees and walls (EarthBound's walk straight at the
 * leader and are stopped by them). */
static int octant(double dx, double dy);
static void move_enemy(Enemy *e, double px, double py) {
    e->moved = 0;
    /* Noticed within 128 (Manhattan), followed until 200 away. */
    const double far = fabs(px - e->x) + fabs(py - e->y);
    /* A party on ground without random battles (a town) isn't chased: the
     * enemy goes back to wandering, as it can't follow it in. */
    const int near = far <= (e->chasing ? 200 : 128) && !s_intangible && enemy_ground(px, py);
    if (near && !e->chasing) {
        e->chasing = 1;
        e->burst = 0;
        e->pause = e->wanderer ? 15 : 0;
        e->walked = 0;
    } else if (!near && e->chasing) {
        e->chasing = 0;
        e->burst = 0;
        e->pause = 0;
    }
    if (e->pause > 0) { e->pause--; return; }
    if (e->burst <= 0) {
        e->vx = e->vy = 0;
        if (e->chasing) {
            const double speed = (e->wanderer ? 1.8 : 2.3) * EB_TO_MOTHER; /* a little over walking */
            double ax = px - e->x, ay = py - e->y;
            if (runs_away(e)) { ax = -ax; ay = -ay; }
            else path_step(e, px, py, &ax, &ay);
            const double d = sqrt(ax * ax + ay * ay);
            if (d <= 0) return;
            e->vx = ax / d * speed;
            e->vy = ay / d * speed;
            e->burst = 8;
        } else if (e->wanderer && !e->walked) {
            /* A random direction, but one with room to walk: the first of
             * the eight from a random start whose way ahead is open and on
             * enemy ground (else a wanderer at a town's edge, or a wall,
             * mostly picked a blocked way and seemed stuck on it). */
            const int first = (int)(rnd() * 8);
            int pick = first;
            for (int i = 0; i < 8; i++) {
                const double t = ((first + i) % 8) * PI / 4;
                const double fx = e->x + cos(t) * 16, fy = e->y + sin(t) * 16;
                if (enemy_ground(fx, fy) && walkable(fx, fy) && walkable(fx - 6, fy) && walkable(fx + 6, fy)) { pick = (first + i) % 8; break; }
            }
            const double a = pick * PI / 4, speed = 1.0 * EB_TO_MOTHER;
            e->vx = cos(a) * speed;
            e->vy = sin(a) * speed;
            e->burst = 32;
            e->walked = 1;
        } else {
            e->pause = e->wanderer ? 80 : 8;
            e->walked = 0;
            return;
        }
    }
    const double step = sqrt(e->vx * e->vx + e->vy * e->vy);
    if (!try_move(e, e->vx, e->vy) && !try_move(e, e->vx, 0) && !try_move(e, 0, e->vy)) {
        if (e->chasing && runs_away(e)) { /* running away, cornered: turn */
            const double a = rnd() * 2 * PI;
            e->vx = cos(a) * step;
            e->vy = sin(a) * step;
            e->burst = 8;
        } else {
            e->burst = 0; /* a wanderer stopped by a wall looks around */
        }
        return;
    }
    e->moved = 1;
    e->dir = octant(e->vx, e->vy);
    e->burst -= step;
}

/* The direction 0-7 (up, up-right, right, ... as movement_direction) of
 * the vector (dx, dy). */
static int octant(double dx, double dy) {
    const double a = atan2(dx, -dy); /* 0 up, clockwise */
    int o = (int)floor((a + PI / 8) / (PI / 4));
    return ((o % 8) + 8) % 8;
}

static int aligned(int dir, int oct) {
    const int d = (dir - oct) & 7;
    return d == 0 || d == 1 || d == 7;
}

/* UNKNOWN_C0D19B. */
static int initiative(const Enemy *e, double px, double py) {
    /* The way from the middle of the enemy's picture to the middle of the
     * party's sprite (feet to feet made touching a tall enemy's side
     * count as from behind). */
    const Art *a = art(e->group, e->member);
    const int oct = octant(px - e->x, (py - 8) - (e->y - (a ? a->dh : 16) / 2));
    /* ENTITY_MOVING_DIRECTIONS: the way it last moved (8 = never: the
     * party first, whatever it faces). */
    if (e->dir < 0) return INITIATIVE_PARTY;
    const int enemy_aligned = aligned(e->dir, oct);
    const int party_dir = g_wram[RAM_object_memory - 0x6000 + OBJM_DIRECTION] & 7;
    const int leader_aligned = aligned(party_dir, oct);
    if (!enemy_aligned && !leader_aligned) return INITIATIVE_PARTY;
    if (enemy_aligned && leader_aligned) return INITIATIVE_ENEMIES;
    return INITIATIVE_NORMAL;
}

/* Contact: the enemy's picture and the party's 16x16 sprite (feet at px,
 * py) overlap, by a little more than the black border. EarthBound tests
 * its sprites' boxes too; a test of the feet alone let an enemy walk over
 * the party from behind for a step before it counted. */
static int touching(const Enemy *e, double px, double py) {
    const Art *a = art(e->group, e->member);
    const double ew = a ? a->dw : 16, eh = a ? a->dh : 16, inset = 2;
    return fabs(e->x - px) < (ew + 16) / 2 - inset && e->y - eh + inset < py && py - 16 + inset < e->y;
}

/* UNKNOWN_C0D19B's gathering: for each other member of the touched
 * enemy's group, the nearest enemy of that kind on the map that can walk
 * to the party (any of them, not only those that appeared with it) is
 * sent to join, as EarthBound sends them pathfinding to the party during
 * the swirl, up to the group's count of each kind; the battle has the
 * touched enemy and those that reach the party before the swirl is done.
 * The rest stay where they are. */
static uint8_t s_joined; /* the group's pairs in the battle */

static void gather(Enemy *touched, double px, double py) {
    const uint8_t group = touched->group;
    const unsigned g = ROM_BATTLES_START + group * 10u;
    touched->fighting = 1;
    s_joined = (uint8_t)(1u << touched->slot);
    for (int k = 0; k < 4; k++) {
        const uint8_t id = rom_at(g + k * 2);
        if (k == touched->slot || id == 0xff || (rom_at(g + k * 2 + 1) & 0x80)) continue;
        Enemy *best = NULL;
        double best_d = 0;
        for (int i = 0; i < MAX_ENEMIES; i++) {
            Enemy *c = &s_e[i];
            if (!c->used || c->fighting || c->blink || enemy_group_member(c->group, c->member) != id) continue;
            const double d = hypot(c->x - px, c->y - py);
            if (d > JOIN_RANGE || !reaches_party(c->x, c->y)) continue;
            if (!best || d < best_d) { best = c; best_d = d; }
        }
        if (!best) continue;
        best->fighting = best->joining = 1;
        best->slot = k;
    }
}

/* ---- Hooks ------------------------------------------------------------ */

static void clear_all(void) {
    memset(s_e, 0, sizeof(s_e));
    s_pending = 0;
    s_frozen = 0;
    s_swirl = 0;
    s_cell_x = s_cell_y = -1;
}

void visible_enemies_reset(void) {
    clear_all();
    s_live = s_field = 0;
    s_intangible = 0;
    s_repel_broke = 0;
    g_battle_initiative = INITIATIVE_NORMAL;
}

void visible_enemies_area(void) {
    s_field = 1;
    clear_all();
    /* (Touched on the way through a door: that battle is off, and who
     * would have begun it must not carry over to the next one.) */
    g_battle_initiative = INITIATIVE_NORMAL;
}

void visible_enemies_pause(void) { s_live = 0; }

/* An instant win without the swirl: those still on their way are not in
 * the battle. */
void visible_enemies_no_swirl(void) {
    for (int i = 0; i < MAX_ENEMIES; i++)
        if (s_e[i].joining) s_e[i].joining = s_e[i].fighting = 0;
}

/* Touched, and the swirl not yet begun (the step ending, then the battle
 * being set up: the music, the screen queue). */
static int s_swirl_begun; /* B20_1630 reached: its white flash is shown */

int visible_enemies_touch_pending(void) {
    return visible_enemies_on() && (s_pending || (s_swirl && !s_swirl_begun && g_swirl_progress < 0));
}

void visible_enemies_swirl_begins(void) { s_swirl_begun = 1; }

int visible_enemies_joining(void) {
    if (!visible_enemies_on() || !s_swirl) return 0;
    for (int i = 0; i < MAX_ENEMIES; i++)
        if (s_e[i].used && s_e[i].joining) return 1;
    return 0;
}

int visible_enemies_take_battle(void) {
    if (!visible_enemies_on() || !s_pending || g_ram[RAM_enemy_group]) return 0;
    g_ram[RAM_enemy_group] = s_pending;
    g_battle_member_mask = s_joined;
    g_battle_random = 1;
    s_pending = 0;
    s_swirl = 1;
    s_swirl_begun = 0;
    s_live = 0;
    return 1;
}

int visible_enemies_take_repel_break(void) {
    const int broke = s_repel_broke;
    s_repel_broke = 0;
    return broke;
}

void visible_enemies_step(int free_walk) {
    s_field = 1;
    if (!visible_enemies_on()) return;
    s_live = free_walk && !g_ram[RAM_enemy_group];
}

void visible_enemies_battle_end(int lost) {
    s_frozen = 0;
    g_battle_initiative = INITIATIVE_NORMAL;
    s_swirl = 0;
    /* EarthBound's enemy scripts (C3A434 -> C3A45C): once the battle is
     * over (C0D59B), each enemy that was in it blinks three times, 1/12 s
     * off and on, and deletes itself, whether the party won or ran. Then
     * INIT_BATTLE_OVERWORLD: 120 frames the party can't be touched. */
    for (int i = 0; i < MAX_ENEMIES; i++) {
        Enemy *e = &s_e[i];
        if (!e->used || !e->fighting) continue;
        e->fighting = e->joining = 0;
        if (lost) e->used = 0;
        else e->blink = BLINK_FRAMES;
    }
    /* After a loss the party is back at the last phone: no blinking. */
    s_intangible = lost ? 0 : 120;
}

void visible_enemies_frame(void) {
    if (!visible_enemies_on()) return;
    if (s_swirl) {
        /* The swirl (C0D7F7, C0D5B0): those sent to join walk to the party
         * and join the battle only if they reach it before the swirl has
         * covered the screen; the others stay where they got to. */
        double px, py;
        party_pos(&px, &py);
        for (int i = 0; i < MAX_ENEMIES; i++) {
            Enemy *e = &s_e[i];
            if (!e->used || !e->joining) continue;
            if (g_swirl_progress == 0x7fff) { e->joining = e->fighting = 0; continue; }
            if (touching(e, px, py)) {
                e->joining = 0;
                s_joined |= (uint8_t)(1u << e->slot);
                g_battle_member_mask = s_joined;
                continue;
            }
            double ax = px - e->x, ay = py - e->y;
            path_step(e, px, py, &ax, &ay);
            const double d = hypot(ax, ay), v = 2.0 * EB_TO_MOTHER;
            if (d <= 0) continue;
            e->vx = ax / d * v;
            e->vy = ay / d * v;
            if (try_move(e, e->vx, e->vy) || try_move(e, e->vx, 0) || try_move(e, 0, e->vy)) e->dir = octant(e->vx, e->vy);
        }
        return;
    }
    /* Beaten enemies blink away even with a window open. */
    for (int i = 0; i < MAX_ENEMIES; i++)
        if (s_e[i].used && s_e[i].blink > 0 && --s_e[i].blink == 0) s_e[i].used = 0;
    if (!s_live) return;
    s_frame++;
    double px, py;
    party_pos(&px, &py);
    /* The party walks through enemies while it blinks; the blinking lasts
     * until it is clear of them, so a battle never starts from inside one. */
    if (s_intangible > 1) s_intangible--;
    else if (s_intangible == 1) {
        int inside = 0;
        for (int i = 0; i < MAX_ENEMIES && !inside; i++)
            inside = s_e[i].used && !s_e[i].blink && touching(&s_e[i], px, py);
        if (!inside) s_intangible = 0;
    }
    const int margin = (g_fb.w - 256) / 2;
    for (int i = 0; i < MAX_ENEMIES; i++) {
        Enemy *e = &s_e[i];
        if (!e->used) continue;
        if (e->blink > 0) continue;
        if (e->x < px - 192 - margin || e->x >= px + 192 + margin || e->y < py - 176 ||
            e->y >= py + 208) {
            e->used = 0;
            continue;
        }
        if (!s_frozen) move_enemy(e, px, py);
    }
    if (!s_frozen && !s_pending && !s_intangible) {
        for (int i = 0; i < MAX_ENEMIES; i++) {
            Enemy *e = &s_e[i];
            if (!e->used || e->blink || !touching(e, px, py)) continue;
            /* The Repel Ring: as it does a random battle, a group it is
             * strong enough for costs it one charge and goes away. */
            if (repel_ring_spend(e->group)) {
                for (int k = 0; k < MAX_ENEMIES; k++)
                    if (s_e[k].used && s_e[k].cluster == e->cluster) s_e[k].blink = BLINK_FRAMES;
                if (!W(repel_counter)) s_repel_broke = 1;
                break;
            }
            g_battle_initiative = initiative(e, px, py);
            s_pending = e->group;
            s_frozen = 1;
            gather(e, px, py);
            break;
        }
    }
    if (!s_frozen) spawn_lines();
}

int visible_enemies_party_hidden(void) {
    if (!visible_enemies_on() || s_intangible <= 0 || !s_live) return 0;
    return s_intangible >= 45 ? (s_frame & 1) == 0 : (s_frame & 3) == 0;
}

/* This frame's enemies, for the video (visible_enemies_finish), with the
 * frame as it was just after each set was placed: what is drawn over them
 * afterwards (windows, the party, the swirl) hides them there. The frame's
 * pixels are marked (alpha $FE) when the set is placed, so a pixel drawn
 * over in the same colour (a black window on a black floor) counts too;
 * finish puts the alpha back. */
static struct { const Art *a; float x, y; int flip, front, key; uint32_t outline; } s_items[MAX_ENEMIES];
static int s_items_n;
static uint32_t *s_snap[2];
static size_t s_snap_n;
static int s_marked;

static void snapshot(int front) {
    const size_t n = (size_t)g_fb.w * g_fb.h;
    if (s_snap_n < n) {
        for (int i = 0; i < 2; i++) {
            free(s_snap[i]);
            s_snap[i] = malloc(n * 4);
        }
        s_snap_n = s_snap[0] && s_snap[1] ? n : 0;
    }
    if (!s_snap_n) return;
    for (size_t i = 0; i < n; i++) g_fb.px[i] = (g_fb.px[i] & 0xffffffu) | 0xfe000000u;
    s_marked = 1;
    memcpy(s_snap[front], g_fb.px, n * 4);
}

static void draw_enemies(int off, uint16_t cx, uint16_t cy, int front) {
    /* Not once the swirl has covered the screen (B20_1630 done): the
     * battle is being set up behind it. */
    if (!visible_enemies_on() || !s_field || g_swirl_progress == 0x7fff) return;
    /* Back to front by feet. */
    int order[MAX_ENEMIES], n = 0;
    for (int i = 0; i < MAX_ENEMIES; i++)
        /* During the swirl only those in the battle (or coming) show, over
         * it; C0D19B hides the rest until INIT_BATTLE_OVERWORLD. */
        if (s_e[i].used && (s_swirl ? front && s_e[i].fighting : !front)) order[n++] = i;
    for (int a = 1; a < n; a++)
        for (int b = a; b > 0 && s_e[order[b]].y < s_e[order[b - 1]].y; b--) {
            const int t = order[b];
            order[b] = order[b - 1];
            order[b - 1] = t;
        }
    for (int k = 0; k < n && s_items_n < MAX_ENEMIES; k++) {
        const Enemy *e = &s_e[order[k]];
        if (e->blink && (BLINK_FRAMES - e->blink) / 5 % 2 == 0) continue; /* off first, 5 frames each */
        const Art *a = art(e->group, e->member);
        if (!a) continue;
        /* The camera (field_camera) is the screen's corner, 8 pixels right. */
        const float sx = (float)(off + e->x - cx / 4.0), sy = (float)(e->y - cy / 4.0);
        s_items[s_items_n].a = a;
        s_items[s_items_n].x = floorf(sx - a->dw / 2);
        s_items[s_items_n].y = floorf(sy) - a->dh;
        /* Facing: MOTHER has only the battle picture (the enemy's front),
         * so it turns to the side it last walked to (dir: 0 up, clockwise).
         * The border tells what it is doing: red chasing the party, blue
         * running away, black not after it. */
        s_items[s_items_n].flip = e->dir >= 5;
        s_items[s_items_n].outline = !e->chasing || e->fighting ? 0xff000000u : runs_away(e) ? 0xff2058f8u : 0xffe82010u;
        s_items[s_items_n].front = front;
        s_items[s_items_n].key = order[k] + 1;
        s_items_n++;
    }
    snapshot(front);
}

void visible_enemies_finish(void) {
    static uint32_t bufs[MAX_ENEMIES][(ENEMY_ART_MAX + 16) * (ENEMY_ART_MAX + 16)]; /* with the border */
    VideoSprite v[MAX_ENEMIES];
    int n = 0;
    for (int i = 0; i < s_items_n && s_snap_n; i++) {
        const Art *a = s_items[i].a;
        const uint32_t *snap = s_snap[s_items[i].front];
        uint32_t *out = bufs[n];
        for (int y = 0; y < a->h; y++)
            for (int x = 0; x < a->w; x++) {
                uint32_t c = a->px[y * a->w + x];
                const int sx = s_items[i].flip ? a->w - 1 - x : x;
                const int X = (int)floorf(s_items[i].x + (sx + 0.5f) * a->dw / a->w), Y = (int)floorf(s_items[i].y + (y + 0.5f) * a->dh / a->h);
                if (X >= 0 && Y >= 0 && X < g_fb.w && Y < g_fb.h && snap[Y * g_fb.w + X] != g_fb.px[Y * g_fb.w + X]) c &= 0xffffff;
                if ((c >> 24) == 0xfe) c = 0xff000000u; /* the black border */
                else if ((c >> 24) == 0xfd) c = s_items[i].outline == 0xff000000u ? 0 : s_items[i].outline; /* a colour round it */
                out[y * a->w + x] = c;
            }
        v[n] = (VideoSprite){ out, a->w, a->h, s_items[i].x, s_items[i].y, a->dw, a->dh, s_items[i].flip, s_items[i].key };
        n++;
    }
    if (s_marked)
        for (size_t i = 0, m = (size_t)g_fb.w * g_fb.h; i < m; i++) g_fb.px[i] |= 0xff000000u;
    s_marked = 0;
    s_items_n = 0;
    video_set_sprites(v, n);
}

void visible_enemies_draw(int off, uint16_t cx, uint16_t cy) { draw_enemies(off, cx, cy, 0); }

/* During the swirl, those in the battle are drawn over it, as the party. */
void visible_enemies_draw_front(int off, uint16_t cx, uint16_t cy) {
    if (s_swirl) draw_enemies(off, cx, cy, 1);
}
