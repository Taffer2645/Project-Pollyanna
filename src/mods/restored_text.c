/* MOTHER Restored: the fan translation's text engine and window changes,
 * ported from the patch's 6502 code (see docs/MOTHER_RESTORED.md). Only
 * reached when the translation feature is on (RT_ON()). */
#include "mods/mods.h"
#include "game/port.h"
#include "rom/rom.h"
#include "game/text.h"
#include <string.h>

#define Q(i) g_ram[RAM_nmi_queue + (uint8_t)(i)]

/* $FEA2 / $FEB1: the first dialogue line's 32 bytes in the NMI queue
 * ($0444-$0463) are kept aside while menus reuse the queue. The patch
 * uses $0500 (freed by moving the palette buffers); the port keeps them
 * here. */
static uint8_t s_line[32];

void rt_save_line(void) {
    for (int x = 0x20; x; x--) s_line[x - 1] = Q(0x43 + x);
}

void rt_restore_line(void) {
    for (int x = 0x20; x; x--) Q(0x43 + x) = s_line[x - 1];
}

/* Window and tilepack addresses in PRG bank 0 that the patch moved. */
uint16_t rt_window(uint16_t addr) {
    switch (addr) {
    case 0x9317: return 0x9319; /* window_itemactions */
    case 0x935f: return 0x9361; /* cash_box_menu */
    case 0x936a: return 0x936c; /* cash_box_top_2 */
    case 0x938d: return 0x938f; /* cash_box_middle */
    case 0x951e: return 0x9518; /* setup_menu */
    default: return addr;
    }
}

/* $BF43 (DrawWindowMessagebox): messages listed at bank $13 $BF6C (20
 * ids, high byte first) use the large window $9689 and $F9 = $0A extra
 * rows; the rest the usual $926A with $F9 = 2. The current message id is
 * in $FA (high) / $FB (low). */
uint16_t rt_message_window(void) {
    for (uint8_t x = 0; x != 0x28; x = (uint8_t)(x + 2)) {
        const uint8_t hi = mod_patch_prg(0x13, (uint16_t)(0xbf6c + x));
        const uint8_t lo = mod_patch_prg(0x13, (uint16_t)(0xbf6d + x));
        if (hi == RT_ZP(0xfa) && lo == RT_ZP(0xfb)) {
            RT_ZP(0xf9) = 0x0a;
            return 0x9689;
        }
    }
    RT_ZP(0xf9) = 0x02;
    return 0x926a;
}

/* $BFBC: before the yes/no cursor of a custom menu or Dad's call, pad to
 * the length of the text just read ($0110, counted from 1). */
void rt_prompt_width(void) {
    uint8_t x = 0;
    do { x++; } while (g_ram[RAM_text_data_buffer + x] && x);
    RT_ZP(0x04) = x;
}

/* $BFA7: message $2E of the overworld LUT (using an item) reads its first
 * byte as $AE for items $4E-$52. */
uint8_t rt_message_lut(uint8_t x, uint8_t v) {
    const uint8_t item = g_ram[0x29];
    return (x == 0x2e && item >= 0x4e && item < 0x53) ? 0xae : v;
}

/* $8BE5 (via $FEED): the item's article, a string in bank 0 ($9780 +
 * item gives the low byte of its address in $97xx), queued at $0598 as
 * a [21 lo 97] print-string command that item names start with. */
void rt_item_article(void) {
    g_ram[0x598] = 0x21;
    g_ram[0x599] = prg8(0, 0x1780u + g_ram[0x29]);
    g_ram[0x59a] = 0x97;
    g_ram[0x59b] = 0x00;
}

/* ------------------------------------------------------------------ */
/* Battle messages ($8AD0 in bank 0, before each line is printed)       */

#define TB(i) g_ram[RAM_text_data_buffer + (uint8_t)(i)] /* $0110 */
#define WB(i) g_ram[0x160 + (uint8_t)(i)]               /* work line */

static uint16_t rt_zp16(uint8_t a) { return (uint16_t)(g_ram[a] | (g_ram[(uint8_t)(a + 1)] << 8)); }

/* $8B45: the pointer after a command byte, to $03/$04 and $FA/$FB. */
static void rt_text_ptr(uint8_t *x) {
    (*x)++;
    RT_ZP(0x03) = RT_ZP(0xfa) = TB(*x);
    (*x)++;
    RT_ZP(0x04) = RT_ZP(0xfb) = TB(*x);
    (*x)++;
}

/* $8B2F: expand the message at $0110 into $0160, inlining the strings of
 * [21 ptr] commands (names; one level of [21]/[04] redirection, the rest
 * of the outer string follows only for the first) and the digits of
 * [23 ptr size width] numbers. */
static void rt_expand(void) {
    uint8_t x = 0, y = 0;
    for (;;) {
        const uint8_t a = TB(x);
        if (a == 0x21) {
            rt_text_ptr(&x);
            g_ram[0x10e] = x;
            g_ram[0x10f] = y;
            const uint16_t p = rt_zp16(0xfa);
            const uint8_t first = cpu_read(p);
            if (first == 0x21 || first == 0x04) {
                RT_ZP(0xfa) = cpu_read((uint16_t)(p + 1));
                RT_ZP(0xfb) = cpu_read((uint16_t)(p + 2));
            } else {
                RT_ZP(0x06)++;
            }
            uint8_t d = g_ram[0x10f];
            const uint16_t s = rt_zp16(0xfa);
            for (uint8_t k = 0; cpu_read((uint16_t)(s + k)); k++) WB(d++) = cpu_read((uint16_t)(s + k));
            if (!RT_ZP(0x06)) {
                const uint16_t o = rt_zp16(0x03);
                for (uint8_t k = 3; cpu_read((uint16_t)(o + k)); k++) WB(d++) = cpu_read((uint16_t)(o + k));
            }
            y = d;
            x = g_ram[0x10e];
            continue;
        }
        if (a == 0x23) {
            rt_text_ptr(&x);
            const uint8_t size = TB(x);
            x = (uint8_t)(x + 2);
            g_ram[0x10e] = x;
            g_ram[0x10f] = y;
            const uint16_t p = rt_zp16(0xfa);
            g_ram[0x60] = cpu_read(p);
            g_ram[0x61] = size == 1 ? 0 : cpu_read((uint16_t)(p + 1));
            g_ram[0x62] = 0;
            /* A one-byte 0 falls into the next command in the patch; the
             * port prints it as 0. */
            B31_1161();
            uint8_t d = g_ram[0x10f];
            for (int k = 0; k < 5; k++) {
                const uint8_t c = g_ram[0x6b + k];
                if (c != 0xa0) WB(d++) = c;
            }
            y = d;
            x = g_ram[0x10e];
            continue;
        }
        WB(y) = a;
        if (!a) return;
        x++;
        y++;
    }
}

/* Lines are cut at the last space within 27 characters; $05 keeps where
 * the next line starts in $0160 (0: a new message). */
void rt_battle_wrap(void) {
    if (RT_ZP(0xfb) == 0x93 && RT_ZP(0xfa) >= 0x4c) return; /* left as is */
    uint8_t n = RT_ZP(0x05);
    if (n) {
        RT_ZP(0x05) = 0;
        uint8_t y = 0, a;
        do { a = WB(n); WB(y) = a; n++; y++; } while (a);
    } else {
        rt_expand();
    }
    uint8_t x = 1;
    for (; x < 0x1c; x++) {
        const uint8_t a = WB(x - 1);
        if (!a) break;
        if (a == 1) { RT_ZP(0x05) = x; break; }
        if (a == 0xa0) g_ram[0x10d] = x;
    }
    if (x == 0x1c) {
        x = g_ram[0x10d];
        WB(x - 1) = 1;
        RT_ZP(0x05) = x;
    }
    for (uint8_t i = 0;; i++) {
        const uint8_t a = WB(i);
        TB(i) = a;
        if (!a) break;
    }
    RT_ZP(0x03) = RT_ZP(0x04) = RT_ZP(0x06) = 0;
}
