#pragma once
#include <stdint.h>
#include "generated/rom_symbols.h"

/* Game state keeps the original memory layout: 2KB of NES RAM and the 8KB
 * of cartridge WRAM ($6000-$7FFF, object memory, flags and saves). Ported
 * routines read and write it by the disassembly's names, which lets any
 * frame be diffed byte-for-byte against the recomp. Native-only state (the
 * wide camera, effects, options) lives outside these arrays. */

extern uint8_t g_ram[0x800];
extern uint8_t g_wram[0x2000];

static inline uint8_t *mem_ptr(uint16_t addr) {
    if (addr < 0x2000) return &g_ram[addr & 0x7ff];
    if (addr >= 0x6000 && addr < 0x8000) return &g_wram[addr - 0x6000];
    return 0;
}
static inline uint8_t rd8(uint16_t addr) { uint8_t *p = mem_ptr(addr); return p ? *p : 0; }
static inline void wr8(uint16_t addr, uint8_t v) { uint8_t *p = mem_ptr(addr); if (p) *p = v; }
static inline uint16_t rd16(uint16_t addr) {
    return (uint16_t)(rd8(addr) | (rd8((uint16_t)(addr + 1)) << 8));
}
static inline void wr16(uint16_t addr, uint16_t v) {
    wr8(addr, (uint8_t)v);
    wr8((uint16_t)(addr + 1), (uint8_t)(v >> 8));
}

/* Zero-page names from ram.asm that the code uses directly. */
#define Z_map_tileset_1        RAM_map_tileset_1        /* $10 */
#define Z_map_tileset_2        RAM_map_tileset_2        /* $12 */
#define Z_map_current_palette  RAM_map_current_palette  /* $14 */
#define Z_map_area             RAM_map_area             /* $15 */
#define Z_map_meta_nullchunk   RAM_map_meta_nullchunk   /* $16 */
#define Z_map_meta_nulltileset RAM_map_meta_nulltilesetchr /* $17 */
#define Z_player_x             RAM_player_x             /* $18 */
#define Z_player_y             RAM_player_y             /* $1A */

/* save_file_current (the live save meta) at $7400. */
#define W_save_current 0x7400u

/* Initialise RAM/WRAM the way a new game does (starting_sram copied to the
 * current save). */
void state_new_game(void);
