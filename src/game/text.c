/* Text and windows (constant.asm B30_026c .. AddTo_UNK_74, B31_1161;
 * antipiracy.asm SetMenu_ScreenAttr / HideSpritesForMenu).
 *
 * The original builds PPU write commands in the NMI queue; the ported
 * NMI executes them into the nametables, which the renderer draws over
 * the native field. These routines pass values in registers and branch
 * on the carry flag between each other, so the module keeps A/X/Y/C as
 * explicit variables (rA, rX, rY, rC) to stay exact. */
#include "game/port.h"
#include "rom/rom.h"
#include "mods/mods.h"
#include "game/field.h"
#include "game/text.h"
#include "game/overworld.h"
#include "game/alu.h"
#include "game/sounds.h"
#include "game/menu.h"
#include "audio/apu.h"
#include "platform/config.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define RAM_sram_mode 0x07EFu
#define Q(i) g_ram[RAM_nmi_queue + (uint8_t)(i)]
#define SPACE TILE_SPACE

static uint8_t rA, rX, rY;
static int rC;

/* The interpreter's data stack (the 6502 stack between TiledArea's pha
 * and the pla in TILES_restoreptr). */
static uint8_t s_stack[64];
static int s_sp;
static void push(uint8_t v) { if (s_sp < 64) s_stack[s_sp++] = v; }
static uint8_t pull(void) { return s_sp ? s_stack[--s_sp] : 0; }

static uint8_t tp_rd(uint8_t y) { return ind_rd(RAM_tilepack_ptr, y); }

void AddTo_UNK_74(uint8_t a) {
    ZW_SET(tilepack_ptr, ZW(tilepack_ptr) + a);
}

/* ------------------------------------------------------------------ */
/* Nametable addressing and the row writer                             */

void CalculateNTAddr(void) {
    int c, v;
    uint8_t a;
    c = (Z(ram_PPUCTRL) >> 1) & 1;          /* lsr, lsr: carry = bit 1 */
    a = ror8(Z(scroll_y), &c);
    c = 0;
    a = adc8(a, 8, &c);
    Z(UNK_79) = a;
    a = adc8(Z(ntbl_y), 1, &c);
    a = asl8(a, &c);
    a = asl8(a, &c);
    c = 0;
    a = adc8v(a, Z(UNK_79), &c, &v);
    if (!v) { c = 1; a = sbc8(a, 8, &c); }
    a = asl8(a, &c);
    Z(UNK_79) = a & 0xf8;
    a = rol8(2, &c);
    a = asl8(a, &c);
    Z(UNK_79) = asl8(Z(UNK_79), &c);
    a = rol8(a, &c);
    Z(UNK_79) = asl8(Z(UNK_79), &c);
    a = rol8(a, &c);
    Z(UNK_78) = a;

    c = Z(ram_PPUCTRL) & 1;
    a = ror8(Z(scroll_x), &c);
    a = lsr8(a, &c);
    a = lsr8(a, &c);
    c = 0;
    a = adc8(a, Z(ntbl_x), &c);
    const uint8_t y = a;
    a = (uint8_t)((a & 0x20) >> 3);
    c = 0; /* the last lsr shifts out a zero */
    Z(UNK_78) = adc8(a, Z(UNK_78), &c);
    Z(UNK_79) = adc8(y & 0x1f, Z(UNK_79), &c);
}

static void WriteRowHeader(void) {
    Z(nmi_data_offset) = rX;
    Q(rX) = 5; rX++;
    Q(rX) = 0; rX++;
    Q(rX) = Z(UNK_78); rX++;
    Q(rX) = Z(UNK_79); rX++;
    Z(UNK_7B) = Z(UNK_79) | 0xe0;
}

void AddTile(uint8_t a) {
    /* A battle message on the map (instant win): the battle font's large
     * letters ($40-$5F, MOTHER Restored's YOU WIN!) are in the map's font
     * $80 higher, but for its W and "!". */
    if (g_text_battle && !VER_JP && a >= 0x40 && a < 0x60)
        a = a == 0x5b ? 0xd7 : a == 0x5c ? 0xa1 : (uint8_t)(a | 0x80);
    Q(rX) = a;
    rX++;
    Q(Z(nmi_data_offset) + 1)++;
    Z(char_count)++;
    if (++Z(UNK_7B) == 0) {
        /* B30_0a31: wrap to the other nametable. */
        Z(UNK_79) &= 0xe0;
        Z(UNK_78) ^= 4;
        WriteRowHeader();
    }
}

/* ------------------------------------------------------------------ */
/* Character filters                                                   */

/* B30_0a5c: byte -> tile (carry set) or command index (carry clear). */
static uint8_t B30_0a5c(uint8_t a) {
    rY++;
    Z(UNK_7A) = rY;
    if (a >= 0x40) { rC = 1; return a; }
    a = fixed_rd((uint16_t)(CPU_control_codes + a));
    rY = Z(UNK_7A);
    if (a >= 0x80) { rC = 1; return a; }
    if (a >= 0x20) { rC = 1; return a | 0x80; }
    if (a >= 0x0a) { rC = 1; return a | (VER_JP ? 0xb0 : 0xd0); } /* the window tiles */
    rC = 0;
    return a;
}

/* B30_0a7c: as above for clearing (tiles become spaces). */
static uint8_t B30_0a7c(uint8_t a) {
    rY++;
    Z(UNK_7A) = rY;
    if (a >= 0x40) { rC = 1; return SPACE; }
    a = fixed_rd((uint16_t)(CPU_control_codes + a));
    rY = Z(UNK_7A);
    if (a >= 0x80) { rC = 1; return 0xfe; }
    if (a >= 0x20) { rC = 1; return 0xff; }
    if (a >= 0x0a) { rC = 1; return a | (VER_JP ? 0xb0 : 0xd0); }
    rC = 0;
    return a;
}

/* ------------------------------------------------------------------ */
/* Number formatting                                                   */

/* B31_1161: 24-bit UNK_60..62 to decimal digits right-aligned in
 * UNK_68..UNK_6F; UNK_63 = index of the first digit; leading spaces. */
void B31_1161(void) {
    uint32_t v = (uint32_t)g_ram[0x60] | ((uint32_t)g_ram[0x61] << 8) | ((uint32_t)g_ram[0x62] << 16);
    int y = 8;
    do {
        y--;
        const uint32_t d = v % 10;
        v /= 10;
        g_ram[0x68 + y] = fixed_rd((uint16_t)(CPU_BCD_Digits + d));
    } while (v);
    g_ram[0x60] = g_ram[0x61] = g_ram[0x62] = 0;
    g_ram[0x63] = (uint8_t)y;
    while (--y >= 0) g_ram[0x68 + y] = SPACE;
}

/* ------------------------------------------------------------------ */
/* The tile-pack interpreter (TiledArea / ClearAreaOnScreen and the      */
/* TILES_COMMANDS handlers). Returns A as the original leaves it.        */

static uint8_t interpret(int clear_mode) {
    for (;;) {
        /* @NextByte */
        Z(byte_count)--;
        if (!(Z(byte_count) & 0x80)) { AddTile(SPACE); continue; }
        uint8_t a = tp_rd(rY);
        a = clear_mode ? B30_0a7c(a) : B30_0a5c(a);
        if (rC) { AddTile(a); continue; }
        if (clear_mode) a |= 0x80;

        /* StringCommandHandler */
        Z(UNK_72) = a;
        rC = (a >> 7) & 1;
        switch (a & 0x7f) {
        case 4: { /* TILES_set_pos */
            rY = Z(UNK_7A);
            Z(ntbl_x) = tp_rd(rY); rY++;
            Z(ntbl_y) = tp_rd(rY); rY++;
            Z(UNK_7A) = rY;
            if (rC) Z(ntbl_y)--;
            rY = Z(nmi_data_offset);
            if (!Q(rY + 1)) rX = Z(nmi_data_offset);
            CalculateNTAddr();
            WriteRowHeader();
            rY = Z(UNK_7A);
        } break;
        case 5: /* TILES_print_string */
            rY = Z(UNK_7A);
            push(Z(tilepack_ptr));
            push(Z1(tilepack_ptr));
            push(rY);
            /* fallthrough to B30_08c4 */
        goto_ptr: {
            const uint8_t lo = tp_rd(rY);
            rY++;
            const uint8_t hi = tp_rd(rY);
            Z1(tilepack_ptr) = hi;
            Z(tilepack_ptr) = lo;
            rY = 0;
        } break;
        case 8: /* TILES_goto */
            rY = Z(UNK_7A);
            goto goto_ptr;
        case 6: { /* TILES_repeatTile */
            rY = Z(UNK_7A);
            uint8_t t = tp_rd(rY);
            if (rC) t = SPACE;
            Z(UNK_72) = t;
            rY++;
            uint8_t n = tp_rd(rY);
            rY++;
            Z(UNK_7A) = rY;
            rY = n;
            while (!((--rY) & 0x80)) AddTile(Z(UNK_72));
            rY = Z(UNK_7A);
        } break;
        case 7: { /* TILES_print_number */
            rY = Z(UNK_7A);
            Z(UNK_64) = tp_rd(rY); rY++;
            Z1(UNK_64) = tp_rd(rY); rY++;
            Z(UNK_66) = tp_rd(rY); rY++;
            Z1(UNK_66) = tp_rd(rY); rY++;
            const uint8_t saved_y = rY;
            if (Z(UNK_66)) {
                g_ram[0x60] = g_ram[0x61] = g_ram[0x62] = 0;
                for (int y = Z(UNK_66) - 1; y >= 0; y--)
                    g_ram[0x60 + y] = ind_rd(RAM_UNK_64, (uint8_t)y);
                const uint8_t sx = rX;
                B31_1161();
                rX = sx;
                uint8_t off;
                if (Z1(UNK_66)) {
                    off = (uint8_t)(8 - Z1(UNK_66));
                } else {
                    Z1(UNK_66) = (uint8_t)(8 - g_ram[0x63]);
                    off = g_ram[0x63];
                }
                ZW_SET(UNK_64, 0x68 + off);
            }
            rY = 0;
            for (;;) {
                const uint8_t ch = ind_rd(RAM_UNK_64, rY);
                const uint8_t t = (Z(UNK_72) & 0x80) ? B30_0a7c(ch) : B30_0a5c(ch);
                if (rC) {
                    AddTile(t);
                    if (--Z1(UNK_66) != 0) continue;
                    break;
                }
                /* Pad with spaces up to the field width. */
                while (!((--Z1(UNK_66)) & 0x80)) AddTile(SPACE);
                break;
            }
            rY = saved_y;
        } break;
        case 9: /* TILES_t_nop */
            rY = Z(UNK_7A);
            break;
        default: { /* 0-3: TILES_restoreptr */
            const uint8_t v = pull();
            if (v) {
                rY = (uint8_t)(v + 2);
                Z1(tilepack_ptr) = pull();
                Z(tilepack_ptr) = pull();
                break;
            }
            /* B30_08f1: end of the pack */
            rY = Z(nmi_data_offset);
            if (Q(rY + 1)) rY = rX;
            if (Z(UNK_72) & 0x80) {
                Z(ntbl_y)++;
                rA = Z(UNK_72);
                return rA;
            }
            AddTo_UNK_74(Z(UNK_7A));
            rA = Z(UNK_72);
            return rA;
        }
        }
    }
}

uint8_t TiledArea(void) {
    CalculateNTAddr();
    Z(byte_count) = Z(UNK_71);
    rX = Z(nmi_data_offset);
    rY = 0;
    Z(char_count) = 0;
    s_sp = 0;
    push(0);
    WriteRowHeader();
    return interpret(0);
}

uint8_t ClearAreaOnScreen(void) {
    Z(ntbl_y)--;
    CalculateNTAddr();
    Z(byte_count) = Z(UNK_71);
    rX = Z(nmi_data_offset);
    rY = 0;
    Z(char_count) = 0;
    s_sp = 0;
    push(0);
    WriteRowHeader();
    return interpret(1);
}

void AddSpacesOnScreen(void) {
    int c = 0;
    uint8_t a = sbc8(Z(UNK_70), Z(char_count), &c);
    if (c) {
        rY = a;
        do { AddTile(SPACE); } while (!((--rY) & 0x80));
        rY = Z(nmi_data_offset);
        if (Q(rY + 1)) rY = rX;
    }
    Z(nmi_data_offset) = rY;
}

/* ------------------------------------------------------------------ */
/* Text data                                                           */

/* GetTextData (VER_JP): MOTHER's text is in PRG banks $18-$1B at $8000:
 * text_id bits 6-5 pick the bank, bits 4-0 the page. */
static void GetTextData_jp(void) {
    const uint8_t a = Z(text_id);
    if (a & 0x80) {
        /* A battle message on the field (instant win): it is in bank 0,
         * which the battle keeps at $8000 (BANKSWAP_L00). */
        if (g_text_battle) BANK_SWAP(0x00, BANK_PRG8000);
        Z1(tilepack_ptr) = a;
        return;
    }
    uint8_t x = 0x18;
    if (a & 0x40) x += 2;
    if (a & 0x20) x += 1;
    Z1(tilepack_ptr) = (uint8_t)((a & 0x1f) | 0x80);
    BANK_SWAP(x, BANK_PRG8000);
}

void GetTextData(void) {
    if (VER_JP) { GetTextData_jp(); return; }
    uint8_t a = Z(text_id);
    if (a & 0x80) { Z1(tilepack_ptr) = a; return; }
    if (a < 0x7f) {
        const uint8_t x = a;
        int c = 0;
        const uint8_t lo0 = Z(tilepack_ptr);
        uint8_t t74 = asl8(lo0, &c);
        Z(text_id) = rol8(Z(text_id), &c);
        c = 0;
        uint8_t s = adc8(lo0, t74, &c);
        Z(tilepack_ptr) = s;
        a = adc8(x, Z(text_id), &c);
        a = adc8(a, 0x80, &c);
        Z1(tilepack_ptr) = a;
        Z(text_id) = 0x7f;
        const uint8_t save = g_ram[RAM_current_banks + BANK_PRG8000];
        if (RT_ON()) { RT_ZP(0xfa) = Z(tilepack_ptr); RT_ZP(0xfb) = Z1(tilepack_ptr); } /* $FEC3 */
        BANK_SWAP(BANK_MSG_pointerList, BANK_PRG8000);
        g_ram[0x09] = tp_rd(0);
        g_ram[0x0a] = tp_rd(1);
        g_ram[0x0b] = tp_rd(2);
        BANK_SWAP(save, BANK_PRG8000);
    }
    /* B30_0ae1: queue a 64-byte read of the text from CHR ROM. */
    PpuSync();
    Q(0) = 10; /* PPU_READ_TEXT */
    int c = g_ram[0x0b] & 1;
    a = ror8(g_ram[0x0a], &c);
    c = 1;
    a = ror8(a, &c);
    Q(1) = a;
    Q(2) = (uint8_t)((g_ram[0x0a] & 3) | 8);
    Q(3) = g_ram[0x09];
    Q(4) = 0;
    Z(nmi_data_offset) = 0;
    Z(new_animation_timer) = 0x80;
    ZW_SET(tilepack_ptr, RAM_text_data_buffer);
    PpuSync();
}

/* Whether the message OINST_Dialogue is about to print (text_id and
 * tilepack_ptr, as GetTextData takes them) has a '$' in it: a price, an
 * amount of money. Its text is read from CHR ROM as B30_0ae1's NMI read
 * finds it (MSG_pointerList: the bank pair and the offset), up to its
 * end ($00). */
int message_has_money(void) {
    if (VER_JP) return 0;
    const uint8_t id = Z(text_id), lo = Z(tilepack_ptr);
    if (id >= 0x7f) return 0;
    const unsigned at = ((unsigned)id << 8 | lo) * 3u;
    /* The entry at $8000 + 3 x id (GetTextData: the list starts the bank). */
    const uint8_t b10 = prg8(BANK_MSG_pointerList, at + 1), b11 = prg8(BANK_MSG_pointerList, at + 2);
    const unsigned bank = 0x80u | (unsigned)(b11 & 1) << 6 | (unsigned)(b10 >> 2);
    const unsigned base = (bank << 10) + ((unsigned)(b10 & 3) << 8) + prg8(BANK_MSG_pointerList, at);
    for (unsigned i = 0; i < 0x200; i++) {
        const uint8_t c = g_rom.chr[(base + i) % ROM_CHR_SIZE];
        if (!c) break;
        if (c == 0xa4) return 1; /* '$' */
    }
    return 0;
}

void GetTextRowPtr(void) {
    if (VER_JP) { /* the page in text_id's low bits, the bank kept */
        Z(text_id) = (uint8_t)((Z(text_id) & 0xe0) | (Z1(tilepack_ptr) & 0x1f));
        return;
    }
    if (Z1(tilepack_ptr) & 0x80) { Z(text_id) = Z1(tilepack_ptr); return; }
    int c = 1;
    uint8_t a = sbc8(Z(tilepack_ptr), 0x10, &c);
    c = 0;
    g_ram[0x09] = adc8(a, g_ram[0x09], &c);
    g_ram[0x0a] = adc8(0, g_ram[0x0a], &c);
    g_ram[0x0b] = adc8(0, g_ram[0x0b], &c);
}

/* ------------------------------------------------------------------ */
/* Drawing tile packs                                                  */

static uint8_t TilesTilNMI(void) {
    TiledArea();
    AddSpacesOnScreen();
    Q(rY) = 0;
    Z(nmi_data_offset) = 0;
    Z(new_animation_timer) = 0x80;
    /* TilesTilNMI_CheckLastRow */
    GetTextRowPtr();
    if (Z(UNK_72) == 1) Z(ntbl_y) += 2;
    return Z(UNK_72);
}

uint8_t DrawTilepack(void) {
    PpuSync();
    rX = 0;
    Z(nmi_data_offset) = 0;
    return TilesTilNMI();
}

uint8_t DrawTilepackClear(void) {
    PpuSync();
    rX = 0;
    Z(nmi_data_offset) = 0;
    ClearAreaOnScreen();
    AddSpacesOnScreen();
    rX = Z(nmi_data_offset);
    return TilesTilNMI();
}

void WriteTilesIn74(void) {
    uint8_t a = DrawTilepack();
    while (a) a = DrawTilepackClear();
    Z(ntbl_y)++;
    DrawTilepack();
}

void AddTileViaNMI(uint8_t a) {
    PpuSync();
    CalculateNTAddr();
    Q(0) = 5;
    Q(1) = 1;
    Q(2) = Z(UNK_78);
    Q(3) = Z(UNK_79);
    Q(4) = a;
    Q(5) = 0;
    Z(nmi_data_offset) = 0;
    Z(new_animation_timer) = 0x80;
}

/* Message speed (the Setup row the original calls fight message speed,
 * 1-5, saved with the game): beyond the battle wait it sets the pace of
 * all text. 3, the new game's default, is the original one letter a
 * frame; 1-2 add frames after each letter, 4-5 write 2 or 4 letters a
 * frame. Kept original where the speed is unset (title, no save). */
static void text_pace(int *letters, int *extra) {
    static const uint8_t k_letters[5] = { 1, 1, 1, 2, 4 }, k_extra[5] = { 2, 1, 0, 0, 0 };
    const int s = (g_ram[RAM_sram_mode] & 0x40) ? -1 : setup_choice_get(3);
    *letters = s >= 0 && s < 5 ? k_letters[s] : 1;
    *extra = s >= 0 && s < 5 ? k_extra[s] : 0;
}

/* PRINT_STRING (VER_JP): MOTHER's text is two rows, the dakuten and
 * handakuten marks above the kana (ClearAreaOnScreen's filter gives the
 * upper row, TiledArea the lower). Both are revealed a letter at a time,
 * one tile of each per frame. */
static void PRINT_STRING_jp(void) {
    PpuSync();
    Z(nmi_data_offset) = 0x28;
    ClearAreaOnScreen();
    AddSpacesOnScreen();
    const uint8_t second = rY;
    TiledArea();
    AddSpacesOnScreen();
    Q(rY) = 0;
    rY = second;
    rX = 0x28;
    Q(0) = 5;
    Q(5) = 5;
    Q(1) = 1;
    Q(6) = 1;
    for (;;) {
        /* B30_0723 */
        if (!Q(rY)) {
            /* TilesTilNMI_CheckLastRow */
            GetTextRowPtr();
            if (Z(UNK_72) == 1) Z(ntbl_y) += 2;
            return;
        }
        Z(char_count) = Q(rY + 1);
        Q(2) = Q(rX + 2);
        Q(3) = Q(rX + 3);
        Q(7) = Q(rY + 2);
        Q(8) = Q(rY + 3);
        rX = (uint8_t)(rX + 4);
        rY = (uint8_t)(rY + 4);
        do {
            /* NextChar */
            Q(4) = Q(rX);
            Q(9) = Q(rY);
            if (Q(9) != 0xc0 && !(g_ram[RAM_sram_mode] & 0x80)) {
                g_ram[RAM_sram_mode] ^= 1;
                if (g_ram[RAM_sram_mode] & 1) g_ram[RAM_soundqueue_pulseg0] = PulseG0_LowMenuBloop;
            }
            Q(10) = 0;
            Z(nmi_data_offset) = 0;
            Z(new_animation_timer) = 0x80;
            PpuSync();
            if (g_ram[RAM_sram_mode] & 0x40) {
                const uint8_t sx = rX, sy = rY;
                WaitXFrames_Min1(Q(9) == 0xff ? 0x1e : 0x05);
                rX = sx;
                rY = sy;
            }
            Q(3)++;
            Q(8)++;
            rX++;
            rY++;
        } while (--Z(char_count));
    }
}

/* A battle message on the map (instant win, g_text_battle) has lines as
 * wide as the battle's log, wider than the map's dialogue: a line longer
 * than the dialogue's width is broken after its last word that fits, the
 * rest on the rows below (under the bullet), each printed as a line of
 * its own (its slot of the dialogue's rows, scrolled as they are). */
enum { WRAP_MAX = 6 };
static uint8_t s_wrap_buf[96];
static int s_wrap_start[WRAP_MAX], s_wrap_end[WRAP_MAX];

/* The rows of the line laid out at q0 (TiledArea's segments): their
 * number, 1 when it fits. */
static int battle_line_rows(uint8_t q0, int w) {
    int n = 0;
    for (uint8_t q = q0; Q(q) == 5 && n < 96;) {
        const uint8_t len = Q(q + 1);
        for (int i = 0; i < len && n < 96; i++) s_wrap_buf[n++] = Q(q + 4 + i);
        q = (uint8_t)(q + 4 + len);
    }
    int len = n;
    while (len > 0 && s_wrap_buf[len - 1] == SPACE) len--;
    if (len <= w) return 1;
    int k = 0;
    for (int at = 0; at < len && k < WRAP_MAX; k++) {
        const int room = k ? w - 1 : w;
        int cut = at + room;
        if (cut >= len) cut = len;
        else {
            while (cut > at && s_wrap_buf[cut] != SPACE) cut--;
            if (cut == at) cut = at + room;
        }
        s_wrap_start[k] = at;
        s_wrap_end[k] = cut;
        at = cut;
        while (at < len && s_wrap_buf[at] == SPACE) at++;
    }
    return k;
}

/* Row r of it into the slot at q0 (padded to w on the original's rows,
 * on into the other nametable as AddTile goes); returns the end. */
static uint8_t battle_line_row(uint8_t q0, int r, int w) {
    CalculateNTAddr();
    rX = q0;
    WriteRowHeader();
    Z(char_count) = 0;
    int c = 0;
    if (r) { AddTile(SPACE); c++; } /* under the first row's bullet */
    for (int i = s_wrap_start[r]; i < s_wrap_end[r]; i++, c++) AddTile(s_wrap_buf[i]);
    if (!RT_ON())
        for (; c < w; c++) AddTile(SPACE);
    return rX;
}

static void reveal_row(uint8_t start);

/* Debug: M1_TEXTCHECK=1 logs a dialogue row whose letters go past the
 * box (its frame is in column 30, the original's and MOTHER Restored's
 * large box alike), with the message being printed (g_text_msg). */
int g_text_check = -1;
unsigned g_text_msg;
static void text_check_row(uint8_t q0, int rows) {
    if (g_text_check < 0) g_text_check = getenv("M1_TEXTCHECK") != NULL;
    if (!g_text_check) return;
    char line[64];
    int n = 0, col = Z(ntbl_x), last = -1, segs = 0; /* the screen's column (the nametable's moves with the map) */
    for (uint8_t q = q0; Q(q) == 5 && n < 60; segs++) {
        const uint8_t len = Q(q + 1);
        for (int i = 0; i < len && n < 60; i++) {
            const uint8_t t = Q(q + 4 + i);
            line[n] = t >= 0xc1 && t <= 0xda ? (char)('A' + t - 0xc1) : t >= 0xe1 && t <= 0xfa ? (char)('a' + t - 0xe1)
                    : t >= 0xb0 && t <= 0xb9 ? (char)('0' + t - 0xb0) : t == SPACE ? ' ' : '.';
            if (t > SPACE && t < 0xfb) last = n; /* a letter, digit or mark; the rest show nothing */
            n++;
        }
        q = (uint8_t)(q + 4 + len);
    }
    line[n] = 0;
    if (last >= 0 && col + last > 29 && rows == 1)
        fprintf(stderr, "[textcheck] msg %04X%s col %d to %d: \"%s\"\n", g_text_msg, g_text_battle ? " (battle)" : "", col, col + last, line);
}

/* PRINT_STRING: lay out a row, then reveal it a character at a time
 * with the text blip and the per-character delay (a few characters at a
 * time at a fast Message speed: one PPU write of that many bytes). */
void PRINT_STRING(void) {
    if (VER_JP) { PRINT_STRING_jp(); return; }
    PpuSync();
    /* MOTHER Restored: rows start at $15 and are padded only when a
     * prompt asked for it ($FF19: width in $04). */
    const uint8_t start = RT_ON() ? 0x15 : 0x33;
    Z(nmi_data_offset) = start;
    TiledArea();
    if (!RT_ON()) {
        AddSpacesOnScreen();
    } else if (RT_ZP(0x04)) {
        Z(UNK_70) = RT_ZP(0x04);
        AddSpacesOnScreen();
        RT_ZP(0x04) = 0;
    }
    /* The width: the dialogue's (MOTHER Restored's boxes: to their frame
     * in screen column 30). */
    const int w = RT_ON() ? 30 - Z(ntbl_x) : Z(UNK_70);
    const int rows = g_text_battle ? battle_line_rows(start, w) : 1;
    if (g_text_check) text_check_row(start, rows);
    for (int r = 0; r < rows; r++) {
        if (r) { Z(ntbl_y) += 2; PpuSync(); Z(nmi_data_offset) = start; }
        if (rows > 1) {
            rY = battle_line_row(start, r, w);
            if (g_text_check) text_check_row(start, 1);
        }
        reveal_row(start);
    }
    GetTextRowPtr();
    if (Z(UNK_72) == 1) Z(ntbl_y) += 2;
}

/* The rows a battle message's line will take on the map (text_loop
 * scrolls the dialogue for them first): laid out and put back. */
int text_battle_rows(void) {
    if (VER_JP || !g_text_battle) return 1;
    static uint8_t queue[256];
    for (int i = 0; i < 256; i++) queue[i] = Q(i);
    const uint8_t zp[] = { Z(tilepack_ptr), Z1(tilepack_ptr), Z(text_id), Z(UNK_72), Z(UNK_7A), Z(UNK_7B), Z(UNK_78),
                           Z(UNK_79), Z(char_count), Z(nmi_data_offset), Z(byte_count), Z(ntbl_x), Z(ntbl_y) };
    const uint8_t sx = rX, sy = rY;
    uint8_t zp40[0x40], stack[64];
    memcpy(zp40, &g_ram[0x40], sizeof(zp40)); /* the numbers it prints and their scratch */
    memcpy(stack, s_stack, sizeof(stack));
    const int sp = s_sp;
    const uint8_t start = RT_ON() ? 0x15 : 0x33;
    Z(nmi_data_offset) = start;
    TiledArea();
    const int w = RT_ON() ? 30 - Z(ntbl_x) : Z(UNK_70);
    const int rows = battle_line_rows(start, w);
    Z(tilepack_ptr) = zp[0]; Z1(tilepack_ptr) = zp[1]; Z(text_id) = zp[2]; Z(UNK_72) = zp[3]; Z(UNK_7A) = zp[4];
    Z(UNK_7B) = zp[5]; Z(UNK_78) = zp[6]; Z(UNK_79) = zp[7]; Z(char_count) = zp[8]; Z(nmi_data_offset) = zp[9];
    Z(byte_count) = zp[10]; Z(ntbl_x) = zp[11]; Z(ntbl_y) = zp[12];
    memcpy(&g_ram[0x40], zp40, sizeof(zp40));
    memcpy(s_stack, stack, sizeof(stack));
    s_sp = sp;
    rX = sx; rY = sy;
    for (int i = 0; i < 256; i++) Q(i) = queue[i];
    return rows;
}

/* B30_0723 on: the row laid out at start (to rY) shown a few letters at
 * a time. */
static void reveal_row(uint8_t start) {
    Z(UNK_7B) = rY;
    rX = start;
    Q(0) = 5;
    Q(1) = 1;
    for (;;) {
        /* B30_0723 */
        Q(rY) = 0;
        if (rX >= Z(UNK_7B)) return;
        Q(rY) = 8;
        Z(char_count) = Q(rX + 1);
        Q(rY + 1) = Z(char_count);
        Q(rY + 4) = SPACE;
        int c = 0;
        Q(3) = Q(rX + 3);
        Q(rY + 3) = adc8(Q(rX + 3), 0x20, &c);
        Q(2) = Q(rX + 2);
        Q(rY + 2) = adc8(Q(rX + 2), 0, &c);
        rX = (uint8_t)(rX + 4);
        rY = (uint8_t)(rY + 5);
        int letters, extra;
        text_pace(&letters, &extra);
        uint8_t n;
        do {
            /* NextChar */
            n = 0;
            do {
                const uint8_t ch = Q(rX);
                Q(4 + n) = ch;
                if (ch != SPACE && !(g_ram[RAM_sram_mode] & 0x80)) {
                    g_ram[RAM_sram_mode] ^= 1;
                    if (g_ram[RAM_sram_mode] & 1)
                        g_ram[RAM_soundqueue_pulseg0] = PulseG0_LowMenuBloop;
                }
                rX++;
                n++;
            } while (n < letters && --Z(char_count));
            Q(1) = n;
            Q(4 + n) = 0;
            Z(nmi_data_offset) = 0;
            Z(new_animation_timer) = 0x80;
            PpuSync();
            if (g_ram[RAM_sram_mode] & 0x40) {
                const uint8_t sx = rX;
                const uint8_t t = Q(4);
                WaitXFrames_Min1((t == 0xae || t == 0xac) ? 0x28 : 0x03);
                rX = sx;
            }
            if (extra) {
                const uint8_t sx = rX;
                WaitXFrames((uint8_t)extra);
                rX = sx;
            }
            Q(3) = (uint8_t)(Q(3) + n);
        } while (n < letters ? 0 : --Z(char_count));
    }
}

/* ------------------------------------------------------------------ */
/* Windows                                                             */

static void BankswitchLower_Bank00(void) { BANK_SWAP(0, BANK_PRG8000); }

/* B30_046e: palette 3 for the window's attribute cells, queued. */
static void B30_046e(void) {
    int c;
    uint8_t a = Z(char_count);
    c = a & 1; a >>= 1;
    a = adc8(a, 0, &c);
    uint8_t x = a;
    Z(UNK_7A) = (uint8_t)((Z(ntbl_y) & 0x1e) << 3);
    c = 0; /* the asl chain leaves carry clear */
    a = adc8(Z(ntbl_x), 1, &c);
    a >>= 1;
    Z(UNK_7A) |= a;
    uint8_t y = Z(UNK_7A);
    do { g_wram[RAM_OVERWORLD_attrbuffer - 0x6000 + y] = 0xff; y++; } while (--x);

    const uint8_t qx = Q(2), qy = Q(3);
    c = 0;
    a = adc8(qy & 3, 3, &c);
    a = adc8(a, Z(char_count), &c);
    Z(UNK_7C) = (uint8_t)(a >> 2);
    Z(UNK_79) = qy & 0x80;
    c = qx & 1; a = (uint8_t)(qx >> 1);
    Z(UNK_79) = ror8(Z(UNK_79), &c);
    c = a & 1; a >>= 1;
    Z(UNK_79) = ror8(Z(UNK_79), &c);
    a = (uint8_t)((qy & 0x1c) | Z(UNK_79));
    a = (uint8_t)((a >> 2) | 0xc0);
    Z(UNK_79) = a;
    Z(UNK_7B) = a | 0xf8;
    Z(UNK_78) = qx | 3;
    a = qy & 0x42;
    c = (a >> 1) & 1; a >>= 1;
    c = a & 1; a >>= 1;
    a = adc8(a, 0, &c);
    a ^= 0xff;
    a = adc8(a, 1, &c);
    c = 0;
    a = adc8(a, Z(UNK_7A), &c);
    y = a;
    x = Z(nmi_data_offset);
    Q(x) = 7; x++;
    Q(x) = Z(UNK_7C); x++;
    for (;;) {
        Q(x) = Z(UNK_78); x++;
        Q(x) = Z(UNK_79); x++;
        const uint8_t *ab = &g_wram[RAM_OVERWORLD_attrbuffer - 0x6000];
        uint8_t v = ab[y] & 0x03;
        y++;
        v |= ab[y] & 0x0c;
        y = (uint8_t)(y + 0x0f);
        v |= ab[y] & 0x30;
        y++;
        v |= ab[y] & 0xc0;
        Q(x) = v; x++;
        y = (uint8_t)(y - 0x0f);
        if (--Z(UNK_7C) == 0) { Z(nmi_data_offset) = x; rX = x; return; }
        if (++Z(UNK_7B) != 0) {
            Z(UNK_79)++;
        } else {
            Z(UNK_78) ^= 4;
            Z(UNK_7B) = 0xf8;
            Z(UNK_79) &= 0xf8;
        }
    }
}

/* SetMenu_ScreenAttr (US, bank $19): copy the ring palettes around the
 * player into OVERWORLD_attrbuffer. */
static void SetMenu_ScreenAttr(void) {
    int c = 0;
    Z(UNK_AA) = adc8(Z(player_x), 0x40, &c) & 0x80;
    Z1(UNK_AA) = adc8(Z1(player_x), 0, &c);
    Z(UNK_AC) = Z(player_y);
    Z1(UNK_AC) = Z1(player_y);
    B30_155d();
    c = 0;
    uint8_t a = asl8(Z(player_x), &c);
    a = asl8(a, &c);
    a = rol8(a, &c);
    uint8_t x = a & 1;
    uint8_t y = Z(UNK_A1);
    Z(UNK_7A) = 0x10;
    uint8_t *ab = &g_wram[RAM_OVERWORLD_attrbuffer - 0x6000];
    do {
        Z(UNK_7B) = y | 0xf0;
        do { ab[x] = ind_rd(RAM_UNK_A4, y); y++; x++; } while (++Z(UNK_7B));
        y = (uint8_t)(y - 0x10);
        Z(UNK_A5) ^= 1;
        const uint8_t n = Z(UNK_A1) & 0x0f;
        if (n) {
            Z(UNK_7B) = n;
            do { ab[x] = ind_rd(RAM_UNK_A4, y); y++; x++; } while (--Z(UNK_7B));
        }
        y = (uint8_t)(y + 0x10);
        Z(UNK_A5) ^= 1;
    } while (--Z(UNK_7A));
}

/* HideSpritesForMenu (US, bank $19): move sprites under the window off. */
static void HideSpritesForMenu(void) {
    if (g_hw.divert) return; /* the window is on the second screen */
    Z(oam_and_300_clear_flag) = (uint8_t)((Z(oam_and_300_clear_flag) >> 1) | 0x80);
    Z(UNK_78) = (uint8_t)(Z(ntbl_x) << 3);
    Z(UNK_79) = (uint8_t)(((uint8_t)(Z(ntbl_x) + Z(char_count)) << 3) - 4);
    Z(UNK_7C) = (uint8_t)((Z(ntbl_y) & 0x1e) << 3);
    Z(UNK_7D) = (uint8_t)(Z(UNK_7C) + 12);
    uint8_t x = 0;
    do {
        const uint8_t sy = g_ram[RAM_shadow_oam + x];
        if (sy < Z(UNK_7D) && (uint8_t)(sy + 4) >= Z(UNK_7C)) {
            const uint8_t sx = g_ram[RAM_shadow_oam + x + 3];
            if (sx < Z(UNK_79) && (uint8_t)(sx + 4) >= Z(UNK_78))
                g_ram[RAM_shadow_oam + x] = 0xf0;
        }
        x = (uint8_t)(x + 4);
    } while (x);
    Z(oam_and_300_clear_flag) = (uint8_t)(Z(oam_and_300_clear_flag) << 1);
}

static void B30_0306(void) {
    Z(nmi_data_offset) = rY;
    B30_046e();
    Q(rX) = 0;
    Z(nmi_data_offset) = 0;
    Z(new_animation_timer) = 0x80;
    HideSpritesForMenu();
    /* SUPRESS_INPUT; MOTHER Restored waits for the NMI queue instead. */
    while (g_ram[RT_ON() ? RAM_new_animation_timer : RAM_irq_latch]) sched_wait_frame();
}

/* B30_02b3: draw the window rows of the pack at tilepack_ptr. Each row
 * is followed by a raster-split word (irq value, index) the JP version
 * uses; the US build stores it but its handlers do nothing. */
void B30_02b3(void) {
    for (;;) {
        BankswitchLower_Bank00();
        for (;;) {
            PpuSync();
            rX = 0;
            Z(nmi_data_offset) = 0;
            TiledArea();
            Z(nmi_data_offset) = rY;
            Z(ntbl_y)++;
            const uint8_t v0 = tp_rd(0), v1 = tp_rd(1);
            AddTo_UNK_74(2);
            if (Z(UNK_72) != 0) {
                /* B30_02f0 */
                Z(ntbl_y)++;
                ClearAreaOnScreen();
                B30_0306();
                if (v0 >= g_ram[RAM_irq_pointers + v1]) g_ram[RAM_irq_pointers + v1] = v0;
                break; /* back to B30_02b3 */
            }
            TiledArea();
            B30_0306();
            if (v0 >= g_ram[RAM_irq_pointers + v1]) g_ram[RAM_irq_pointers + v1] = v0;
            if (Z(UNK_72) == 0) return;
        }
    }
}

void B30_0274(void) {
    SetupPartyUi();
    PpuSync();
    SetMenu_ScreenAttr();
    Z(irq_count) = 0;
    g_ram[RAM_disable_dmc] = 0xff;
    if (VER_JP) apu_write(0x4015, 0x0f); /* SND_CHN: the DMC stops */
    WaitNMI();
    uint8_t x = 0;
    while (x != 26) {
        g_ram[RAM_irq_pointers + x] = (uint8_t)(CPU_Waste12Cycles - 1); x++;
        g_ram[RAM_irq_pointers + x] = (uint8_t)((CPU_Waste12Cycles - 1) >> 8); x++;
    }
    g_ram[RAM_irq_pointers + x] = 0; x++;
    g_ram[RAM_irq_pointers + x] = 0;
    Z(irq_count) = 0x0f;
    B30_02b3();
}

void B30_026c(void) {
    ZW_SET(tilepack_ptr, CPU_command_box_top);
    B30_0274();
}

/* DRAW_WINDOW_8ENTRY .. B30_03df (VER_JP: L3C4BB): MOTHER draws these
 * windows' rows straight away (B30_02b3), the US through DrawCurrentWindow
 * (which first sets up the raster splits when none are running). */
void DrawWindowJpDirect(uint16_t pack) {
    if (!VER_JP) { DrawCurrentWindow(pack); return; }
    ZW_SET(tilepack_ptr, pack);
    B30_02b3();
}

void DrawCurrentWindow(uint16_t pack) {
    if (RT_ON()) pack = rt_window(pack);
    ZW_SET(tilepack_ptr, pack);
    if (Z(irq_count)) B30_02b3();
    else B30_0274();
}

void CLEAR_TEXTBOXES_ROUTINE(void) {
    STORE_COORDINATES();
    Refresh_SpriteObjects();
    Z(new_animation_timer) = 1;
    g_ram[RAM_disable_dmc] = 0;
}

/* ------------------------------------------------------------------ */
/* The party HUD (SetupPartyUi)                                        */

/* Carry set if party slot y is empty or EVE/Flying Man. */
static int GetYthCharacter(uint8_t y, uint8_t *id) {
    const uint8_t a = g_wram[CPU_party_members - 0x6000 + y];
    *id = a;
    return !(a && a < 6);
}

void GetPartyMemberPtr(uint8_t a) {
    ZW_SET(UNK_60, (uint16_t)(CPU_party_data - 0x40 + a * 0x40));
}

#define TEST_anchor_offset 0x10
#define ANCHOR(i) g_wram[RAM_TEST_anchor - 0x6000 + (uint8_t)(i)]

static void Replaceparty_menu_entry(uint8_t *x, uint8_t *y) {
    for (int i = 0; i < 3; i++) {
        ANCHOR(*x) = fixed_rd((uint16_t)(CPU_party_menu_entry + *y));
        (*x)++; (*y)++;
    }
    int c = 0;
    for (int i = 0; i < 2; i++) {
        ANCHOR(*x) = adc8(fixed_rd((uint16_t)(CPU_party_menu_entry + *y)), g_ram[0x60 + i], &c);
        (*x)++; (*y)++;
    }
}

void SetupPartyUi(void) {
    uint8_t x = TEST_anchor_offset, y = 0, id;
    g_wram[RAM_pc_count - 0x6000] = 0;
    for (;;) {
        if (!GetYthCharacter(y, &id)) {
            g_wram[RAM_pc_count - 0x6000]++;
            GetPartyMemberPtr(id);
            const uint8_t party_index = y;
            uint8_t ey = 0;
            do { Replaceparty_menu_entry(&x, &ey); } while (ey != 0x14);
            const uint8_t saved_ey = ey;
            uint8_t st = ind_rd(RAM_UNK_60, PI_STATUS);
            int done_status = 0;
            for (int sy = 14; sy >= 0; sy -= 2) {
                const int c = (st >> 7) & 1;
                st = (uint8_t)(st << 1);
                if (!c) continue;
                for (int i = 0; i < 5; i++) { ANCHOR(x) = fixed_rd((uint16_t)(CPU_B30_0398 + i)); x++; }
                ANCHOR(x) = fixed_rd((uint16_t)(CPU_battle_status_string_lut + sy)); x++;
                ANCHOR(x) = fixed_rd((uint16_t)(CPU_battle_status_string_lut + sy + 1)); x++;
                ey = 0x1b;
                done_status = 1;
                break;
            }
            if (!done_status) {
                ey = saved_ey;
                Replaceparty_menu_entry(&x, &ey);
            }
            while (ey != 0x1e) { ANCHOR(x) = fixed_rd((uint16_t)(CPU_party_menu_entry + ey)); x++; ey++; }
            y = party_index;
            if (g_wram[RAM_pc_count - 0x6000] >= 3) break;
        }
        y++;
        if (y >= 4) break;
    }

    for (int i = 0; i < 3; i++) g_wram[RAM_party_choice_is - 0x6000 + i] = 0;
    x = (uint8_t)(3 - g_wram[RAM_pc_count - 0x6000]);
    for (y = 0; y < 4; y++) {
        if (GetYthCharacter(y, &id)) continue;
        g_wram[RAM_party_choice_is - 0x6000 + x] = id;
        x++;
        if (x >= 3) break;
    }
    x = (uint8_t)(g_wram[RAM_pc_count - 0x6000] << 1);
    g_wram[RAM_party_menu_buffer_goto_1 - 0x6000] = 4;
    g_wram[RAM_party_member1_goto_name - 0x6000] = 4;
    g_wram[RAM_pmb_goto_exclamation_mark - 0x6000] = x >= 4 ? 4 : 0;
    g_wram[RAM_party_menu_buffer_goto_1 - 0x6000 + 1] = fixed_rd((uint16_t)(CPU_party_menu_layouts + x));
    g_wram[RAM_party_menu_buffer_goto_1 - 0x6000 + 2] = fixed_rd((uint16_t)(CPU_party_menu_layouts + x + 1));
    g_wram[RAM_party_member1_goto_name - 0x6000 + 1] = ANCHOR(TEST_anchor_offset + 3);
    g_wram[RAM_party_member1_goto_name - 0x6000 + 2] = ANCHOR(TEST_anchor_offset + 4);
    /* MOTHER Restored: the "'s party" string at $FF2C. */
    const uint16_t excl = RT_ON() ? 0xff2c : CPU_B30_039d;
    g_wram[RAM_pmb_goto_exclamation_mark - 0x6000 + 1] = (uint8_t)excl;
    g_wram[RAM_pmb_goto_exclamation_mark - 0x6000 + 2] = (uint8_t)(excl >> 8);
}

/* ------------------------------------------------------------------ */
/* Dialogue scrolling (US)                                              */

/* B30_07af: when a row ended on a newline, keep a copy of the laid-out
 * rows for the scroll. */
uint8_t B30_07af(uint8_t a) {
    if (a != 1) return a;
    if (VER_JP) { for (uint8_t x = 0xa2; x; x--) Q(0x5d + x) = Q(0x27 + x); return a; }
    if (RT_ON()) for (uint8_t x = 0xbc; x; x--) Q(0x43 + x) = Q(0x14 + x); /* 47-byte rows */
    else for (uint8_t x = 0xa4; x; x--) Q(0x5b + x) = Q(0x32 + x);
    return a;
}

/* B30_080e: move one queued nametable write up a row. */
static void B30_080e(uint8_t x) {
    int c = 1;
    Q(x + 3) = sbc8(Q(x + 3), 0x20, &c);
    const uint8_t old = Q(x + 2);
    Z(UNK_7B) = old;
    Q(x + 2) = sbc8(old, 0, &c);
    if ((Q(x + 2) ^ Z(UNK_7B)) & 4) {
        c = 1;
        Q(x + 3) = sbc8(Q(x + 3), 0x40, &c);
        Q(x + 2) = (uint8_t)((sbc8(Q(x + 2), 4, &c) & 0x0f) | 0x20);
    }
}

static uint8_t PrintScroll(uint8_t x) {
    for (;;) {
        PpuSync();
        Z(nmi_data_offset) = x;
        uint8_t a;
        for (;;) {
            a = Q(x);
            if (!a) break;
            a ^= 5;
            int c = 0;
            if (a == 0) {
                a |= Z(byte_count);
                if (!a) B30_080e(x);
                a = adc8(x, 4, &c);
                a = adc8(a, Q(x + 1), &c);
                x = a;
                if (!c) continue;
            }
            B30_080e(x);
            c = 0;
            a = adc8(x, 5, &c);
            x = a;
            if (c) break;
        }
        Z(byte_count) = a;
        x = (uint8_t)(Z(nmi_data_offset) - (RT_ON() ? 0x2f : 0x29));
        Z(new_animation_timer) = 0x80;
        if (x < (RT_ON() ? 0x44 : 0x5c)) return 0x80;
    }
}

void DELAY_PRINT_SCROLL(uint8_t x) {
    uint8_t a = RT_ON() ? 0x15 : 0x33;
    do { a = (uint8_t)(a + (RT_ON() ? 0x2f : 0x29)); } while (--x);
    Z(byte_count) = 0;
    Z(byte_count) = PrintScroll(a);
    PrintScroll(a);
}
