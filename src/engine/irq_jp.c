/* MOTHER (Japan)'s menu IRQs (constant.asm, VER_JP: commands_irq ..
 * longwindow_irq). The Japanese font has kana where the English letters of
 * the menus (PSI, HP, PP, $ ...) would be, so for 9 lines after a window
 * row's IRQ these handlers swap the second quarter of the window graphics
 * (CHR $7D) into $1400-$17FF for part of each line, timed in CPU cycles,
 * and swap the usual bank back.
 *
 * The port renders a picture, not a beam, so each handler records the
 * tile slots fetched while $7D was in. From the handlers' cycle counts
 * (each loop line is 113-114 cycles; a BANKDATA write lands on the 4th
 * cycle of its sta), relative to commands_irq's first write:
 *   commands_irq     on +0, off +17                  -> slots 2-7
 *   cashbox_irq      on +0, off +17, on +50, off +76 -> slots 2-7, 21-29
 *   eightwindow_irq  on +12 (the jmp and its 9-cycle lead), off +76
 *                                                    -> slots 6-29
 *   dialogue_irq     on +23, off +76                 -> slots 11-29
 *   shopitems_irq    on +0, off +49                  -> slots 2-19
 *   longwindow_irq   on +0, off +76                  -> slots 2-29
 * 3 pixels a cycle, the first slot placed where the routines' comments
 * put it ("two out from the left", "extends from 6 to -2", "from 11 to
 * -2", "from tile 2 to -2"); checked against the cynes emulator. */
#include "engine/nmi.h"
#include "engine/hw.h"
#include "game/port.h"

static void span(uint8_t k0, uint8_t k1, uint8_t k2, uint8_t k3) {
    /* PreparePerLineEffect: sta $100 (a stack-page byte), then the loop. */
    g_ram[0x100] = 0x0f;
    g_irq_span.span_bank = 0x7d;
    g_irq_span.span_lines = 9;
    g_irq_span.span_n = k2 ? 2 : 1;
    g_irq_span.span_k0[0] = k0;
    g_irq_span.span_k1[0] = k1;
    g_irq_span.span_k0[1] = k2;
    g_irq_span.span_k1[1] = k3;
}

void commands_irq(void) { span(2, 7, 0, 0); }
void cashbox_irq(void) { span(2, 7, 21, 29); }
void eightwindow_irq(void) { span(6, 29, 0, 0); }
void dialogue_irq(void) { span(11, 29, 0, 0); }
void shopitems_irq(void) { span(2, 19, 0, 0); }
void longwindow_irq(void) { span(2, 29, 0, 0); }
