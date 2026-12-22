#include "engine/hw.h"
#include "rom/rom.h"
#include "audio/apu.h"
#include <string.h>

Hw g_hw;
static uint8_t s_ppu_buffer;

void hw_reset(void) {
    memset(&g_hw, 0, sizeof(g_hw));
}

void hw_divert_windows(int on) {
    if (on && !g_hw.divert) {
        memcpy(g_hw.vram2, g_hw.vram, sizeof(g_hw.vram2));
        memset(g_hw.vram2_written, 0, sizeof(g_hw.vram2_written));
    }
    g_hw.divert = on ? 1 : 0;
    if (!on) g_hw.divert_shown = 0;
}

static uint8_t *nt_mem(unsigned i) { return g_hw.divert ? &g_hw.vram2[i] : &g_hw.vram[i]; }

uint8_t cpu_read(uint16_t addr) {
    if (addr < 0x2000) return g_ram[addr & 0x7ff];
    if (addr >= 0x6000 && addr < 0x8000) return g_wram[addr - 0x6000];
    if (addr >= 0x8000) {
        /* PRG mode 0 (the game never sets bit 6): $8000=R6, $A000=R7,
         * $C000-$FFFF fixed to the last two 8KB banks. */
        int bank;
        switch (addr >> 13) {
        case 4: bank = g_hw.bank[BANK_PRG8000]; break;
        case 5: bank = g_hw.bank[BANK_PRGA000]; break;
        case 6: bank = 30; break;
        default: bank = 31; break;
        }
        return prg8(bank, addr & 0x1fffu);
    }
    return 0; /* registers: the ports never read them through here */
}

void cpu_write(uint16_t addr, uint8_t v) {
    if (addr < 0x2000) g_ram[addr & 0x7ff] = v;
    else if (addr >= 0x4000 && addr <= 0x4017) apu_write(addr, v);
    else if (addr >= 0x6000 && addr < 0x8000) g_wram[addr - 0x6000] = v;
}

void bank_swap(uint8_t bank, uint8_t slot) {
    g_ram[RAM_bankswitch_mode] = slot;
    g_ram[RAM_current_banks + (slot & 7)] = bank;
    g_hw.bank[slot & 7] = bank;
}

static uint8_t *ppu_mem(uint16_t a) {
    a &= 0x3fff;
    if (a >= 0x3f00) {
        unsigned i = a & 0x1f;
        if ((i & 0x13) == 0x10) i &= 0x0f; /* $3F10/14/18/1C mirror $3F00.. */
        return &g_hw.palette[i];
    }
    if (a >= 0x2000) return nt_mem(nt_index(a));
    return 0; /* pattern tables are CHR ROM */
}

void ppu_set_addr(uint16_t addr) { g_hw.ppu_addr = addr & 0x3fff; }

static void ppu_advance(void) {
    g_hw.ppu_addr = (uint16_t)((g_hw.ppu_addr + ((g_hw.ppu_ctrl & 4) ? 32 : 1)) & 0x3fff);
}

void ppu_write(uint8_t v) {
    uint8_t *p = ppu_mem(g_hw.ppu_addr);
    if (p) *p = v;
    if (g_hw.ppu_addr >= 0x2000 && g_hw.ppu_addr < 0x3f00)
        (g_hw.divert ? g_hw.vram2_written : g_hw.vram_written)[nt_index(g_hw.ppu_addr)] = 1;
    ppu_advance();
}

uint8_t chr_read(uint16_t a) {
    a &= 0x1fff;
    /* With inversion (bit 7) the four 1KB banks are at $0000 and the two
     * 2KB banks at $1000. */
    if (g_ram[RAM_bankswitch_flags] & 0x80) a ^= 0x1000;
    unsigned bank1k;
    if (a < 0x1000) {
        const uint8_t r = g_hw.bank[(a < 0x800) ? 0 : 1] & 0xfe;
        bank1k = r + ((a >> 10) & 1);
    } else {
        bank1k = g_hw.bank[2 + ((a - 0x1000) >> 10)];
    }
    return g_rom.chr[((bank1k & 0xff) << 10) | (a & 0x3ff)];
}

uint8_t ppu_read(void) {
    const uint16_t a = g_hw.ppu_addr;
    uint8_t v;
    if (a >= 0x3f00) {
        v = *ppu_mem(a);
        s_ppu_buffer = *nt_mem(nt_index(a));
    } else {
        v = s_ppu_buffer;
        s_ppu_buffer = (a < 0x2000) ? chr_read(a) : *ppu_mem(a);
    }
    ppu_advance();
    return v;
}
