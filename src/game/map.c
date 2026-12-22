#include "game/map.h"
#include "game/state.h"
#include "rom/rom.h"
#include <string.h>

MapSector map_sector_at(uint16_t wx, uint16_t wy) {
    const uint8_t xh = (uint8_t)(wx >> 8), yh = (uint8_t)(wy >> 8);
    const int bank = ((yh >> 4) & 0x0e) | 1;
    const unsigned off = 0x1800u + (((yh >> 2) & 7u) << 8) + (xh & 0xfcu);
    MapSector s;
    s.palette = prg8(bank, off + 0) & 0x3f;
    s.area    = prg8(bank, off + 1) & 0x3f;
    s.ts1     = prg8(bank, off + 2) & 0x3f;
    s.ts2     = prg8(bank, off + 3) & 0x3f;
    return s;
}

static uint8_t chunk_selector(uint16_t wx, uint16_t wy) {
    const uint8_t xh = (uint8_t)(wx >> 8), yh = (uint8_t)(wy >> 8);
    uint8_t sel = prg8((yh >> 4) & 0x0e, ((unsigned)(yh & 0x1f) << 8) | xh);
    if (sel & 0x80u)
        sel = g_wram[W_save_current - 0x6000 + (sel & 0x3fu)];
    return sel;
}

static MapTile tile_of(uint16_t wx, uint16_t wy, uint8_t sel, uint8_t ts1, uint8_t ts2);

MapTile map_tile_at(uint16_t wx, uint16_t wy) {
    const uint8_t cur_pal = g_ram[Z_map_current_palette] & 0x3f;
    const MapSector s = map_sector_at(wx, wy);
    /* Draw_NewChunk: another palette's sector is the null chunk, read
     * with the tilesets in use (SwapPatternTables puts the null tileset
     * there only while the party stands in such a sector). */
    if (s.palette != cur_pal)
        return tile_of(wx, wy, g_ram[Z_map_meta_nullchunk], g_ram[Z_map_tileset_1] & 0x3f,
                       g_ram[Z_map_tileset_2] & 0x3f);
    return tile_of(wx, wy, chunk_selector(wx, wy), s.ts1, s.ts2);
}

MapTile map_tile_own(uint16_t wx, uint16_t wy) {
    const MapSector s = map_sector_at(wx, wy);
    return tile_of(wx, wy, chunk_selector(wx, wy), s.ts1, s.ts2);
}

static MapTile tile_of(uint16_t wx, uint16_t wy, uint8_t sel, uint8_t ts1, uint8_t ts2) {

    const int chunk_sec = !!(sel & 0x40u);
    const uint8_t cts = chunk_sec ? ts2 : ts1;
    const int cbank = ((cts & 0x3f) >> 1) | 1;
    const unsigned cbase = (cts & 3u) * 0x400u + (sel & 0x3fu) * 16u;
    const unsigned cell = (((wy >> 6) & 3u) << 2) | ((wx >> 6) & 3u);
    uint8_t mt = prg8(cbank, cbase + cell);
    if (chunk_sec) mt ^= 0x80u;
    const uint8_t pal = prg8(cbank, 0x1000u + cbase + cell) >> 6;

    const int mt_sec = !!(mt & 0x80u);
    const uint8_t dts = mt_sec ? ts2 : ts1;
    const int dbank = ((dts & 0x3f) >> 1) | 1;
    const unsigned dbase = 0x1000u + (dts & 3u) * 0x200u + (mt & 0x7fu) * 4u;
    const unsigned q = (((wy >> 5) & 1u) << 1) | ((wx >> 5) & 1u);
    const uint8_t tile = (uint8_t)((prg8(dbank, dbase + q) & 0x3f) ^ (mt_sec ? 0x40 : 0));

    MapTile t;
    t.chr_bank = (tile & 0x40) ? ts2 : ts1;
    t.slot = (tile & 0x40) ? 1 : 0;
    t.tile = tile & 0x3f;
    t.palette = pal;
    t.metatile = mt;
    return t;
}

/* The object list of an area (SetObjectBank, B30_1e29, B30_1e4b): the
 * object data pointers, in object bank *bank. */
int map_area_objects(uint8_t area, uint8_t *bank, uint16_t ptrs[0x28]) {
    uint8_t i = area;
    if (i >= 0x2b) { *bank = 0x12; i = (uint8_t)(i - 0x2b); }
    else if (i >= 0x1a) { *bank = 0x11; i = (uint8_t)(i - 0x1a); }
    else *bank = 0x10;
    const unsigned t = i * 2u;
    const unsigned list = prg8(*bank, t) | (unsigned)prg8(*bank, t + 1) << 8;
    int n = 0;
    for (; n < 0x28; n++) {
        const unsigned a = list - 0x8000u + n * 2u;
        const unsigned p = prg8(*bank, a) | (unsigned)prg8(*bank, a + 1) << 8;
        if (!(p >> 8)) break;
        ptrs[n] = (uint16_t)p;
    }
    return n;
}

int map_door_at(uint16_t wx, uint16_t wy) {
    /* The last area's door cells, kept (enemies ask for every cell they
     * search). */
    static int cached = -1, n;
    static uint16_t cell[0x28][2];
    const uint8_t area = map_sector_at(wx, wy).area;
    if (cached != area) {
        uint8_t bank;
        uint16_t p[0x28];
        const int m = map_area_objects(area, &bank, p);
        n = 0;
        for (int k = 0; k < m; k++) {
            const unsigned o = p[k] - 0x8000u;
            const uint8_t type = prg8(bank, o) & 0x3f;
            if (type < 1 || type > 4) continue; /* DOOR, DOOR_UNK, STAIRS, HOLE */
            cell[n][0] = (uint16_t)(((prg8(bank, o) & 0xc0) | prg8(bank, o + 1) << 8) >> 6);
            cell[n][1] = (uint16_t)(((prg8(bank, o + 2) & 0xc0) | prg8(bank, o + 3) << 8) >> 6);
            n++;
        }
        cached = area;
    }
    for (int k = 0; k < n; k++)
        if (cell[k][0] == wx >> 6 && cell[k][1] == wy >> 6) return 1;
    return 0;
}
