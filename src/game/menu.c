/* Menu cursor ("choicer") and arithmetic helpers (constant.asm
 * PRINT_CURR_CHOICER .. B31_11a4). A choicer description at UNK_80:
 *   +0 columns, +1 rows, +2/+3 x/y step, +4 input mask, +5 cursor tile,
 *   +6/+7 x/y start, +8 pointer to the choice values (UNK_84). */
#include <stdlib.h>
#include <stdio.h>
#include "game/info_bar.h"
#include "platform/config.h"
#include "game/port.h"
#include "mods/mods.h"
#include "game/field.h"
#include "game/menu.h"
#include "game/text.h"
#include "game/alu.h"
#include "game/sounds.h"
#include "platform/input.h"
#include "gfx/render.h"

#define C80(i) ind_rd(RAM_UNK_80, (i))
#define OAM_(i) g_ram[RAM_shadow_oam + (i)]

/* Mult8x8: returns the low byte, *hi = high byte. */
uint8_t Mult8x8(uint8_t a, uint8_t x, uint8_t *hi) {
    const unsigned p = (unsigned)a * x;
    g_ram[0x60] = (uint8_t)(p << 1);
    g_ram[0x64] = x;
    if (hi) *hi = (uint8_t)(p >> 8);
    return (uint8_t)p;
}

/* Mult16x8: UNK_60 (16-bit) * UNK_64 -> 24-bit in UNK_60..UNK_62. */
void Mult16x8(void) {
    const uint32_t p = (uint32_t)(g_ram[0x60] | (g_ram[0x61] << 8)) * g_ram[0x64];
    g_ram[0x60] = (uint8_t)p;
    g_ram[0x61] = (uint8_t)(p >> 8);
    g_ram[0x62] = (uint8_t)(p >> 16);
}

/* Mult24x8: UNK_60..62 * UNK_64 -> 32-bit in UNK_60..UNK_63. */
void Mult24x8(void) {
    const uint32_t v = (uint32_t)g_ram[0x60] | ((uint32_t)g_ram[0x61] << 8) | ((uint32_t)g_ram[0x62] << 16);
    const uint64_t p = (uint64_t)v * g_ram[0x64];
    g_ram[0x60] = (uint8_t)p;
    g_ram[0x61] = (uint8_t)(p >> 8);
    g_ram[0x62] = (uint8_t)(p >> 16);
    g_ram[0x63] = (uint8_t)(p >> 24);
}

/* B31_113d: UNK_60..62 / UNK_64 (24-bit), quotient in place, remainder
 * in UNK_68. A zero divisor hangs the original; here it returns. */
void B31_113d(void) {
    const uint8_t d = g_ram[0x64];
    if (!d) return;
    const uint32_t v = (uint32_t)g_ram[0x60] | ((uint32_t)g_ram[0x61] << 8) | ((uint32_t)g_ram[0x62] << 16);
    const uint32_t q = v / d;
    g_ram[0x60] = (uint8_t)q;
    g_ram[0x61] = (uint8_t)(q >> 8);
    g_ram[0x62] = (uint8_t)(q >> 16);
    g_ram[0x68] = (uint8_t)(v % d);
}

/* B31_11a4: the digit tiles in UNK_68..UNK_6F to a number in UNK_60..62. */
void B31_11a4(void) {
    uint32_t v = 0;
    for (int y = 0; y < 8; y++) {
        const uint8_t t = g_ram[0x68 + y];
        uint8_t d;
        if (VER_JP) /* jp/fontmap.asm: 0-4 are $5B-$5F, 5-9 $7B-$7F */
            d = (t >= 0x5b && t < 0x60) ? (uint8_t)(t - 0x5b) : (t >= 0x7b && t < 0x80) ? (uint8_t)(t - 0x76) : 0;
        else
            d = (t >= 0xb0 && t < 0xba) ? (uint8_t)(t - 0xb0) : 0;
        v = v * 10 + d;
    }
    g_ram[0x60] = (uint8_t)v;
    g_ram[0x61] = (uint8_t)(v >> 8);
    g_ram[0x62] = (uint8_t)(v >> 16);
}

/* ------------------------------------------------------------------ */

static void B31_0ff5(void) { OAM_(0) = 0xf0; }

/* The cursor loop from B31_0f88 until a button the mask accepts. */
static void B31_0f88(void);

static int cursor_move(void);

void B31_0f7c(void) {
    PpuSync();
    Z1(UNK_64) = 0x18;
    OAM_(2) = 0;
    B31_0f88();
}

/* Column width of the current choicer. MOTHER Restored ($FECE): the
 * second column of the choicer at $xx0E sits 2 tiles in. */
static uint8_t col_width(void) {
    if (RT_ON() && Z(UNK_80) == 0x0e && Z(menu_x_pos) == 1) return 2;
    return C80(2);
}

static void B31_0f88_loop(void);

/* The info bar shows while the cursor waits (game/info_bar.c). */
static void B31_0f88(void) {
    g_menu_waiting = 1;
    B31_0f88_loop();
    g_menu_waiting = 0;
}

static void B31_0f88_loop(void) {
    for (;;) {
        OAM_(1) = C80(5);
        uint8_t a = Mult8x8(col_width(), Z(menu_x_pos), 0);
        OAM_(3) = (uint8_t)((uint8_t)(a + Z(ntbl_x)) << 3);
        a = Mult8x8(C80(3), Z(menu_y_pos), 0);
        OAM_(0) = (uint8_t)(((uint8_t)(a + Z(ntbl_y)) << 3) + (VER_JP ? 8 : 7)); /* VER_JP: a row lower */

        uint8_t y = Z1(UNK_64);
        uint8_t pressed;
        /* Debug: M1_NO_MENU_RNG=1 skips the roll below, so the random
         * number no longer depends on how many frames a menu waited (for
         * emulator comparisons, with the same patch in the emulator). */
        static int no_rng = -1;
        if (no_rng < 0) no_rng = getenv("M1_NO_MENU_RNG") != NULL;
        for (;;) {
            Z(pad1_forced) = 0;
            int got = 0;
            for (;;) {
                if (!no_rng) RNG_BYTE();
                WaitNMI();
                if (Z(pad1_forced)) { pressed = Z(pad1_forced); got = 1; break; }
                if (--y == 0) break;
            }
            if (got) break;
            OAM_(1) ^= C80(5); /* blink */
            if (!Z(pad1_hold)) { y = 0x18; Z1(UNK_64) = y; continue; }
            Z1(UNK_64) = 6;
            pressed = Z(pad1_hold); /* auto-repeat while held */
            break;
        }
        /* @B31_0fe1 */
        Z(pad1_forced) = 0;
        const uint8_t buttons = pressed;
        /* The port's Unequip: Start on the State screen, whose choicer
         * does not take Start (commands.c CommandState). */
        if (g_config.unequip && !VER_JP && (buttons & 0x10) && rd16(RAM_UNK_80) == CPU_State_Choicer) {
            Z1(menucursor_pos) = 0x10;
            B31_0ff5();
            return;
        }
        const uint8_t m = (uint8_t)(buttons & 0xf0 & C80(4));
        if (m) {
            Z1(menucursor_pos) = m;
            g_ram[RAM_soundqueue_pulseg0] = PulseG0_MenuBloop;
            B31_0ff5();
            return;
        }
        /* B31_0ffb: a direction */
        Z1(menucursor_pos) = buttons & 0x0f;
        const uint8_t dir = fixed_rd((uint16_t)(CPU_Cardinal_By_Input + (buttons & 0x0f)));
        if (dir & 0x80) continue;
        Z(UNK_68) = Z(menu_x_pos);
        Z1(UNK_68) = Z(menu_y_pos);
        Z1(UNK_6A) = dir;
        if (cursor_move()) { B31_0ff5(); return; }
    }
}

static uint8_t cxy(uint8_t i) { return fixed_rd((uint16_t)(CPU_Cardinal_XY + i)); }

/* B31_1010 .. B31_10ab. Returns 1 when pushing against the edge exits
 * the menu (the direction is in the input mask). */
static int cursor_move(void) {
    uint8_t x = Z1(UNK_6A);
    for (;;) {
        /* B31_1010 */
        uint8_t a = (uint8_t)(cxy((uint8_t)(x + 1)) + Z1(UNK_68));
        int blocked = a >= C80(1);
        if (!blocked) {
            Z1(UNK_68) = a;
            g_ram[0x60] = a;
            a = (uint8_t)(cxy(x) + Z(UNK_68));
            blocked = a >= C80(0);
            if (!blocked) {
                Z(UNK_68) = a;
                Z(UNK_6A) = a;
                a = Mult8x8(C80(0), g_ram[0x60], 0);
                /* B31_1037 */
                Z(UNK_6A) = (uint8_t)(a + Z(UNK_6A));
                if (ind_rd(RAM_UNK_84, Z(UNK_6A))) {
                    Z(menu_x_pos) = Z(UNK_68);
                    Z(menu_y_pos) = Z1(UNK_68);
                    Z(menucursor_pos) = Z(UNK_6A);
                    g_ram[RAM_soundqueue_pulseg0] = PulseG0_Unk;
                    return 0;
                }
                /* B31_1067: empty slot; slide along the other axis. */
                x = Z1(UNK_6A);
                uint8_t y = 1;
                if (Z(UNK_D6)) { x++; y--; }
                a = cxy(x);
                if (a) {
                    for (;;) {
                        Z(UNK_6A) = a;
                        const uint8_t cur = g_ram[RAM_UNK_68 + y], base = g_ram[RAM_menu_x_pos + y];
                        uint8_t d = (uint8_t)~(uint8_t)(cur - base);
                        int ok;
                        if (!(d & 0x80)) {
                            d = (uint8_t)(d + base + 1);
                            g_ram[RAM_UNK_68 + y] = d;
                            ok = d < C80(y);
                        } else {
                            d = (uint8_t)(d + base);
                            g_ram[RAM_UNK_68 + y] = d;
                            ok = !(d & 0x80);
                        }
                        if (ok) {
                            y ^= 1;
                            g_ram[RAM_UNK_68 + y] = g_ram[RAM_menu_x_pos + y];
                            break;
                        }
                        if (Z(UNK_6A) == 0) { blocked = 1; break; }
                        a = 0;
                    }
                    if (blocked) goto edge;
                }
                x = Z1(UNK_6A);
                continue;
            }
        }
    edge:
        /* B31_1055 */
        a = Z1(menucursor_pos) & C80(4);
        if (!a) return 0;
        Z1(menucursor_pos) = a;
        g_ram[RAM_soundqueue_pulseg0] = PulseG0_Unk;
        return 1;
    }
}

/* B31_0f4b: start position from the first non-empty choice. */
void B31_0f4b(void) {
    Z(menu_x_pos) = C80(0);
    Z(menucursor_pos) = Mult8x8(C80(1), C80(0), 0);
    Z(menu_y_pos) = 0;
    uint8_t y = 0;
    for (;;) {
        if (ind_rd(RAM_UNK_84, y)) break;
        y++;
        if (y >= Z(menucursor_pos)) {
            Z(menucursor_pos) = 0;
            Z1(menucursor_pos) = 0;
            return;
        }
    }
    /* B31_0f6d */
    Z(menucursor_pos) = y;
    uint8_t a = y;
    while (a >= Z(menu_x_pos)) { a = (uint8_t)(a - Z(menu_x_pos)); Z(menu_y_pos)++; }
    Z(menu_x_pos) = a;
    B31_0f7c();
}

void B31_0f3f(void) {
    Z(ntbl_x) = C80(6);
    Z(ntbl_y) = C80(7);
    B31_0f4b();
}

void PRINT_CURR_CHOICER(void) {
    Z(UNK_84) = C80(8);
    Z1(UNK_84) = C80(9);
    B31_0f3f();
}

/* B31_10b0: put tile a at the cursor's cell. */
void B31_10b0(uint8_t a) {
    Z(ntbl_x) = (uint8_t)(Mult8x8(col_width(), Z(menu_x_pos), 0) + Z(ntbl_x));
    Z(ntbl_y) = (uint8_t)(Mult8x8(C80(3), Z(menu_y_pos), 0) + Z(ntbl_y));
    AddTileViaNMI(a);
}

uint8_t WAIT_CLOSE_MENU(void) {
    Z(pad1_forced) = 0;
    while (!Z(pad1_forced)) WaitNMI();
    const uint8_t a = Z(pad1_forced);
    Z(pad1_forced) = 0;
    return a;
}

/* The choicer's grid (B31_0f88): C80(0) columns of C80(2) tiles, C80(1)
 * rows of C80(3), from tile ntbl_x, ntbl_y; the cursor sits a tile left
 * of its choice's text, which is a tile row below the cursor's origin
 * (its sprite is drawn at +7, a line lower). */
static int s_pending, s_pending_x, s_pending_y;
static uint32_t s_pending_at;

void menu_tap_frame(void) {
    if (!s_pending) return;
    const uint32_t t = REAL_FRAMES() - s_pending_at;
    if (t > 45) { s_pending = 0; return; }
    if (t < 4 || !g_menu_waiting || C80(0) * C80(1) <= 1) return;
    s_pending = 0;
    menu_tap(s_pending_x, s_pending_y);
}

int menu_tap(int x, int y) {
    if (!g_menu_waiting) return 0;
    const int cols = C80(0), rows = C80(1), cw = col_width(), rh = C80(3);
    const int tx = x >> 3, ty = y >> 3, bx = Z(ntbl_x), by = Z(ntbl_y) + 1;
    if (getenv("M1_MENUTAP")) fprintf(stderr, "[menutap] %d,%d tile %d,%d grid %dx%d cell %dx%d from %d,%d cursor %d\n", x, y, tx, ty, cols, rows, cw, rh, bx, by, Z(menucursor_pos));
    /* A menu of one: the Goods menu's member tab (OpenOverworldGoods: A
     * the next member, Down into their items). On its row, A; elsewhere in
     * the window Down, and the same tap again on the item list. */
    if (cols * rows <= 1) {
        if (!render_ui_at(x, y)) { input_tap_b(); return 1; }
        if (ty <= by) { input_tap_a(); return 1; }
        input_tap(PAD_DOWN);
        s_pending = 1;
        s_pending_x = x;
        s_pending_y = y;
        s_pending_at = REAL_FRAMES();
        return 1;
    }
    /* (A single column or row may give its size as 0.) */
    if (cols > 0 && rows > 0 && (cw > 0 || cols == 1) && (rh > 0 || (rows == 1 && ty >= by - 1 && ty <= by + 1)) && tx >= bx &&
        ty >= by - rh / 2 - (rh ? 0 : 1)) {
        int c = cw > 0 ? (tx - bx) / cw : 0;
        const int r = rh > 0 ? (ty - by + rh / 2) / rh : 0;
        if (c < cols && r >= 0 && r < rows) {
            int idx = r * cols + c;
            /* An empty cell: a label runs right from its choice (the naming
             * screen's Don't Care over one-tile columns), so the nearest
             * choice to its left on the row, within 10 tiles. */
            for (int k = 1; !ind_rd(RAM_UNK_84, (uint8_t)idx) && k * (cw > 0 ? cw : 1) <= 10 && c - k >= 0; k++)
                if (ind_rd(RAM_UNK_84, (uint8_t)(r * cols + c - k))) { idx = r * cols + c - k; c = c - k; break; }
            if (ind_rd(RAM_UNK_84, (uint8_t)idx)) {
                if (Z(menucursor_pos) != idx) g_ram[RAM_soundqueue_pulseg0] = PulseG0_Unk;
                Z(menu_x_pos) = (uint8_t)c;
                Z(menu_y_pos) = (uint8_t)r;
                Z(menucursor_pos) = (uint8_t)idx;
                input_tap_a();
                return 1;
            }
        }
    }
    /* Outside every window: back. */
    if (!render_ui_at(x, y)) input_tap_b();
    return 1;
}

int menu_rows(int *y0, int *y1) {
    if (!g_menu_waiting) return 0;
    const int rows = C80(1), rh = C80(3) ? C80(3) : 1, by = Z(ntbl_y) + 1;
    *y0 = by - 2;
    *y1 = by + (rows - 1) * rh + 2;
    return 1;
}
