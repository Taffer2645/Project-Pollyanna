#pragma once
#include <stdint.h>
#include "game/state.h"

/* What the game's code sees of the cartridge and PPU. This is not an
 * emulator: there is no CPU, and the PPU is a tile store that the native
 * renderer reads. It holds the MMC3 bank registers (so ROM pointers in game
 * data resolve the way the code expects), the nametables and palette the
 * game writes through its NMI queue, and the scroll registers. */

/* MMC3 bank register slots (BANK:: enum in hardware.asm). */
enum {
    BANK_CHR0000 = 0, BANK_CHR0800, BANK_CHR1000, BANK_CHR1400,
    BANK_CHR1800, BANK_CHR1C00, BANK_PRG8000, BANK_PRGA000,
};

typedef struct Hw {
    uint8_t bank[8];        /* MMC3 R0-R7 */
    uint8_t vram[0x800];    /* two nametables, vertical mirroring */
    uint8_t palette[32];
    uint16_t ppu_addr;
    uint8_t ppu_ctrl, ppu_mask;
    uint8_t scroll_x, scroll_y;
    uint8_t oam[256];       /* copied from shadow_oam at the start of NMI */
    uint8_t vram_written[0x800]; /* nametable bytes the game drew (UI) */
    uint8_t mirror;         /* MIRROR register: 0 vertical, 1 horizontal */
    uint8_t irq_reload;     /* IRQLATCH: scanlines between raster IRQs */
    /* An item used from the second screen: the windows it opens go into
     * a copy of the nametables, shown there instead of over the game
     * (hw_divert_windows, gfx/companion.c). */
    uint8_t divert;
    uint8_t divert_shown;   /* the copy may be shown (after its setup) */
    uint8_t vram2[0x800];
    uint8_t vram2_written[0x800];
    uint8_t vram2_hidden[0x800]; /* the command window's setup: shown only
                                  * where a menu in it waits (Who?) */
} Hw;

extern Hw g_hw;

void hw_reset(void);
/* On: the game's nametable reads and writes go to the copy (starting as
 * the nametables are now, nothing drawn); off: back to the real ones. */
void hw_divert_windows(int on);

/* CPU address space read through the current PRG banks ($8000-$FFFF), RAM
 * and WRAM. Used wherever the original reads through a pointer. */
uint8_t cpu_read(uint16_t addr);
static inline uint16_t cpu_read16(uint16_t addr) {
    return (uint16_t)(cpu_read(addr) | (cpu_read((uint16_t)(addr + 1)) << 8));
}
/* Writes to RAM/WRAM; writes to ROM space are ignored. */
void cpu_write(uint16_t addr, uint8_t v);

/* BANK_SWAP: A = bank number, X = slot. Mirrors current_banks in RAM. */
void bank_swap(uint8_t bank, uint8_t slot);
/* Restore the mapper select after an interrupt (no observable effect here,
 * kept so ports read like the original). */
static inline void bank_select_restore(uint8_t mode) { g_ram[RAM_bankswitch_mode] = mode; }

/* BANKSELECT/BANKDATA written directly (the raster IRQ handlers): changes
 * the live bank without touching current_banks. */
static inline void mmc3_bank_write(uint8_t select, uint8_t v) { g_hw.bank[select & 7] = v; }

/* Physical nametable byte (0..$7FF) for a PPU address in $2000-$2FFF. */
static inline unsigned nt_index(uint16_t a) {
    return g_hw.mirror ? (((a >> 1) & 0x400u) | (a & 0x3ffu)) : (a & 0x7ffu);
}

/* PPU access as the NMI commands use it. */
void ppu_set_addr(uint16_t addr);
void ppu_write(uint8_t v);
uint8_t ppu_read(void);   /* buffered like PPUDATA: returns the previous value */

/* CHR byte at PPU pattern address (0..$1FFF) through the current banks. */
uint8_t chr_read(uint16_t ppu_addr);
