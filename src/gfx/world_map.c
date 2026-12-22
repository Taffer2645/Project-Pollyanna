/* The world map (port option; see world_map.h).
 *
 * The map shows the place the party is in. The world is one grid of
 * 64x64 px chunks (map.h); separate maps (towns, interiors, dungeons) are
 * regions of it told apart by palette, and inside one palette the rooms
 * of different buildings sit side by side with black between them. So
 * the place is found from the party's chunk: every chunk joined to it
 * that has something drawn in it and shares its palette (the overworld's
 * two palettes count as one, as the town map's check does), plus the
 * rooms that its doors and stairs lead to within that palette, followed
 * until none are left.
 *
 * Each 8x8 tile is read as the field draws it (map_tile_own) and shrunk
 * to 2x2 pixels, each the most common colour of its 4x4 quarter, in its
 * sector's palette (Map_Palettes, as GetScreenMapData loads it). One map
 * pixel is 4x4 game pixels.
 *
 * On it: the party (blinking), doors and stairs that lead out of the
 * place, the phones that call Dad, and the PSI Teleport places' names
 * (their item data: the name and where Teleport lands).
 */
#include "engine/nmi.h"
#include "gfx/world_map.h"
#include "gfx/render.h"
#include "gfx/options_menu.h"
#include "game/map.h"
#include "game/port.h"
#include "game/field.h"
#include "game/overworld.h"
#include "game/autosave.h"
#include "game/ui_layer.h"
#include "engine/sched.h"
#include "platform/config.h"
#include "platform/video.h"
#include "rom/rom.h"
#include <math.h>
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { CHUNKS = 256, CHUNK_PX = 16, UNITS_PER_PX = 16, MAX_MARKS = 512 };

static uint8_t *s_img;        /* NES colours (the overworld is 3200 x 3600) */
/* Per map tile (2x2 map pixels, one 8x8 game tile): the world tile drawn
 * there, tx | ty << 11, +1 (0: none). Close up the map is drawn from it
 * at full detail. */
static uint32_t *s_cell;
static int s_w, s_h;
#ifndef WORLD_MAP_SECOND
static int s_open, s_zoom;
#endif
static int s_cx, s_cy;        /* view centre, map pixels */
static int s_px, s_py;        /* the party, map pixels */
static float s_pfx, s_pfy;    /* and to a fraction of one (second screen) */

enum { MARK_EXIT, MARK_PHONE, MARK_NAME };
static struct { int x, y, kind, name; } s_mark[MAX_MARKS];
static int s_marks;
/* Magicant's underground is small enough not to get lost in: it has no
 * map (any of OBJ_MAGICANT_DUNGEONLADDER1-13 and the holes between them,
 * side by side in the object data, or OBJ_MAGICANT_DUNGEONEXIT among its
 * doors). */
static int s_underground;
static int underground_door(uint8_t bank, uint16_t p) {
    if (bank != (uint8_t)BANK_OBJ_MAGICANT_DUNGEONLADDER1) return 0;
    return (p >= (uint16_t)CPU_OBJ_MAGICANT_DUNGEONLADDER1 && p <= (uint16_t)CPU_OBJ_MAGICANT_DUNGEONLADDER13) ||
           p == (uint16_t)CPU_OBJ_MAGICANT_DUNGEONEXIT;
}

/* ------------------------------------------------------------------ */
/* Building the picture                                                 */

/* Per CHR tile: the colour (0-3) of each 4x4 quarter, +1 (0: not yet);
 * then the same with lines kept (for dark places, see below). */
static uint8_t s_quarters[256 * 64][8];

static const uint8_t *quarters_of(uint8_t bank, uint8_t tile, int lines) {
    uint8_t *q = s_quarters[(bank << 6) | (tile & 63)];
    if (q[0]) return q + (lines ? 4 : 0);
    const uint8_t *chr = chr_tile(bank, tile);
    for (int k = 0; k < 4; k++) {
        int n[4] = { 0 };
        for (int r = 0; r < 4; r++) {
            const int row = (k >> 1) * 4 + r;
            for (int c = 0; c < 4; c++) {
                const int b = 7 - ((k & 1) * 4 + c);
                n[((chr[row] >> b) & 1) | (((chr[row + 8] >> b) & 1) << 1)]++;
            }
        }
        /* The most common colour (a tie goes to the detail colour). */
        int best = 0;
        for (int i = 1; i < 4; i++)
            if (n[i] >= n[best]) best = i;
        q[k] = (uint8_t)(best + 1);
        /* With lines kept, 3 of the 16 pixels beat the backdrop: dark
         * rooms are drawn in thin lines on black. */
        int line = best;
        if (best == 0)
            for (int i = 1; i < 4; i++)
                if (n[i] >= 3 && (line == 0 || n[i] > n[line])) line = i;
        q[4 + k] = (uint8_t)(line + 1);
    }
    return q + (lines ? 4 : 0);
}

/* Per CHR tile: which colours (bits 0-3) any of its pixels use, +$10. */
static uint8_t s_used[256 * 64];
static uint8_t colours_used(uint8_t bank, uint8_t tile) {
    uint8_t *u = &s_used[(bank << 6) | (tile & 63)];
    if (!*u) {
        const uint8_t *chr = chr_tile(bank, tile);
        *u = 0x10;
        for (int r = 0; r < 8; r++)
            for (int b = 0; b < 8; b++) *u |= (uint8_t)(1 << (((chr[r] >> b) & 1) | (((chr[r + 8] >> b) & 1) << 1)));
    }
    return *u;
}

/* The background palette of map palette `id` (GetScreenMapData), as NES
 * colours. */
static void sector_palette(uint8_t id, uint8_t out[16]) {
    const unsigned at = CPU_Map_Palettes - 0x8000u + (id & 0x3fu) * 16u;
    for (int i = 0; i < 16; i++) {
        uint8_t v = prg8(0x14, at + (unsigned)i);
        if (v & 0x80) v = GetMetaSaveA(v);
        if (i == 0x0c) v = 0x0f;
        if (i == 0x0e) v = 0x30;
        out[i] = (uint8_t)(((i & 3) ? v : prg8(0x14, at)) & 0x3f);
    }
}

static uint8_t s_pal;
static int same_map(uint8_t p) {
    return p == s_pal || ((p == 1 || p == 2) && (s_pal == 1 || s_pal == 2));
}

/* The world in 8x8 tiles (2048 x 2048), built per opening: which tiles
 * are part of the place, and what each tile shows. */
enum { TILES = 2048 };
static uint8_t *s_in;         /* the room a tile is part of (1..), or 0 */
static uint8_t *s_drawn;      /* 0 unknown, 1 empty (all colour 0), 2 drawn */
static uint32_t *s_queue;

static int at(int tx, int ty) { return ty * TILES + tx; }

/* The NES's blacks ($xD-$xF). */
static int black(uint8_t c) { return (c & 0x0f) >= 0x0d; }

/* Palettes by id, as NES colours (sector_palette). */
static uint8_t s_pals[64][16], s_have[64];
static const uint8_t *pal_of(uint8_t id) {
    id &= 63;
    if (!s_have[id]) { sector_palette(id, s_pals[id]); s_have[id] = 1; }
    return s_pals[id];
}

/* Any pixel not black in it (the black around rooms is drawn with
 * colours that are black, not only colour 0). */
static int drawn(int tx, int ty) {
    uint8_t *c = &s_drawn[at(tx, ty)];
    if (!*c) {
        const uint16_t wx = (uint16_t)(tx * 32), wy = (uint16_t)(ty * 32);
        const MapTile m = map_tile_own(wx, wy);
        const uint8_t used = colours_used(m.chr_bank, m.tile);
        const uint8_t *rgb = pal_of(map_sector_at(wx, wy).palette);
        *c = 1;
        for (int i = 0; i < 4; i++)
            if ((used >> i) & 1 && !black(i ? rgb[m.palette * 4 + i] : rgb[0])) *c = 2;
    }
    return *c == 2;
}
static int ours(int tx, int ty) {
    return same_map(map_sector_at((uint16_t)(tx * 32), (uint16_t)(ty * 32)).palette);
}

/* The rooms of the place: each flood is one, laid out on the map as its
 * own panel (a building's floors sit far apart in the world). */
enum { MAX_ROOMS = 250, GAP = 8 };
static struct { int x0, y0, x1, y1, ix, iy, floor, out, tiles; } s_room[MAX_ROOMS + 1];
static int s_rooms;
/* How the rooms join: a door (same floor), stairs up or down from a to b
 * (+1, -1), or stairs that do not say (STAIRS, HOLE: 2). */
enum { MAX_LINKS = 1024, STAIRS_UNKNOWN = 2 };
static struct { uint8_t a, b; int8_t floors; } s_link[MAX_LINKS];
static int s_links;

/* The stairs whose way the disassembly's names give (..UPSTAIRS,
 * ..DOWNSTAIRS, the basement's and roof's): object, its object bank, and
 * floors up. The game's data itself does not say. */
enum { NOT_NAMED = 99 };
static int stairs_way(uint8_t bank, uint16_t p) {
    /* rom_symbols are read at run time, so the table is built here. */
    const struct { unsigned cpu, bank; int floors; } t[] = {
    { CPU_OBJ_ELLAY_DEPTUPSTAIRS, BANK_OBJ_ELLAY_DEPTUPSTAIRS, 1 },
    { CPU_OBJ_ELLAY_DEPTUPSTAIRS2, BANK_OBJ_ELLAY_DEPTUPSTAIRS2, 1 },
    { CPU_OBJ_ELLAY_DEPTUPSTAIRS3, BANK_OBJ_ELLAY_DEPTUPSTAIRS3, 1 },
    { CPU_OBJ_ELLAY_HOSPITALUPSTAIRS, BANK_OBJ_ELLAY_HOSPITALUPSTAIRS, 1 },
    { CPU_OBJ_ELLAY_HOTELUPSTAIRS, BANK_OBJ_ELLAY_HOTELUPSTAIRS, 1 },
    { CPU_OBJ_MERRYSVILLE_DEPTUPSTAIRS, BANK_OBJ_MERRYSVILLE_DEPTUPSTAIRS, 1 },
    { CPU_OBJ_MERRYSVILLE_DEPTUPSTAIRS2, BANK_OBJ_MERRYSVILLE_DEPTUPSTAIRS2, 1 },
    { CPU_OBJ_MERRYSVILLE_DEPTUPSTAIRS3, BANK_OBJ_MERRYSVILLE_DEPTUPSTAIRS3, 1 },
    { CPU_OBJ_MERRYSVILLE_DEPTUPSTAIRS4, BANK_OBJ_MERRYSVILLE_DEPTUPSTAIRS4, 1 },
    { CPU_OBJ_MERRYSVILLE_HOTELUPSTAIRS, BANK_OBJ_MERRYSVILLE_HOTELUPSTAIRS, 1 },
    { CPU_OBJ_MERRYSVILLE_HOTELUPUPSTAIRS, BANK_OBJ_MERRYSVILLE_HOTELUPUPSTAIRS, 1 },
    { CPU_OBJ_MYHOME_BASEMENTEXIT, BANK_OBJ_MYHOME_BASEMENTEXIT, 1 },
    { CPU_OBJ_MYHOME_HOUSEUPSTAIRS, BANK_OBJ_MYHOME_HOUSEUPSTAIRS, 1 },
    { CPU_OBJ_PODUNK_DEPTUPSTAIRS, BANK_OBJ_PODUNK_DEPTUPSTAIRS, 1 },
    { CPU_OBJ_PODUNK_DEPTUPSTAIRS2, BANK_OBJ_PODUNK_DEPTUPSTAIRS2, 1 },
    { CPU_OBJ_PODUNK_DEPTUPSTAIRS3, BANK_OBJ_PODUNK_DEPTUPSTAIRS3, 1 },
    { CPU_OBJ_PODUNK_DEPTUPSTAIRS4, BANK_OBJ_PODUNK_DEPTUPSTAIRS4, 1 },
    { CPU_OBJ_PODUNK_HOSPITALUPSTAIRS, BANK_OBJ_PODUNK_HOSPITALUPSTAIRS, 1 },
    { CPU_OBJ_PODUNK_HOTELUPSTAIRS, BANK_OBJ_PODUNK_HOTELUPSTAIRS, 1 },
    { CPU_OBJ_PODUNK_MAYORUPSTAIRS, BANK_OBJ_PODUNK_MAYORUPSTAIRS, 1 },
    { CPU_OBJ_REINDEER_DEPTUPSTAIRS, BANK_OBJ_REINDEER_DEPTUPSTAIRS, 1 },
    { CPU_OBJ_REINDEER_DEPTUPSTAIRS2, BANK_OBJ_REINDEER_DEPTUPSTAIRS2, 1 },
    { CPU_OBJ_REINDEER_DEPTUPSTAIRS3, BANK_OBJ_REINDEER_DEPTUPSTAIRS3, 1 },
    { CPU_OBJ_REINDEER_DEPTUPSTAIRS4, BANK_OBJ_REINDEER_DEPTUPSTAIRS4, 1 },
    { CPU_OBJ_REINDEER_HOSPITALUPSTAIRS, BANK_OBJ_REINDEER_HOSPITALUPSTAIRS, 1 },
    { CPU_OBJ_REINDEER_HOTELUPSTAIRS, BANK_OBJ_REINDEER_HOTELUPSTAIRS, 1 },
    { CPU_OBJ_REINDEER_HOTELUPSTAIRS2, BANK_OBJ_REINDEER_HOTELUPSTAIRS2, 1 },
    { CPU_OBJ_SPOOKANE_HOSPTIALUPSTAIRS, BANK_OBJ_SPOOKANE_HOSPTIALUPSTAIRS, 1 },
    { CPU_OBJ_SPOOKANE_HOTELUPSTAIRS, BANK_OBJ_SPOOKANE_HOTELUPSTAIRS, 1 },
    { CPU_OBJ_TWINKLE_F1_UPSTAIRS, BANK_OBJ_TWINKLE_F1_UPSTAIRS, 1 },
    { CPU_OBJ_TWINKLE_F2_UPSTAIRS, BANK_OBJ_TWINKLE_F2_UPSTAIRS, 1 },
    { CPU_OBJ_TWINKLE_ROOFEXIT, BANK_OBJ_TWINKLE_ROOFEXIT, 1 },
    { CPU_OBJ_ZOO_BUILDINGUPSTAIRS, BANK_OBJ_ZOO_BUILDINGUPSTAIRS, 1 },
    { CPU_OBJ_ZOO_BUILDINGUPSTAIRS2, BANK_OBJ_ZOO_BUILDINGUPSTAIRS2, 1 },
    { CPU_OBJ_ELLAY_DEPTDOWNSTAIRS, BANK_OBJ_ELLAY_DEPTDOWNSTAIRS, -1 },
    { CPU_OBJ_ELLAY_DEPTDOWNSTAIRS2, BANK_OBJ_ELLAY_DEPTDOWNSTAIRS2, -1 },
    { CPU_OBJ_ELLAY_DEPTDOWNSTAIRS4, BANK_OBJ_ELLAY_DEPTDOWNSTAIRS4, -1 },
    { CPU_OBJ_ELLAY_HOSPITALDOWNSTAIRS, BANK_OBJ_ELLAY_HOSPITALDOWNSTAIRS, -1 },
    { CPU_OBJ_ELLAY_HOTELDOWNSTAIRS, BANK_OBJ_ELLAY_HOTELDOWNSTAIRS, -1 },
    { CPU_OBJ_MERRYSVILLE_DEPTDOWNSTAIRS, BANK_OBJ_MERRYSVILLE_DEPTDOWNSTAIRS, -1 },
    { CPU_OBJ_MERRYSVILLE_DEPTDOWNSTAIRS2, BANK_OBJ_MERRYSVILLE_DEPTDOWNSTAIRS2, -1 },
    { CPU_OBJ_MERRYSVILLE_DEPTDOWNSTAIRS3, BANK_OBJ_MERRYSVILLE_DEPTDOWNSTAIRS3, -1 },
    { CPU_OBJ_MERRYSVILLE_DEPTDOWNSTAIRS4, BANK_OBJ_MERRYSVILLE_DEPTDOWNSTAIRS4, -1 },
    { CPU_OBJ_MERRYSVILLE_HOTELDOWN2STAIRS, BANK_OBJ_MERRYSVILLE_HOTELDOWN2STAIRS, -1 },
    { CPU_OBJ_MERRYSVILLE_HOTELDOWNSTAIRS, BANK_OBJ_MERRYSVILLE_HOTELDOWNSTAIRS, -1 },
    { CPU_OBJ_MYHOME_DOWNSTAIRS, BANK_OBJ_MYHOME_DOWNSTAIRS, -1 },
    { CPU_OBJ_MYHOME_HOUSEBASEMENTENTRANCE, BANK_OBJ_MYHOME_HOUSEBASEMENTENTRANCE, -1 },
    { CPU_OBJ_PODUNK_DEPTDOWNSTAIRS, BANK_OBJ_PODUNK_DEPTDOWNSTAIRS, -1 },
    { CPU_OBJ_PODUNK_DEPTDOWNSTAIRS2, BANK_OBJ_PODUNK_DEPTDOWNSTAIRS2, -1 },
    { CPU_OBJ_PODUNK_DEPTDOWNSTAIRS3, BANK_OBJ_PODUNK_DEPTDOWNSTAIRS3, -1 },
    { CPU_OBJ_PODUNK_DEPTDOWNSTAIRS4, BANK_OBJ_PODUNK_DEPTDOWNSTAIRS4, -1 },
    { CPU_OBJ_PODUNK_HOSPITALDOWNSTAIRS, BANK_OBJ_PODUNK_HOSPITALDOWNSTAIRS, -1 },
    { CPU_OBJ_PODUNK_HOTELDOWNSTAIRS, BANK_OBJ_PODUNK_HOTELDOWNSTAIRS, -1 },
    { CPU_OBJ_PODUNK_MAYORDOWNSTAIRS, BANK_OBJ_PODUNK_MAYORDOWNSTAIRS, -1 },
    { CPU_OBJ_REINDEER_DEPTDOWNSTAIRS, BANK_OBJ_REINDEER_DEPTDOWNSTAIRS, -1 },
    { CPU_OBJ_REINDEER_DEPTDOWNSTAIRS2, BANK_OBJ_REINDEER_DEPTDOWNSTAIRS2, -1 },
    { CPU_OBJ_REINDEER_DEPTDOWNSTAIRS3, BANK_OBJ_REINDEER_DEPTDOWNSTAIRS3, -1 },
    { CPU_OBJ_REINDEER_DEPTDOWNSTAIRS4, BANK_OBJ_REINDEER_DEPTDOWNSTAIRS4, -1 },
    { CPU_OBJ_REINDEER_HOSPITALDOWNSTAIRS, BANK_OBJ_REINDEER_HOSPITALDOWNSTAIRS, -1 },
    { CPU_OBJ_REINDEER_HOTELDOWNSTAIRS, BANK_OBJ_REINDEER_HOTELDOWNSTAIRS, -1 },
    { CPU_OBJ_REINDEER_HOTELDOWNSTAIRS2, BANK_OBJ_REINDEER_HOTELDOWNSTAIRS2, -1 },
    { CPU_OBJ_SPOOKANE_HOSPITALDOWNSTAIRS, BANK_OBJ_SPOOKANE_HOSPITALDOWNSTAIRS, -1 },
    { CPU_OBJ_SPOOKANE_HOTELDOWNSTAIRS, BANK_OBJ_SPOOKANE_HOTELDOWNSTAIRS, -1 },
    { CPU_OBJ_TWINKLE_F2_DOWNSTAIRS, BANK_OBJ_TWINKLE_F2_DOWNSTAIRS, -1 },
    { CPU_OBJ_ZOO_BUILDINGDOWNSTAIRS, BANK_OBJ_ZOO_BUILDINGDOWNSTAIRS, -1 },
    { CPU_OBJ_ZOO_BUILDINGDOWNSTAIRS2, BANK_OBJ_ZOO_BUILDINGDOWNSTAIRS2, -1 },
        /* The Rosemary house's cellar: plain doors in the data, into and
         * out of the long staircases (fan maps of the house show the
         * cellar below the floor with the way out). */
        { CPU_OBJ_ROSEMARYHOUSE_DOOR2, BANK_OBJ_ROSEMARYHOUSE_DOOR2, -1 },
        { CPU_OBJ_ROSEMARYHOUSE_DOOR3, BANK_OBJ_ROSEMARYHOUSE_DOOR3, -1 },
        { CPU_OBJ_ROSEMARYHOUSE_DOOR11, BANK_OBJ_ROSEMARYHOUSE_DOOR11, -1 },
        { CPU_OBJ_ROSEMARYHOUSE_DOOR12, BANK_OBJ_ROSEMARYHOUSE_DOOR12, -1 },
        { CPU_OBJ_ROSEMARYHOUSE_DOOR18, BANK_OBJ_ROSEMARYHOUSE_DOOR18, -1 },
        { CPU_OBJ_ROSEMARYHOUSE_DOOR52, BANK_OBJ_ROSEMARYHOUSE_DOOR52, -1 },
        { CPU_OBJ_ROSEMARYHOUSE_DOOR27, BANK_OBJ_ROSEMARYHOUSE_DOOR27, 1 },
        { CPU_OBJ_ROSEMARYHOUSE_DOOR35, BANK_OBJ_ROSEMARYHOUSE_DOOR35, 1 },
        { CPU_OBJ_ROSEMARYHOUSE_DOOR38, BANK_OBJ_ROSEMARYHOUSE_DOOR38, 1 },
        { CPU_OBJ_ROSEMARYHOUSE_DOOR40, BANK_OBJ_ROSEMARYHOUSE_DOOR40, 1 },
        { CPU_OBJ_ROSEMARYHOUSE_DOOR45, BANK_OBJ_ROSEMARYHOUSE_DOOR45, 1 },
        { CPU_OBJ_ROSEMARYHOUSE_DOOR46, BANK_OBJ_ROSEMARYHOUSE_DOOR46, 1 },
    };
    for (unsigned i = 0; i < sizeof(t) / sizeof(t[0]); i++)
        if (t[i].cpu == p && t[i].bank == bank) return t[i].floors;
    return NOT_NAMED;
}

/* Adds the tile and every drawn tile of this map joined to it as a new
 * room: within two tiles, as walls run diagonally and dark rooms are
 * drawn in dotted lines. A tile on a black floor starts from the nearest
 * drawn one. */
static int flood(int sx, int sy) {
    int best = -1;
    for (int r = 0; r <= 8 && best < 0; r++)
        for (int dy = -r; dy <= r && best < 0; dy++)
            for (int dx = -r; dx <= r; dx++) {
                const int x = sx + dx, y = sy + dy;
                if (x < 0 || y < 0 || x >= TILES || y >= TILES) continue;
                if (ours(x, y) && drawn(x, y)) { best = at(x, y); break; }
            }
    if (best < 0 || s_in[best] || s_rooms >= MAX_ROOMS) return 0;
    const uint8_t id = (uint8_t)++s_rooms;
    s_room[id].out = 0;
    s_room[id].x0 = s_room[id].x1 = best % TILES;
    s_room[id].y0 = s_room[id].y1 = best / TILES;
    int head = 0, tail = 0;
    s_in[best] = id;
    s_queue[tail++] = (uint32_t)best;
    while (head < tail) {
        const int a = (int)s_queue[head++], cx = a % TILES, cy = a / TILES;
        if (cx < s_room[id].x0) s_room[id].x0 = cx;
        if (cx > s_room[id].x1) s_room[id].x1 = cx;
        if (cy < s_room[id].y0) s_room[id].y0 = cy;
        if (cy > s_room[id].y1) s_room[id].y1 = cy;
        for (int dy = -2; dy <= 2; dy++)
            for (int dx = -2; dx <= 2; dx++) {
                const int nx = cx + dx, ny = cy + dy;
                if (nx < 0 || ny < 0 || nx >= TILES || ny >= TILES || s_in[at(nx, ny)]) continue;
                if (!drawn(nx, ny) || !ours(nx, ny)) continue;
                s_in[at(nx, ny)] = id;
                s_queue[tail++] = (uint32_t)at(nx, ny);
            }
    }
    s_room[id].tiles = tail;
    return 1;
}

/* A scrap of a few tiles (a corner of another room the doors reach), not
 * a room: left off the map, unless the party is in it. */
static int scrap(int id) { return id > 1 && s_room[id].tiles < 24; }

/* The room a tile belongs to, or is next to (r tiles); 0 if none. */
static int room_near(int tx, int ty, int r) {
    for (int dy = -r; dy <= r; dy++)
        for (int dx = -r; dx <= r; dx++) {
            const int x = tx + dx, y = ty + dy;
            if (x >= 0 && y >= 0 && x < TILES && y < TILES && s_in[at(x, y)]) return s_in[at(x, y)];
        }
    return 0;
}

/* The room a place is in: next to it (r tiles), else as far as flood
 * looks for a room's first tile (a cave's floor is blank, so a room is
 * its walls, and the middle of a wide passage is far from them). */
static int room_of(int tx, int ty, int r) {
    const int id = room_near(tx, ty, r);
    if (id) return id;
    /* Only in the middle of blank floor: elsewhere (a town's doors, a
     * house's) a room 8 tiles off is another one. */
    for (int dy = -2; dy <= 2; dy++)
        for (int dx = -2; dx <= 2; dx++) {
            const int x = tx + dx, y = ty + dy;
            if (x < 0 || y < 0 || x >= TILES || y >= TILES || drawn(x, y)) return 0;
        }
    return room_near(tx, ty, 8);
}

/* A world position on the map, in map pixels; 0 if it is not on it. */
static int to_map(int wx, int wy, int *ix, int *iy) {
    const int id = room_of(wx >> 5, wy >> 5, 2);
    if (!id || scrap(id)) return 0;
    *ix = s_room[id].ix + (wx - (s_room[id].x0 << 5)) / UNITS_PER_PX;
    *iy = s_room[id].iy + (wy - (s_room[id].y0 << 5)) / UNITS_PER_PX;
    return 1;
}

/* Marks are kept in world units until the rooms are laid out. */
static void mark(int wx, int wy, int kind, int name) {
    if (s_marks >= MAX_MARKS) return;
    s_mark[s_marks].x = wx;
    s_mark[s_marks].y = wy;
    s_mark[s_marks].kind = kind;
    s_mark[s_marks].name = name;
    s_marks++;
}

/* Follows the doors of the rooms (until nothing new is added); the last
 * pass marks the exits and phones. */
static int doors(int last) {
    uint8_t areas[64] = { 0 };
    for (int id = 1; id <= s_rooms; id++)
        for (int sy = s_room[id].y0 >> 5; sy <= s_room[id].y1 >> 5; sy++)
            for (int sx = s_room[id].x0 >> 5; sx <= s_room[id].x1 >> 5; sx++)
                areas[map_sector_at((uint16_t)(sx << 10), (uint16_t)(sy << 10)).area & 63] = 1;
    int added = 0;
    for (int a = 0; a < 64; a++) {
        if (!areas[a]) continue;
        uint8_t bank;
        uint16_t p[0x28];
        const int n = map_area_objects((uint8_t)a, &bank, p);
        for (int k = 0; k < n; k++) {
            const unsigned o = p[k] - 0x8000u;
            const uint8_t type = prg8(bank, o) & 0x3f;
            const int ox = (prg8(bank, o) & 0xc0) | prg8(bank, o + 1) << 8;
            const int oy = (prg8(bank, o + 2) & 0xc0) | prg8(bank, o + 3) << 8;
            if (map_sector_at((uint16_t)ox, (uint16_t)oy).area != a) continue; /* another area's */
            if (!room_of(ox >> 5, oy >> 5, 1)) continue;
            if (last && autosave_is_phone(bank, p[k])) { mark(ox, oy, MARK_PHONE, 0); continue; }
            if (type < 1 || type > 4) continue; /* DOOR, DOOR_UNK, STAIRS, HOLE */
            if (underground_door(bank, p[k])) s_underground = 1;
            const int tx = (prg8(bank, o + 4) | prg8(bank, o + 5) << 8) & 0xffc0;
            const int ty = (prg8(bank, o + 6) | prg8(bank, o + 7) << 8) & 0xffc0;
            const int from = room_of(ox >> 5, oy >> 5, 1);
            if (same_map(map_sector_at((uint16_t)tx, (uint16_t)ty).palette)) {
                if (!last && flood(tx >> 5, ty >> 5)) added = 1;
                const int to = room_of(tx >> 5, ty >> 5, 2);
                if (last && to && to != from && s_links < MAX_LINKS) {
                    s_link[s_links].a = (uint8_t)from;
                    s_link[s_links].b = (uint8_t)to;
                    const int way = stairs_way(bank, p[k]);
                    s_link[s_links].floors = (int8_t)(way != NOT_NAMED ? way : type >= 3 ? STAIRS_UNKNOWN : 0);
                    s_links++;
                }
            } else if (last) {
                /* name 1: out to the open air (the overworld's palettes) */
                const uint8_t tp = map_sector_at((uint16_t)tx, (uint16_t)ty).palette;
                mark(ox, oy, MARK_EXIT, (tp == 1 || tp == 2) && !same_map(1));
                s_room[from].out = 1;
            }
        }
    }
    return added;
}

/* A building's rooms stacked like its floors. The game does not say
 * which way stairs go; the disassembly's names do for most (stairs_way).
 * A room with a way out of the building is the ground floor, and doors
 * and named stairs are followed from it first: a room upstairs may have
 * its own way out (the zoo's). Then the other rooms with a way out are
 * ground floors, and only then do stairs without a name lead a floor
 * away from the ground. Without a way out, the party's room is the
 * ground floor. A floor's rooms sit side by side in the order they were
 * reached, so rooms joined by a door sit together, higher floors above. */
enum { NO_FLOOR = -1000 };
/* Stairs without a name between two rooms (the way back may be a door). */
static int unknown_stairs(int a, int b) {
    for (int i = 0; i < s_links; i++)
        if (s_link[i].floors == STAIRS_UNKNOWN && ((s_link[i].a == a && s_link[i].b == b) || (s_link[i].a == b && s_link[i].b == a))) return 1;
    return 0;
}
static int s_order[MAX_ROOMS];
static void lay_out(void) {
    int *queue = s_order, head = 0, tail = 0;
    for (int id = 1; id <= s_rooms; id++) s_room[id].floor = NO_FLOOR;
    for (;;) {
        /* Doors and named stairs from the rooms placed so far. */
        while (head < tail) {
            const int id = queue[head++];
            for (int i = 0; i < s_links; i++) {
                const int fwd = s_link[i].a == id, other = fwd ? s_link[i].b : s_link[i].b == id ? s_link[i].a : 0;
                if (!other || s_room[other].floor != NO_FLOOR || unknown_stairs(id, other)) continue;
                s_room[other].floor = s_room[id].floor + (fwd ? s_link[i].floors : -s_link[i].floors);
                queue[tail++] = other;
            }
        }
        /* Then a ground floor not reached yet, then stairs that do not
         * say (a floor away from the ground), then whatever is left. */
        int next = 0, floor = 0;
        for (int id = 1; id <= s_rooms && !next; id++)
            if (s_room[id].floor == NO_FLOOR && s_room[id].out) next = id;
        for (int k = 0; k < tail && !next; k++)
            for (int i = 0; i < s_links && !next; i++) {
                const int id = queue[k], fwd = s_link[i].a == id, other = fwd ? s_link[i].b : s_link[i].b == id ? s_link[i].a : 0;
                if (!other || s_room[other].floor != NO_FLOOR) continue;
                next = other;
                floor = s_room[id].floor + (s_room[id].floor < 0 ? -1 : 1);
            }
        for (int id = 1; id <= s_rooms && !next; id++)
            if (s_room[id].floor == NO_FLOOR) next = id;
        if (!next) break;
        s_room[next].floor = floor;
        queue[tail++] = next;
    }
    /* Floors from 0 (the lowest, a basement if any) to top. */
    int low = 0, top = 0;
    for (int id = 1; id <= s_rooms; id++)
        if (s_room[id].floor < low) low = s_room[id].floor;
    for (int id = 1; id <= s_rooms; id++) {
        s_room[id].floor -= low;
        if (s_room[id].floor > top) top = s_room[id].floor;
    }
    /* Each floor a row, from the top floor down; a floor wider than two
     * screens wraps onto more rows. */
    int widest = 0;
    for (int id = 1; id <= s_rooms; id++) {
        if (scrap(id)) continue;
        const int w = (s_room[id].x1 - s_room[id].x0 + 1) * 2;
        if (w > widest) widest = w;
    }
    const int limit = widest > 2 * g_fb.w ? widest : 2 * g_fb.w;
    s_w = s_h = 0;
    int y = 0;
    for (int f = top; f >= 0; f--) {
        int first = 1;
        while (first <= s_rooms) {
            /* The rooms of this row: from `first`, until the limit. */
            int x = 0, h = 0, last = first - 1;
            for (int k = first; k <= s_rooms; k++) {
                const int id = s_order[k - 1];
                if (s_room[id].floor != f || scrap(id)) continue;
                const int w = (s_room[id].x1 - s_room[id].x0 + 1) * 2;
                if (x > 0 && x + GAP + w > limit) break;
                x += (x ? GAP : 0) + w;
                const int rh = (s_room[id].y1 - s_room[id].y0 + 1) * 2;
                if (rh > h) h = rh;
                last = k;
            }
            if (!h) break;
            int cx = 0;
            for (int k = first; k <= last; k++) {
                const int id = s_order[k - 1];
                if (s_room[id].floor != f || scrap(id)) continue;
                s_room[id].ix = cx;
                s_room[id].iy = y + h - (s_room[id].y1 - s_room[id].y0 + 1) * 2; /* on the floor line */
                cx += (s_room[id].x1 - s_room[id].x0 + 1) * 2 + GAP;
            }
            if (x > s_w) s_w = x;
            y += h + GAP;
            first = last + 1;
        }
    }
    s_h = y > 0 ? y - GAP : 0;
}

/* The PSI Teleport places' names: Teleport's choicer entries follow the
 * item table (entry $80 + i, choicers.asm), each starting with its
 * name's address in the same bank. Read through that pointer, a mod that
 * moves or rewrites the names (MOTHER Restored) shows its own. */
static void teleport_name(int i, uint8_t name[16]) {
    const unsigned e = ROM_ItemTable + (0x80u + (unsigned)i) * 8u;
    const unsigned ptr = rom_at(e) | (rom_at(e + 1) << 8);
    memset(name, 0, 16);
    for (int k = 0; k < 15; k++) {
        uint8_t c;
        /* MOTHER (Japan) keeps them in WRAM ($6D00.., copied there). */
        if (ptr >= 0x6000 && ptr < 0x8000) c = g_wram[(ptr - 0x6000 + (unsigned)k) & 0x1fff];
        else {
            const unsigned at = ROM_ItemTable - (CPU_ItemTable - ptr) + (unsigned)k;
            if (at >= g_rom.file_size) break;
            c = rom_at(at);
        }
        if (!(name[k] = c)) break;
    }
}

static void build(void) {
    const uint8_t *lead = &g_wram[RAM_object_memory - 0x6000];
    const uint16_t lx = (uint16_t)(lead[OBJM_XPOS] | (lead[OBJM_XPOS + 1] << 8));
    const uint16_t ly = (uint16_t)(lead[OBJM_YPOS] | (lead[OBJM_YPOS + 1] << 8));
    s_pal = g_ram[RAM_map_current_palette] & 0x3f;
    s_marks = 0;
    s_rooms = 0;
    s_links = 0;
    s_underground = 0;
    free(s_img);
    s_img = NULL;
    s_w = s_h = 0;
    memset(s_have, 0, sizeof(s_have)); /* palettes change with the story (GetMetaSaveA) */
    free(s_in);
    free(s_drawn);
    s_in = calloc(TILES * TILES, 1);
    s_drawn = calloc(TILES * TILES, 1);
    s_queue = malloc(TILES * TILES * sizeof(uint32_t));
    if (!s_in || !s_drawn || !s_queue) goto done;

    if (getenv("M1_DEBUG"))
        fprintf(stderr, "[map] palette %02X area %02X\n", s_pal, map_sector_at(lx, ly).area);
    if (!flood(lx >> 5, ly >> 5)) goto done;
    /* Indoors, only the room the party is in; outdoors (palettes 1, 2) the
     * whole map, and in Mt. Itoi's caves (their music, $0B, which the doors
     * into them set) the caves the doors join, to find the way through. */
    const int indoors = !(s_pal == 1 || s_pal == 2);
    const int itoi_caves = (W(xpos_music) & 0x3f) == 0x0b;
    if (!indoors || itoi_caves)
    while (doors(0)) {}
    /* Only a scrap by the party, joined to nothing (furniture in a dark
     * room, whose walls are drawn in black: the 25th Anniversary's
     * Rosemary house): not on the map, as when nothing is near. */
    if (s_rooms == 1 && s_room[1].tiles < 24) { s_rooms = 0; goto done; }
    doors(1);
    /* Where PSI Teleport lands: ItemTable entries $80-$87 (choicerDef). */
    for (int i = 0; i < 8; i++) {
        const unsigned a = ROM_ItemTable + (0x80u + (unsigned)i) * 8u;
        int x = (rom_at(a + 2) | rom_at(a + 3) << 8) & 0xffc0, y = (rom_at(a + 4) | rom_at(a + 5) << 8) & 0xffc0;
        if (i == 0) {
            /* My Home: over Ninten's house, not where Teleport lands (by
             * Pippi's house): where its front door lets out
             * (OBJ_MYHOME_HOUSEEXIT's destination), raised by the house's
             * height (40 pixels, 4 units a pixel). */
            const unsigned o = CPU_OBJ_MYHOME_HOUSEEXIT - 0x8000u;
            const int dx = (prg8(BANK_OBJ_MYHOME_HOUSEEXIT, o + 4) | prg8(BANK_OBJ_MYHOME_HOUSEEXIT, o + 5) << 8) & 0xffc0;
            const int dy = (prg8(BANK_OBJ_MYHOME_HOUSEEXIT, o + 6) | prg8(BANK_OBJ_MYHOME_HOUSEEXIT, o + 7) << 8) & 0xffc0;
            if (abs(dx - x) < 0x1000 && abs(dy - y) < 0x1000 && ours(dx >> 5, (dy - 160) >> 5)) { x = dx; y = dy - 160; }
        }
        if (ours(x >> 5, y >> 5) && room_near(x >> 5, y >> 5, 2)) mark(x, y, MARK_NAME, i);
    }
    lay_out();
    if (getenv("M1_DEBUG"))
        for (int id = 1; id <= s_rooms; id++) fprintf(stderr, "[map] room %d floor %d%s\n", id, s_room[id].floor, s_room[id].out ? " (way out)" : "");
    if (getenv("M1_DEBUG"))
        for (int i = 0; i < s_links; i++) fprintf(stderr, "[map] link %d-%d %d\n", s_link[i].a, s_link[i].b, s_link[i].floors);
    free(s_cell);
    s_img = malloc((size_t)s_w * (size_t)s_h);
    s_cell = calloc((size_t)(s_w / 2) * (size_t)(s_h / 2), sizeof(uint32_t));
    if (!s_img || !s_cell) { free(s_img); s_img = NULL; s_w = s_h = 0; goto done; }
    memset(s_img, 0x0f, (size_t)s_w * (size_t)s_h);
    /* Each room: its tiles, and the black ones next to them (its floors). */
    for (int id = 1; id <= s_rooms; id++)
        for (int ty = s_room[id].y0; ty <= s_room[id].y1 && !scrap(id); ty++)
            for (int tx = s_room[id].x0; tx <= s_room[id].x1; tx++) {
                if (s_in[at(tx, ty)] != id && (s_in[at(tx, ty)] || drawn(tx, ty) || room_near(tx, ty, 2) != id)) continue;
                const uint8_t *rgb = pal_of(map_sector_at((uint16_t)(tx * 32), (uint16_t)(ty * 32)).palette);
                const MapTile m = map_tile_own((uint16_t)(tx * 32), (uint16_t)(ty * 32));
                const uint8_t *q = quarters_of(m.chr_bank, m.tile, black(rgb[0]));
                const int ix = s_room[id].ix + (tx - s_room[id].x0) * 2, iy = s_room[id].iy + (ty - s_room[id].y0) * 2;
                s_cell[(iy / 2) * (s_w / 2) + ix / 2] = ((uint32_t)tx | (uint32_t)ty << 11) + 1;
                for (int k = 0; k < 4; k++) {
                    const int ci = q[k] - 1;
                    s_img[(iy + (k >> 1)) * s_w + ix + (k & 1)] = ci ? rgb[m.palette * 4 + ci] : rgb[0];
                }
            }
    /* Marks to map pixels. */
    int n = 0;
    for (int i = 0; i < s_marks; i++) {
        int ix, iy;
        if (!to_map(s_mark[i].x, s_mark[i].y, &ix, &iy)) continue;
        s_mark[n] = s_mark[i];
        s_mark[n].x = ix;
        s_mark[n].y = iy;
        n++;
    }
    s_marks = n;
    if (!to_map(lx, ly, &s_px, &s_py)) s_px = s_py = 0;
    s_pfx = (float)s_px;
    s_pfy = (float)s_py;
    s_cx = s_px;
    s_cy = s_py;
done:
    /* The room lookups are kept until the next build: the second screen
     * finds the party on the map with them (to_map). */
    free(s_queue);
    s_queue = NULL;
}

/* ------------------------------------------------------------------ */
/* Showing it                                                           */

/* Screen pixels per map pixel (4 game pixels): zoom 0 1 (a quarter of
 * the game's size, the shrunk picture), 1 2 (half), 2 4 (its own size). */
#ifndef WORLD_MAP_SECOND
enum { ZOOMS = 3 };
static int zoom_num(void) { return 1 << s_zoom; }
static int zoom_den(void) { return 1; }

/* Keep the view on the map: centred where the map is smaller than it. */
static void clamp_view(void) {
    const int vw = g_dst.w * zoom_den() / zoom_num(), vh = g_dst.h * zoom_den() / zoom_num();
    if (s_w <= vw) s_cx = s_w / 2;
    else s_cx = s_cx < vw / 2 ? vw / 2 : s_cx > s_w - vw / 2 ? s_w - vw / 2 : s_cx;
    if (s_h <= vh) s_cy = s_h / 2;
    else s_cy = s_cy < vh / 2 ? vh / 2 : s_cy > s_h - vh / 2 ? s_h - vh / 2 : s_cy;
}
#endif

/* More rooms than this (MOTHER's mazes of a house, the Rosemary house's
 * thirty) make no readable map: none is shown, as the town map does
 * indoors. Nor is one of Magicant's underground. */
enum { MAX_MAP_ROOMS = 12 };

#ifndef WORLD_MAP_SECOND
void world_map_reset(void) { s_open = 0; }

int world_map_run(void) {
    build();
    if (s_img && (s_rooms > MAX_MAP_ROOMS || s_underground)) {
        free(s_img);
        s_img = NULL;
        return 0;
    }
    if (!s_img) return 0;
    /* Start at a quarter of the game's size. */
    s_zoom = 0;
    if (getenv("M1_DEBUG"))
        fprintf(stderr, "[map] %dx%d px, %d rooms, %d marks, zoom %d\n", s_w, s_h, s_rooms, s_marks, s_zoom);
    /* Debug: M1_MAP_DUMP=path saves the whole map (the quarter-size
     * picture) as a PPM. */
    if (getenv("M1_MAP_DUMP")) {
        FILE *f = fopen(getenv("M1_MAP_DUMP"), "wb");
        if (f) {
            fprintf(f, "P6 %d %d 255\n", s_w, s_h);
            for (int i = 0; i < s_w * s_h; i++) {
                const uint32_t c = g_nes_rgb[s_img[i]];
                const uint8_t rgb[3] = { (uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c };
                fwrite(rgb, 1, 3, f);
            }
            fclose(f);
        }
    }
    s_open = 1;
    clamp_view();
    Z(pad1_forced) = 0;
    for (;;) {
        WaitXFrames_Min1(1);
        const uint8_t p = Z(pad1_forced), h = Z(pad1_hold);
        Z(pad1_forced) = 0;
        if (p & 0x70) break; /* B, Select or Start */
        if (p & 0x80) s_zoom = (s_zoom + 1) % ZOOMS; /* A: zoom */
        const int step = 4 / zoom_num();
        if (h & 0x01) s_cx += step; /* right */
        if (h & 0x02) s_cx -= step;
        if (h & 0x04) s_cy += step; /* down */
        if (h & 0x08) s_cy -= step;
        clamp_view();
    }
    s_open = 0;
    Z(pad1_forced) = 0;
    return 1;
}

#endif

/* What draw_view draws into: g_dst's rectangle. */
static int s_vx, s_vy, s_vw, s_vh;

static void dot(int x, int y, int r, uint8_t c) {
    for (int j = -r; j <= r; j++)
        for (int i = -r; i <= r; i++) {
            const int px = x + i, py = y + j;
            if (px >= s_vx && py >= s_vy && px < s_vx + s_vw && py < s_vy + s_vh && px < g_dst.w && py < g_dst.h)
                g_dst.px[py * g_dst.w + px] = g_nes_rgb[c];
        }
}

/* The map into g_dst's rectangle x0,y0,W,H: map pixel cx,cy at its
 * centre, `scale` screen pixels per map pixel (a map pixel is 4x4 game
 * pixels). */
static void draw_view(int x0, int y0, int W, int H, float cx, float cy, float scale) {
    s_vx = x0; s_vy = y0; s_vw = W; s_vh = H;
    if (x0 < 0) { W += x0; x0 = 0; }
    if (y0 < 0) { H += y0; y0 = 0; }
    if (x0 + W > g_dst.w) W = g_dst.w - x0;
    if (y0 + H > g_dst.h) H = g_dst.h - y0;
    if (W <= 0 || H <= 0) return;
    if (scale < 2.0f) {
        /* Far out: the shrunk picture. */
        for (int y = 0; y < H; y++) {
            const int iy = (int)floorf(cy + (y - H / 2) / scale);
            uint32_t *row = &g_dst.px[(y0 + y) * g_dst.w + x0];
            for (int x = 0; x < W; x++) {
                const int ix = (int)floorf(cx + (x - W / 2) / scale);
                row[x] = g_nes_rgb[(ix >= 0 && iy >= 0 && ix < s_w && iy < s_h) ? s_img[iy * s_w + ix] : 0x0f];
            }
        }
    } else {
        /* Close up: the game's own tiles, pixel for pixel (game pixels
         * per screen pixel 4/scale). */
        const int cw = s_w / 2, ch = s_h / 2;
        uint32_t last = 0;
        const uint8_t *chr = NULL, *rgb = NULL;
        int pal4 = 0;
        for (int y = 0; y < H; y++) {
            const int gy = (int)floorf(cy * 4 + (y - H / 2) * 4 / scale);
            uint32_t *row = &g_dst.px[(y0 + y) * g_dst.w + x0];
            for (int x = 0; x < W; x++) {
                const int gx = (int)floorf(cx * 4 + (x - W / 2) * 4 / scale);
                uint8_t c = 0x0f;
                if (gx >= 0 && gy >= 0 && gx < cw * 8 && gy < ch * 8) {
                    const uint32_t cell = s_cell[(gy >> 3) * cw + (gx >> 3)];
                    if (cell) {
                        if (cell != last) {
                            last = cell;
                            const uint16_t wx = (uint16_t)(((cell - 1) & 0x7ff) * 32), wy = (uint16_t)(((cell - 1) >> 11) * 32);
                            const MapTile m = map_tile_own(wx, wy);
                            chr = chr_tile(m.chr_bank, m.tile);
                            rgb = pal_of(map_sector_at(wx, wy).palette);
                            pal4 = m.palette * 4;
                        }
                        const int r = gy & 7, b = 7 - (gx & 7);
                        const int ci = ((chr[r] >> b) & 1) | (((chr[r + 8] >> b) & 1) << 1);
                        c = ci ? rgb[pal4 + ci] : rgb[0];
                    }
                }
                row[x] = g_nes_rgb[c];
            }
        }
    }
    /* Map pixels to the screen. */
#define SX(ix) (x0 + W / 2 + (int)floorf(((ix) - cx) * scale))
#define SY(iy) (y0 + H / 2 + (int)floorf(((iy) - cy) * scale))
    const int r = scale >= 4 ? 3 : scale >= 2 ? 2 : 1;
    for (int i = 0; i < s_marks; i++) {
        const int x = SX(s_mark[i].x + 2), y = SY(s_mark[i].y + 2);
        /* Ways out: green and bigger out into the open air, magenta to
         * other places (a cellar, another map); phones light blue. */
        if (s_mark[i].kind == MARK_EXIT && s_mark[i].name) { dot(x, y, r + 2, 0x0f); dot(x, y, r + 1, 0x2a); }
        else if (s_mark[i].kind == MARK_EXIT) { dot(x, y, r + 1, 0x0f); dot(x, y, r, 0x24); }
        else if (s_mark[i].kind == MARK_PHONE) { dot(x, y, r + 1, 0x0f); dot(x, y, r, 0x21); }
    }
    for (int i = 0; i < s_marks; i++) {
        if (s_mark[i].kind != MARK_NAME) continue;
        uint8_t name[16];
        teleport_name(s_mark[i].name, name);
        const int len = (int)strlen((const char *)name);
        int tx = SX(s_mark[i].x) - len * 4;
        const int ty = SY(s_mark[i].y) - 20;
        if (ty < y0 || ty + 8 > y0 + H || tx + len * 8 <= x0 || tx >= x0 + W) continue;
        /* Half off the edge: moved in, whole. */
        if (tx < x0) tx = x0;
        if (tx + len * 8 > x0 + W) tx = x0 + W - len * 8;
        options_draw_game_text(tx, ty, name, 15);
    }
    /* The party: a blinking marker. */
    const int sx = SX(s_pfx), sy = SY(s_pfy);
    const int on = (REAL_FRAMES() >> 4) & 1;
    dot(sx, sy, 3, 0x0f);
    dot(sx, sy, 2, on ? 0x30 : 0x16);
    dot(sx, sy, 1, 0x16);
#undef SX
#undef SY
}

#ifndef WORLD_MAP_SECOND
int world_map_draw(void) {
    if (!s_open || !s_img) return 0;
    draw_view(0, 0, g_dst.w, g_dst.h, (float)s_cx, (float)s_cy, (float)zoom_num());
    return 1;
}
#endif

/* ------------------------------------------------------------------ */
/* The second screen's map                                              */
/* Compiled in its own copy of this file (second_map.c, WORLD_MAP_SECOND), */
/* with its own picture and rooms: it builds on a thread of its own (the   */
/* overworld takes a while), never touching the map Select opens.          */

#ifdef WORLD_MAP_SECOND
static const uint8_t *lead_object(void) { return &g_wram[RAM_object_memory - 0x6000]; }

/* The party's place on the map built; 0 if it is not on it. *fx, *fy
 * get it to a fraction of a map pixel (the marker glides with them). */
static int party_on_map(int *x, int *y, float *fx, float *fy) {
    if (!s_img || !s_in) return 0;
    const uint8_t *lead = lead_object();
    int lx = lead[OBJM_XPOS] | (lead[OBJM_XPOS + 1] << 8), ly = lead[OBJM_YPOS] | (lead[OBJM_YPOS + 1] << 8);
#ifdef WORLD_MAP_SECOND
    /* Where the party is drawn: the camera, which glides through each
     * step, while the position jumps a cell at its start (the lead is at
     * the camera + $1E0, $1C0, as the party's sprite is in the middle of
     * the view). Not if it is far off (a scene, a door). */
    uint16_t cx, cy;
    if (render_field_camera(&cx, &cy)) {
        const int sx = (uint16_t)(cx + 0x1e0), sy = (uint16_t)(cy + 0x1c0);
        if (abs(sx - lx) <= 64 && abs(sy - ly) <= 64) { lx = sx; ly = sy; }
    }
#endif
    if (!to_map(lx, ly, x, y)) return 0;
    *fx = *x + (float)((lx - (s_room[room_of(lx >> 5, ly >> 5, 2)].x0 << 5)) % UNITS_PER_PX) / UNITS_PER_PX;
    *fy = *y + (float)((ly - (s_room[room_of(lx >> 5, ly >> 5, 2)].y0 << 5)) % UNITS_PER_PX) / UNITS_PER_PX;
    return 1;
}

static int usable(void) { return s_img && s_rooms <= MAX_MAP_ROOMS && !s_underground; }

static int s_generation;
static SDL_Thread *s_thread;
static SDL_AtomicInt s_busy;
static uint32_t s_built_at;
static Uint64 s_t0;

/* The build reads the game's RAM while the game runs on: the map data and
 * the party's place, which the game changes only as it moves (a place is
 * checked again before it is used, party_on_map). */
static int SDLCALL build_thread(void *unused) {
    (void)unused;
    build();
    SDL_SetAtomicInt(&s_busy, 0);
    return 0;
}

static int finished(void) {
    if (!s_thread || SDL_GetAtomicInt(&s_busy)) return !s_thread;
    SDL_WaitThread(s_thread, NULL);
    s_thread = NULL;
    s_generation++;
    if (getenv("M1_DEBUG"))
        fprintf(stderr, "[map] second screen: built %dx%d, %d rooms in %.1f ms\n", s_w, s_h, s_rooms, (SDL_GetTicksNS() - s_t0) / 1e6);
    return 1;
}

int world_map_generation(void) { return s_generation; }

int world_map_track(void) {
    if (!finished()) return -1;
    /* Only on the field, settled (not mid-fade, nor on the title). */
    if (!g_field_visible || Z(fade_flag) || g_main_menu) return usable();
    int x, y;
    float fx, fy;
    const int same = s_img && (g_ram[RAM_map_current_palette] & 0x3f) == s_pal && party_on_map(&x, &y, &fx, &fy);
    if (same) {
        s_px = x;
        s_py = y;
        s_pfx = fx;
        s_pfy = fy;
        return usable();
    }
    if (s_built_at && REAL_FRAMES() - s_built_at < 60) return usable();
    s_built_at = REAL_FRAMES() ? REAL_FRAMES() : 1;
    s_t0 = SDL_GetTicksNS();
    SDL_SetAtomicInt(&s_busy, 1);
    s_thread = SDL_CreateThread(build_thread, "second screen map", NULL);
    if (!s_thread) { /* no thread: here and now */
        build();
        SDL_SetAtomicInt(&s_busy, 0);
        s_generation++;
        return usable();
    }
    /* A small place is done at once: wait a moment for it rather than
     * show nothing for a frame. */
    for (int i = 0; i < 12 && SDL_GetAtomicInt(&s_busy); i++) SDL_DelayNS(1000000);
    /* Headless (tests): frames don't keep time, so wait for it all. */
    while (!video_window() && SDL_GetAtomicInt(&s_busy)) SDL_DelayNS(1000000);
    return finished() ? usable() : -1;
}

void world_map_track_stop(void) {
    if (s_thread) SDL_WaitThread(s_thread, NULL);
    s_thread = NULL;
}

void world_map_size(int *w, int *h) { *w = s_w; *h = s_h; }
void world_map_party(float *x, float *y) {
    /* (Just built: the whole map pixel the build found.) */
    if ((int)s_pfx != s_px || (int)s_pfy != s_py) { s_pfx = (float)s_px; s_pfy = (float)s_py; }
    *x = s_pfx;
    *y = s_pfy;
}

void world_map_draw_view(int x, int y, int w, int h, float cx, float cy, float scale) {
    if (!s_thread && usable()) draw_view(x, y, w, h, cx, cy, scale);
}
#endif
