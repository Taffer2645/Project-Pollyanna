/* Enemy pictures from the ROM (enemy_art.h). The data path is the
 * battle's: the group (BATTLES_START, 10 bytes: four id/letter pairs,
 * position, music|palette), the enemy's stats (STATS_START + id*32:
 * byte 4 ggggss.., byte $1F the 1KB CHR page), its tile arrangement
 * (ENEMY_TILE_POINTERS[g]: rows, cols, vofs, tile ids; B23_028a) and the
 * group's palette (Battle_Palettes + n*32; BattleMain). */
#include "game/enemy_art.h"
#include "game/port.h"
#include "gfx/render.h"
#include "rom/rom.h"
#include <string.h>

int enemy_group_member(uint8_t group, int n) {
    const unsigned g = ROM_BATTLES_START + group * 10u;
    for (int k = 0; k < 4; k++) {
        const uint8_t e = rom_at(g + k * 2), letter = rom_at(g + k * 2 + 1);
        if (e != 0xff && !(letter & 0x80) && n-- == 0) return e; /* not a called-in one */
    }
    return -1;
}

int enemy_group_count(uint8_t group) {
    int n = 0;
    while (n < 4 && enemy_group_member(group, n) >= 0) n++;
    return n;
}

int enemy_art_for_group(uint8_t group, uint32_t *px, int *w, int *h) { return enemy_art_member(group, 0, px, w, h); }

int enemy_art_member(uint8_t group, int n, uint32_t *px, int *w, int *h) {
    const unsigned g = ROM_BATTLES_START + group * 10u;
    const int id = enemy_group_member(group, n);
    if (id < 0) return 0;
    const unsigned s = ROM_STATS_START + (unsigned)id * 32u;
    const uint8_t b4 = rom_at(s + 4), page = rom_at(s + 0x1f);
    if (!page) return 0;
    const unsigned gtile = b4 >> 4, subpal = (b4 >> 2) & 3;
    const unsigned pal = ROM_Battle_Palettes + (rom_at(g + 9) & 0x0f) * 32u;
    const unsigned p = (unsigned)(rom_at(ROM_ENEMY_TILE_POINTERS + gtile * 2) | (rom_at(ROM_ENEMY_TILE_POINTERS + gtile * 2 + 1) << 8));
    const int rows = prg8(0x16, p), cols = prg8(0x16, p + 1);
    if (rows <= 0 || cols <= 0 || rows * 8 > ENEMY_ART_MAX || cols * 8 > ENEMY_ART_MAX) return 0;
    uint32_t colour[4] = { 0 };
    for (int c = 1; c < 4; c++) colour[c] = 0xff000000u | (g_nes_rgb[rom_at(pal + subpal * 4 + c) & 0x3f] & 0xffffffu);
    memset(px, 0, sizeof(uint32_t) * ENEMY_ART_MAX * ENEMY_ART_MAX);
    for (int r = 0; r < rows; r++)
        for (int c = 0; c < cols; c++) {
            const uint8_t *t = chr_tile(page, prg8(0x16, p + 3 + r * cols + c));
            for (int y = 0; y < 8; y++)
                for (int x = 0; x < 8; x++) {
                    const int ci = ((t[y] >> (7 - x)) & 1) | (((t[y + 8] >> (7 - x)) & 1) << 1);
                    px[(r * 8 + y) * ENEMY_ART_MAX + c * 8 + x] = colour[ci];
                }
        }
    /* Crop to the drawn pixels. */
    int x0 = ENEMY_ART_MAX, y0 = ENEMY_ART_MAX, x1 = -1, y1 = -1;
    for (int y = 0; y < rows * 8; y++)
        for (int x = 0; x < cols * 8; x++)
            if (px[y * ENEMY_ART_MAX + x]) {
                if (x < x0) x0 = x;
                if (x > x1) x1 = x;
                if (y < y0) y0 = y;
                if (y > y1) y1 = y;
            }
    if (x1 < 0) return 0;
    *w = x1 - x0 + 1;
    *h = y1 - y0 + 1;
    for (int y = 0; y < *h; y++) memmove(&px[y * ENEMY_ART_MAX], &px[(y + y0) * ENEMY_ART_MAX + x0], sizeof(uint32_t) * (size_t)*w);
    return 1;
}
