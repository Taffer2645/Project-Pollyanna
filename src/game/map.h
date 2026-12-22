#pragma once
#include <stdint.h>

/* World coordinates are the game's: 4 units per pixel, 16-bit, $40 units
 * per 16px map cell. The world is one 16384 x 16384 px grid; separate maps
 * (towns, interiors, dungeons) are regions of it told apart by palette.
 *
 * Layout (from GetCurrentSector / Draw_NewChunk / SwapPatternTables):
 *  - sector, 256x256 px: 4 bytes {palette, area, tileset1, tileset2} at
 *    PRG bank ((yh>>4)&$E)|1, $1800 + ((yh>>2)&7)*$100 + (xh&$FC);
 *  - chunk, 64x64 px: selector byte at bank (yh>>4)&$E, ((yh&$1F)<<8)|xh;
 *    bit 7 = take the selector from save meta, bit 6 = tileset 2;
 *  - cell, 16x16 px: metatile at bank ((ts&$3F)>>1)|1, (ts&3)*$400 +
 *    sel*16 + cell (palette in the top 2 bits at +$1000);
 *  - metatile: 4 tile bytes at +$1000 + (ts&3)*$200 + mt*4 (low 6 bits). */

typedef struct MapSector {
    uint8_t palette, area, ts1, ts2;
} MapSector;

MapSector map_sector_at(uint16_t wx, uint16_t wy);

/* One 8x8 background tile at world position (any point inside it). */
typedef struct MapTile {
    uint8_t chr_bank;   /* 1KB CHR bank */
    uint8_t tile;       /* 0..63 within the bank */
    uint8_t palette;    /* BG palette 0..3 */
    uint8_t metatile;   /* bit 7 = tileset 2 (for collision lookups) */
    uint8_t slot;       /* 0: the first tileset (CHR $1000), 1: the second ($1400) */
} MapTile;

/* Uses the tileset pair of the cell's own sector, which is what the map
 * data intends; the NES could only show one pair at a time, chosen near the
 * screen centre. Regions with another palette (other maps) show the null
 * chunk, as on the NES. */
MapTile map_tile_at(uint16_t wx, uint16_t wy);
/* The same, always from the cell's own sector (whatever map is shown):
 * the world map draws other regions with it. */
MapTile map_tile_own(uint16_t wx, uint16_t wy);

/* The object list of an area (SetObjectBank, B30_1e29, B30_1e4b): its
 * object data pointers, in object bank *bank; returns how many. */
int map_area_objects(uint8_t area, uint8_t *bank, uint16_t ptrs[0x28]);
/* 1 when a door, stairs or hole of the cell's area is on that 16x16 cell. */
int map_door_at(uint16_t wx, uint16_t wy);
