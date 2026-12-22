/* Dialogue and object scripts (overworld.asm O_PrintText .. OINST_Useless,
 * B19_0b0f .. B19_0b53). The interpreter keeps the original's register
 * convention: each instruction gets Y = offset of its opcode in the
 * object's data and returns the next Y. */
#include "game/port.h"
#include "engine/sched.h"
#include "platform/config.h"
#include "platform/input.h"
#include "gfx/options_menu.h"
#include "mods/mods.h"
#include "game/game.h"
#include "game/field.h"
#include "game/text.h"
#include "game/menu.h"
#include "game/overworld.h"
#include "game/alu.h"
#include "game/map.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PS        g_ram[ZP_printing_state]
#define PS2       g_ram[ZP_printing_state + 1]
#define CURR_PLR  g_ram[ZP_curr_player_id]
#define CURR_ITEM g_ram[ZP_curr_item_id]
#define OD RAM_object_data
#define OSO g_ram[RAM_object_script_offset]
#define WRAMB(a) g_wram[(a) - 0x6000]

static uint8_t od(uint8_t y) { return ind_rd(OD, y); }
static uint8_t all_bits(uint8_t x) { return fixed_rd((uint16_t)(CPU_All_Bits + (x & 7))); }

/* ------------------------------------------------------------------ */
/* Dialogue                                                            */

static void ReadOverworldMessageLUT(uint8_t x) {
    Z(tilepack_ptr) = fixed_rd((uint16_t)(CPU_OverworldMessageLUT + x));
    if (RT_ON()) Z(tilepack_ptr) = rt_message_lut(x, Z(tilepack_ptr));
    Z(text_id) = fixed_rd((uint16_t)(CPU_OverworldMessageLUT + x + 1));
}

void B19_0b41(void) {
    SetObjectBank(OBJ_RD(OBJM_AREA));
}

void GetObjectDataAndBank(void) {
    GetObjectData();
    B19_0b41();
}

/* B19_1c0a: open the message window and put the cursor at its top. */
void B19_1c0a(void) {
    const uint8_t lo = Z(tilepack_ptr), hi = Z(text_id);
    /* MOTHER Restored: the normal or the large message window ($BF43). */
    DrawCurrentWindow(RT_ON() ? rt_message_window() : CPU_window_message);
    Z(text_id) = hi;
    Z(tilepack_ptr) = lo;
    PS2 = 0;
    Z(ntbl_x) = RT_ON() ? RT_ZP(0xf9) : VER_JP ? 11 : 8;
    Z(ntbl_y) = 0x13;
    B19_0b41();
}

void B19_1c28(void) {
    const uint8_t x = Z(ntbl_x), y = Z(ntbl_y);
    DrawWindowJpDirect(CPU_cash_box_top_2);
    Z(ntbl_y) = y;
    Z(ntbl_x) = x;
    B19_0b41();
}

static void SetPrintingState2(void) {
    PS2 = (uint8_t)((uint8_t)(Z(ntbl_y) - 0x13) >> 1);
}

#define Q(i) g_ram[RAM_nmi_queue + (uint8_t)(i)]

/* B19_0d98 (VER_JP): the dialogue's three laid-out lines (kept in the NMI
 * queue from $5E by B30_07af) written again a text line (two tile rows)
 * higher, then the new last line blanked (string_yesno_2). */
static void B19_0d98_jp(void) {
    uint8_t y = 0xca;
    do {
        PpuSync();
        Z(nmi_data_offset) = y;
        for (;;) {
            if (!Q(y)) break;
            int c = 1;
            Q(y + 3) = sbc8(Q(y + 3), 0x40, &c);
            const uint8_t old = Q(y + 2);
            Z(UNK_72) = old;
            Q(y + 2) = sbc8(old, 0, &c);
            if ((Q(y + 2) ^ old) & 4) {
                c = 1;
                Q(y + 3) = sbc8(Q(y + 3), 0x40, &c);
                Q(y + 2) = (uint8_t)((sbc8(Q(y + 2), 4, &c) & 0x0f) | 0x20);
            }
            c = 0;
            uint8_t a = adc8(y, 4, &c);
            c = 0;
            a = adc8(a, Q(y + 1), &c);
            y = a;
            if (c) break;
        }
        y = (uint8_t)(Z(nmi_data_offset) - 0x36);
        Z(new_animation_timer) = 0x80;
    } while (y >= 0x5e);
    Z(ntbl_y) -= 2;
    const uint8_t keep_lo = Z(tilepack_ptr), keep_id = Z(text_id);
    Z(UNK_70) = 0x12;
    ZW_SET(tilepack_ptr, CPU_string_yesno_2);
    DrawTilepackClear(); /* O_DrawCurrentTilepack */
    Z(text_id) = keep_id;
    Z(tilepack_ptr) = keep_lo;
}

/* B19_0d98: scroll the dialogue up two rows. */
static void B19_0d98(void) {
    if (VER_JP) { B19_0d98_jp(); return; }
    DELAY_PRINT_SCROLL(4);
    Z(ntbl_y) -= 2;
}

void T_DoBreak(uint16_t choicer) {
    ZW_SET(UNK_80, choicer);
    uint8_t x = ind_rd(RAM_UNK_80, 6);
    if (RT_ON()) { /* $BF94: shifted by the window's start column */
        x = (uint8_t)(x + RT_ZP(0xf9));
        if (x == 0x17) x = 0x13;
    }
    Z(ntbl_x) = x;
    ZW_SET(UNK_84, CPU_EIGHT_OPTIONS_LUT);
    B31_0f4b();
    Z(ntbl_x) = RT_ON() ? RT_ZP(0xf9) : VER_JP ? 11 : 8;
}

/* OINST_MelodyDelayHook's scene: the melody's light (the NMI swaps the
 * background CHR to banks $44-$47 while melody_timer runs) and the
 * palette cycling through melody_colors. */
void MelodyScene(uint8_t a) {
    BackupPalette();
    Z(melody_timer) = a;
    do {
        /* Reduce flashing (port option): a new colour every 32 frames,
         * not 8 (under 3 a second). */
        const uint8_t step = g_config.reduce_flashing ? (uint8_t)((a >> 5) & 7) : (uint8_t)((a >> 3) & 7);
        const uint8_t col = fixed_rd((uint16_t)(CPU_OINST_MelodyDelayHook_melody_colors + step));
        g_ram[RAM_palette_queue + 1] = col;
        g_ram[RAM_palette_queue + 5] = col;
        g_ram[RAM_palette_queue + 9] = col;
        g_ram[RAM_palette_queue + 0x0d] = col;
        UpdatePalette();
        a = Z(melody_timer);
    } while (a);
    BANK_SWAP(Z(map_tileset_1), BANK_CHR1000);
    BANK_SWAP(Z(map_tileset_2), BANK_CHR1400);
    RestoreAndUpdatePalette();
}

/* The dialogue printer: O_TextInterpretString / _Current / _Line. */
static void text_loop(int entry);

/* Port text (ASCII, \n between lines) printed in place of a message's. */
static const char *s_port_text;

static uint8_t port_char(char c) {
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) return (uint8_t)(c | 0x80);
    if (c >= '0' && c <= '9') return (uint8_t)(0xb0 + (c - '0'));
    switch (c) {
    case '\n': return 1; /* newLine */
    case '!': return 0xa1;
    case '?': return 0xa2;
    case '$': return 0xa4;
    case '"': return 0xa6;
    case '\'': return 0xa7;
    case '(': return 0xa8;
    case ')': return 0xa9;
    case ':': return 0xaa;
    case ';': return 0xab;
    case ',': return 0xac;
    case '-': return 0xad;
    case '.': return 0xae;
    case '/': return 0xaf;
    case '*': return 0xc0; /* the dialogue's bullet */
    default: return 0xa0; /* space */
    }
}

/* GetTextData for port text: the rest of it in text_data_buffer. */
static void port_text_data(void) {
    uint8_t i = 0;
    for (; s_port_text[i] && i < 0x3f; i++) g_ram[RAM_text_data_buffer + i] = port_char(s_port_text[i]);
    g_ram[RAM_text_data_buffer + i] = 0; /* stopText */
    ZW_SET(tilepack_ptr, RAM_text_data_buffer);
}

/* O_PrintText (ps 8) or O_TextInterpretString(ps) with port text. */
static void PrintPortText(const char *s, uint8_t ps) {
    s_port_text = s;
    if (ps == 8) O_PrintText();
    else O_TextInterpretString(ps);
    s_port_text = NULL;
}
void port_text_reset(void) { s_port_text = NULL; }
enum { AT_CURRENT, AT_LINE, AT_BREAK8, AT_BREAK };

void O_TextInterpretString(uint8_t a) {
    PS = a;
    text_loop(AT_CURRENT);
}

void O_TextInterpretCurrent(void) { text_loop(AT_CURRENT); }

void O_PrintText(void) {
    if (!PS) B19_1c0a();
    if (PS == 8) { text_loop(AT_BREAK8); return; }
    O_TextInterpretString(8);
}

void (*g_text_after_break)(void);
int g_text_battle;

static void text_loop(int at) {
    for (;;) {
        switch (at) {
        case AT_CURRENT:
            if (Z(ntbl_y) >= 0x1b) {
                B19_0d98();
                PS2--;
                if (PS2 & 0x80) { at = AT_BREAK; continue; }
            }
            if (!PS2 && Z(ntbl_y) >= (RT_ON() ? 0x1b : 0x19)) { at = AT_BREAK; continue; }
            /* fallthrough */
        case AT_LINE: {
            if (s_port_text) port_text_data();
            else GetTextData();
            if (VER_JP) {
                /* 18 wide; UNK_71 1 unless the line starts with $90. */
                Z(UNK_70) = 0x12;
                Z(UNK_71) = ind_rd(RAM_tilepack_ptr, 0) == 0x90 ? 0 : 1;
            } else {
                if (!RT_ON()) Z(UNK_70) = 0x16; /* the translation keeps the width */
                Z(UNK_71) = 0;
            }
            /* A battle message's line that wraps (instant win): the rows
             * it needs made at the bottom first, as below a full box. */
            for (int rows = text_battle_rows(); rows > 1 && Z(ntbl_y) + 2 * (rows - 1) >= 0x1b;) B19_0d98();
            PRINT_STRING();
            if (s_port_text) s_port_text += (uint16_t)(ZW(tilepack_ptr) - RAM_text_data_buffer);
            const uint8_t a = B30_07af(Z(UNK_72));
            if (a) {
                const uint8_t c = ind_rd(RAM_tilepack_ptr, 0);
                /* A battle message (instant win on the field) ends at its
                 * [03][02] (the battle log's wait, then end) or [02]. */
                const int battle_end = g_text_battle && (c == 2 || (c == 3 && ind_rd(RAM_tilepack_ptr, 1) == 2));
                if (c == 3 && !battle_end) {
                    /* OTC_Brk */
                    if (++Z(tilepack_ptr) == 0) Z(text_id)++;
                    at = AT_BREAK8;
                    continue;
                }
                if (c != 0 && !battle_end) { at = AT_CURRENT; continue; }
            }
            /* OTC_End */
            B19_0b41();
            Z(UNK_70) = 0;
            Z(UNK_71) = 0;
            SetPrintingState2();
            return;
        }
        case AT_BREAK8:
            if (Z(ntbl_y) >= 0x1b) B19_0d98();
            /* fallthrough */
        case AT_BREAK:
            SetPrintingState2();
            T_DoBreak(CPU_string_brk_arrow);
            if (g_text_after_break) g_text_after_break();
            at = AT_LINE;
            continue;
        }
    }
}

void DisplayText(uint8_t x) {
    ReadOverworldMessageLUT(x);
    O_PrintText();
}


void DrawYesNoPrompt(void) {
    Z(tilepack_ptr) = (uint8_t)CPU_string_yesno;
    Z(text_id) = (uint8_t)(CPU_string_yesno >> 8);
    O_TextInterpretString(9);
    if (RT_ON()) RT_ZP(0x04) = 0x0c; /* $BFC9: pad the prompt to 12 */
    T_DoBreak(CPU_string_yesnocursor);
}

void B19_0dc1(void) { T_DoBreak(CPU_string_yesnocursor2); }

/* ------------------------------------------------------------------ */
/* Script driver                                                       */

/* OINST_END: returns carry (1 = nothing was printed). */
int OINST_END(void) {
    if (PS) {
        PS = 0;
        WAIT_CLOSE_MENU();
        return 0;
    }
    return 1;
}

void FinishedTextboxRoutine(void) {
    OINST_END();
    CLEAR_TEXTBOXES_ROUTINE();
}

void DisplayTextAndFinishRoutine(uint8_t x) {
    DisplayText(x);
    FinishedTextboxRoutine();
}

void EndText(void) {
    WAIT_CLOSE_MENU();
    SetupPartyUi(); /* B30_03d5 */
    DrawWindowJpDirect(CPU_window_unk);
}

/* Instruction results. */
enum { OP_EXIT_RTS = -1, OP_EXIT_END = -2, OP_EXIT_B23 = -3 };
static int s_exit_carry;

/* Phone storage (port option, like EarthBound's Escargo Express): before
 * a regular call to Dad (PHONE_INTRO with J_NONEWMONEY next; the story
 * calls go on as they were), the phone asks who to call. Minnie runs her
 * own script (OBJ_MYHOME_MINNIE from her greeting: Leave or Take out,
 * item_storage), with the phone pointed at her data and bank meanwhile. */
static int s_phone_done; /* ended the phone's whole script */

static void PhoneCallMinnie(void) {
    const uint8_t keep_ptr0 = OBJ_RD(OBJM_DATA_PTR), keep_ptr1 = OBJ_RD(OBJM_DATA_PTR + 1), keep_area = OBJ_RD(OBJM_AREA);
    const uint8_t keep_od0 = Z(object_data), keep_od1 = Z1(object_data), keep_oso = OSO;
    /* MOTHER Restored: the phone's call is in its large message box,
     * which covers the party window (the Who? choice's names); Minnie
     * speaks in the box she has at home: the call's is let go at once
     * (OINST_END would first wait for a button), and her first message
     * opens hers ($BF43), over the command and party windows as when Talk
     * was chosen (B30_026c draws them again). */
    if (RT_ON()) {
        PS = 0;
        B30_026c();
    }
    const uint8_t bank = (uint8_t)BANK_OBJ_MYHOME_MINNIE;
    /* An area whose object list is in that bank (SetObjectBank). */
    OBJ_WR(OBJM_AREA, bank == 0x12 ? 0x2b : bank == 0x11 ? 0x1a : 0x00);
    OBJ_WR(OBJM_DATA_PTR, (uint8_t)CPU_OBJ_MYHOME_MINNIE);
    OBJ_WR(OBJM_DATA_PTR + 1, (uint8_t)(CPU_OBJ_MYHOME_MINNIE >> 8));
    GetObjectDataAndBank();
    /* Her greeting (two OBJ_DIALOGUE, 3 bytes each), then OBJ_MENU
     * MYHOME_MINNIE_STORAGE: the 5 bytes before @JUMP7. */
    B19_0b19((uint8_t)(CPU_OBJ_MYHOME_MINNIE_JUMP7 - 5 - 6 - CPU_OBJ_MYHOME_MINNIE));
    OBJ_WR(OBJM_DATA_PTR, keep_ptr0);
    OBJ_WR(OBJM_DATA_PTR + 1, keep_ptr1);
    OBJ_WR(OBJM_AREA, keep_area);
    GetObjectDataAndBank();
    Z(object_data) = keep_od0;
    Z1(object_data) = keep_od1;
    OSO = keep_oso;
}

/* One paragraph (up to a '\n' followed by '*', or the end), word-wrapped
 * to the window's 21 letters, printed as a dialogue message of its own:
 * the text engine reads port text 63 letters at a time, so paragraphs go
 * one by one into the same box, as a script's dialogues do. A long one
 * goes in parts, ended where a line does: *part is set when what is left
 * goes on with this one. Returns the rest of the text. */
static const char *script_paragraph(const char *p, int *part) {
    char out[256];
    size_t o = 0;
    int col = 1;
    out[o++] = *part ? ' ' : '*';
    if (!*part && *p == '*') p++;
    *part = 1;
    while (*p && o < sizeof(out) - 4) {
        const int full = o > sizeof(out) - 40; /* no room for another line */
        if (*p == '\n') {
            if (p[1] == '*') { p++; *part = 0; break; } /* the next paragraph */
            if (full) { p++; break; }
            out[o++] = '\n';
            out[o++] = ' ';
            col = 1;
            p++;
            continue;
        }
        if (*p == ' ') { p++; if (col > 1 && col < 21) { out[o++] = ' '; col++; } continue; }
        size_t w = strcspn(p, " \n");
        if (col + (int)w > 21 && col > 1) {
            if (o && out[o - 1] == ' ') o--;
            if (full) break;
            out[o++] = '\n';
            out[o++] = ' ';
            col = 1;
        }
        while (w-- && o < sizeof(out) - 3) { out[o++] = *p++; if (++col > 21) { out[o++] = '\n'; out[o++] = ' '; col = 1; } }
    }
    out[o++] = '\n';
    out[o] = 0;
    PrintPortText(out, 8);
    return p;
}

/* A mod script's message (game.message), and the port's own: a dialogue
 * box with the text (paragraphs start with '*' after a '\n'; other lines
 * may be broken with "\n"), closed by the player. */
void ScriptMessage(const char *text) {
    /* The text engine's choicers (its "more" arrow) are in bank $13, which
     * scripts run with; from elsewhere (the field loop) it is mapped here. */
    const uint8_t keep = g_ram[RAM_current_banks + BANK_PRGA000];
    BANK_SWAP(0x13, BANK_PRGA000);
    PS = 0;
    const char *p = text;
    int part = 0;
    do p = script_paragraph(p, &part); while (*p);
    OINST_END();
    CLEAR_TEXTBOXES_ROUTINE();
    BANK_SWAP(keep, BANK_PRGA000);
}

/* "Who would you like to call?" Dad or Minnie, as OINST_CustomMenu asks
 * (B to hang up). 0 Dad, 1 Minnie, 2 hung up. */
static int PhoneWhoToCall(void) {
    PrintPortText("*Who would you like\n to call?\n", 8);
    /* The names one column right of the cursor's two places: the second
     * choicer's start (T_DoBreak: MOTHER Restored shifts it by the
     * window's column, $F9) and its column step; the text starts at the
     * window's column. Restored's choicer is a column wider than the
     * original's and its box clears less, so its cursors go two columns
     * left (by $F9, meanwhile)
     * for "Minnie" to fit in the box. */
    const uint16_t ch = (uint16_t)CPU_string_yesnocursor2;
    const uint8_t keep_f9 = RT_ON() ? RT_ZP(0xf9) : 0;
    int c0 = cpu_read((uint16_t)(ch + 6));
    if (RT_ON()) {
        c0 += keep_f9 - 2;
        if (c0 == 0x17) c0 = 0x13;
    }
    const int step = cpu_read((uint16_t)(ch + 2)), base = RT_ON() ? keep_f9 : 8;
    char line[40];
    int n = 0;
    for (int col = base; col < c0 + step + 1 + 6 && n < (int)sizeof(line) - 1; col++) {
        const int a = col - (c0 + 1), b = col - (c0 + step + 1);
        line[n++] = a >= 0 && a < 3 ? "Dad"[a] : b >= 0 && b < 6 ? "Minnie"[b] : ' ';
    }
    line[n] = 0;
    PrintPortText(line, 0x37);
    if (RT_ON()) RT_ZP(0xf9) = (uint8_t)(keep_f9 - 2);
    B19_0dc1();
    if (RT_ON()) {
        RT_ZP(0xf9) = keep_f9;
        /* Restored's text goes on below without clearing this row: the
         * names are taken off it. */
        for (int col = base; col < base + n; col++) {
            Z(ntbl_x) = (uint8_t)col;
            AddTileViaNMI(TILE_SPACE);
        }
        Z(ntbl_x) = keep_f9; /* as T_DoBreak leaves it */
    }
    if (Z1(menucursor_pos) & 0x40) return 2;
    return Z(menucursor_pos) ? 1 : 0;
}

/* OINST_Dialogue's text is PHONE_INTRO before a regular call, on a
 * phone away from home (at home, Minnie is there to talk to). */
static int phone_intro_call(uint8_t y) {
    if (!g_config.phone_storage || VER_JP) return 0;
    const uint8_t area = OBJ_RD(OBJM_AREA);
    const uint8_t bank = area >= 0x2b ? 0x12 : area >= 0x1a ? 0x11 : 0x10; /* SetObjectBank */
    const uint16_t ptr = (uint16_t)(OBJ_RD(OBJM_DATA_PTR) | (OBJ_RD(OBJM_DATA_PTR + 1) << 8));
    if (bank == (uint8_t)BANK_OBJ_MYHOME_PHONE && ptr == (uint16_t)CPU_OBJ_MYHOME_PHONE) return 0;
    const uint16_t id = (uint16_t)(od((uint8_t)(y + 1)) | (od((uint8_t)(y + 2)) << 8));
    return id == (CPU_UMSG_PHONE_INTRO - CPU_MSG_pointerList) / 3 && od((uint8_t)(y + 3)) == 0x1b; /* J_NONEWMONEY */
}

static int run_op(uint8_t op, uint8_t y);

int B19_0b0f(void);

/* B19_0b19: run the script at object_data from offset y. Returns carry. */
int B19_0b19(uint8_t y) {
    for (;;) {
        const uint8_t op = od(y);
        if (op) {
            const int r = run_op(op, y);
            if (r >= 0) { y = (uint8_t)r; continue; }
            if (r == OP_EXIT_RTS) return s_exit_carry;
            if (r == OP_EXIT_END) return OINST_END();
            /* OP_EXIT_B23 falls into the end handling below */
        }
        /* B19_0b23 */
        if (!Z(is_scripted)) return OINST_END();
        B31_0266();
        Z(UNK_34) = 0x40; /* SIGNAL */
        return B19_0b0f();
    }
}

int B19_0b0f(void) {
    s_phone_done = 0;
    GetObjectDataAndBank();
    return B19_0b19(OBJ_RD(OBJM_BITFIELD1) & 0x0f);
}

int B19_0b48(void) {
    GetObjectDataAndBank();
    return B19_0b19(OBJ_RD(OBJM_SCRIPT_OFFSET));
}

int B19_0b53(void) {
    B31_0266();
    GetObjectDataAndBank();
    return B19_0b19(OSO);
}

/* B19_09c7: a = interaction flags; Z set (returns 1) for a present. */
static int B19_09c7(uint8_t a) {
    uint8_t y = 0;
    if (a) y = OBJ_RD(OBJM_TYPE) & 0x3f;
    return y == 0x20;
}

/* B19_01c6: run the touch script of the object the player walked into.
 * Returns carry: clear means the frame's normal input is skipped. */
int B19_01c6(void) {
    if (B31_0266()) {
        /* B19_01e4 */
        if (!B19_0b48()) { CLEAR_TEXTBOXES_ROUTINE(); return 0; }
        return 1;
    }
    const uint8_t bf = ind_rd(RAM_object_pointer, OBJM_BITFIELD1);
    uint8_t a = bf;
    if (B19_09c7(a)) return 1;            /* a present: cpy #$20 set carry */
    if (!(a & 0x40)) return 0;            /* asl, asl: bit 6 (interactable) */
    if (!((uint8_t)(a << 2) & 0x3c)) return 1;
    Z(UNK_34) = 0x35; /* TOUCH */
    if (B19_0b0f()) return 1;
    CLEAR_TEXTBOXES_ROUTINE();
    return 0;
}

/* ------------------------------------------------------------------ */
/* Helpers used by the instructions                                    */

int GetXCharacter(uint8_t x, uint8_t *id) {
    const uint8_t a = WRAMB(CPU_party_members + x);
    if (id) *id = a;
    return !(a && a < 6);
}

void LoadCurrPlayerPtr(void) { GetPartyMemberPtr(CURR_PLR); }

void GetItemDataOffset_InA(uint8_t a) {
    ZW_SET(UNK_60, (uint16_t)(a << 3));
    BANK_SWAP(0, BANK_PRG8000); /* BANKSET_L00 */
}

static void B19_1be2(void) { ZW_SET(UNK_60, ZW(UNK_60) + CPU_ItemTable); }

void GetItemDataPointer(void) {
    GetItemDataOffset_InA(CURR_ITEM);
    B19_1be2();
}

void LOAD_ITEM_PRICE(void) {
    GetItemDataPointer();
    g_ram[ZP_input_word] = ind_rd(RAM_UNK_60, 6);
    g_ram[ZP_input_word + 1] = ind_rd(RAM_UNK_60, 7);
    B19_0b41();
}

/* B19_1b6f's text slots (.define dude: WHERE_JP_STRINGS_ARE; pmb_pad3 VER_JP). */
#define DUDE (VER_JP ? RAM_pmb_pad3 : RAM_WHERE_JP_STRINGS_ARE)

/* B19_1b6f: point the [Name] text slot at the current character. */
void B19_1b6f(void) {
    LoadCurrPlayerPtr();
    WRAMB(DUDE) = 4;
    const uint16_t p = (uint16_t)(ZW(UNK_60) + 0x38);
    WRAMB(DUDE + 1) = (uint8_t)p;
    WRAMB(DUDE + 2) = (uint8_t)(p >> 8);
}

/* B19_1b8c: copy the current item's name into the [Item] text slot. */
void B19_1b8c(void) {
    GetItemDataPointer();
    if (RT_ON()) rt_item_article(); /* $FEED */
    ZW_SET(UNK_64, cpu_read16(ZW(UNK_60)));
    uint8_t y = 0;
    for (;;) {
        const uint8_t c = ind_rd(RAM_UNK_64, y);
        WRAMB(DUDE + 4 + y) = c;
        y++;
        if (!c) break;
    }
    B19_0b41();
}

static void GetInventoryPointer(uint8_t id) {
    GetPartyMemberPtr(id);
    ZW_SET(UNK_60, ZW(UNK_60) + 0x20);
}

static void GetItemStoragePointer(void) { ZW_SET(UNK_60, RAM_item_storage); }

/* Find item a in the list at UNK_60 of length UNK_64; carry clear if
 * found (Y = slot). */
static int find_slot(uint8_t a, uint8_t len, uint8_t *y) {
    g_ram[0x64] = len;
    for (uint8_t i = 0; i < len; i++)
        if (ind_rd(RAM_UNK_60, i) == a) { *y = i; return 0; }
    *y = len;
    return 1;
}

int GetItemInventorySlot(uint8_t a, uint8_t *y) {
    GetInventoryPointer(CURR_PLR);
    return find_slot(a, 8, y);
}

static int GetItemStorageSlot(uint8_t a, uint8_t *y) {
    GetItemStoragePointer();
    return find_slot(a, 0x50, y);
}

/* B19_107e: remove slot y, shifting the rest down. */
static void B19_107e(uint8_t y) {
    const uint8_t len = g_ram[0x64];
    for (y++; y < len; y++) ind_wr(RAM_UNK_60, (uint8_t)(y - 1), ind_rd(RAM_UNK_60, y));
    ind_wr(RAM_UNK_60, (uint8_t)(y - 1), 0);
}

int IsTargetInventoryFull(void) {
    uint8_t y;
    if (GetItemInventorySlot(0, &y)) return 1;
    ind_wr(RAM_UNK_60, y, CURR_ITEM);
    return 0;
}

static int IsKeyItem(void) {
    GetItemDataPointer();
    return (ind_rd(RAM_UNK_60, 2) & 0x80) != 0;
}

static int GetPlayerPosInParty(uint8_t *x) {
    for (uint8_t i = 0; i < 4; i++)
        if (WRAMB(CPU_party_members + i) == CURR_PLR) { *x = i; return 0; }
    *x = 4;
    return 1;
}

void B30_0daf(uint8_t x) {
    Z1(UNK_24) = x;
    Z(UNK_1F) = fixed_rd((uint16_t)(CPU_B30_0daf_TeleportSpeeds + x));
}

void B30_0de4(uint8_t a) {
    const uint8_t prev = g_ram[RAM_current_music];
    PlayMusic(a);
    Z(pad1_forced) = 0;
    while (!(Z(pad1_forced) & 0x40) && g_ram[RAM_current_music]) WaitNMI();
    Z(pad1_forced) = 0;
    PlayMusic(prev);
}

/* B19_1ebb / B19_1ed3 / Game_Begin (overworld.asm): save the game. */
static void B19_1ebb(uint8_t slot) {
    slot &= 7;
    Z1(UNK_68) = (uint8_t)(slot * 3 + 0x77);
    Z(UNK_68) = 0;
    ZW_SET(UNK_64, CPU_starting_sram);
}

static void B19_1ed3(void) {
    uint16_t sum = 0;
    for (int i = 0; i < 0x300; i += 2) sum = (uint16_t)(sum + cpu_read16((uint16_t)(CPU_starting_sram + i)));
    ZW_SET(temp_word, sum);
    ZW_SET(UNK_64, CPU_starting_sram);
}

void Game_Begin(void) {
    B19_1ebb(W(save_slot));
    B19_1ed3();
    const uint16_t c = (uint16_t)(cpu_read16(CPU_starting_sram) - ZW(temp_word));
    cpu_write(CPU_starting_sram, (uint8_t)c);
    cpu_write(CPU_starting_sram + 1, (uint8_t)(c >> 8));
    for (int i = 0; i < 0x300; i++)
        cpu_write((uint16_t)(ZW(UNK_68) + i), cpu_read((uint16_t)(CPU_starting_sram + i)));
    Z1(UNK_64) = (uint8_t)(Z1(UNK_64) + 3);
    Z1(UNK_68) = (uint8_t)(Z1(UNK_68) + 3);
    game_sram_written();
}

/* ------------------------------------------------------------------ */
/* Instructions                                                        */

static int JMP(uint8_t y) { y++; return od(y); }
static int skip2(uint8_t y) { return (uint8_t)(y + 2); }
static int JumpCS(int c, uint8_t y) { return c ? skip2(y) : JMP(y); }
static int JumpNE(int zero, uint8_t y) { return zero ? skip2(y) : JMP(y); } /* zero: Z flag set */

static uint8_t B19_0e58(uint8_t y, uint8_t *bit, uint8_t *idx) {
    y++;
    OSO = y;
    const uint8_t d = od(y);
    *bit = d & 7;
    *idx = d >> 3;
    return WRAMB(RAM_event_flags + *idx);
}

static int B19_1023(void) { return JMP(OSO); }
static int B19_101e(void) { return (uint8_t)(OSO + 2); }

static void B19_1032(uint8_t y) {
    y++;
    CURR_PLR = od(y);
    OSO = y;
    B19_1b6f();
}

static void LoadGenericItemData(uint8_t y) {
    y++;
    CURR_ITEM = od(y);
    OSO = y;
    LOAD_ITEM_PRICE();
    B19_1b8c();
}

static void B19_0f87(void) { g_ram[ZP_input_word] = 0xff; g_ram[ZP_input_word + 1] = 0xff; }

/* B19_12c3: object index of object_pointer. */
static uint8_t B19_12c3(void) {
    return (uint8_t)((ZW(object_pointer) - RAM_object_memory) >> 5);
}

/* B19_129c: start riding a vehicle. Returns 1 when the script ends. */
static int B19_129c(uint8_t a, uint8_t y) {
    OSO = y;
    if (!((a ^ Z(is_tank)) & 0x7f)) return 0;
    Z(is_tank) = a;
    OBJ_WR(OBJM_SCRIPT_OFFSET, OSO);
    Z(is_scripted) = B19_12c3() | 0x80;
    return 1;
}

static void B19_12de(uint8_t a) {
    uint8_t *om = &g_wram[RAM_object_memory - 0x6000];
    om[0] = a;
    const uint16_t cfg = (uint16_t)(CPU_Object_Configs + (uint8_t)(a << 2));
    om[OBJM_TILES] = fixed_rd((uint16_t)(cfg + 2));
    om[OBJM_BITFIELD1] = fixed_rd((uint16_t)(cfg + 3));
    const uint8_t d = od((uint8_t)(OSO + 1));
    om[OBJM_DIRECTION] = d;
    om[OBJM_UNK1 + 1] = d;
}

static void B19_12d8(uint8_t a, uint16_t sprite) {
    uint8_t *om = &g_wram[RAM_object_memory - 0x6000];
    om[OBJM_SPRITE_BASE] = (uint8_t)sprite;
    om[OBJM_SPRITE_BASE + 1] = (uint8_t)(sprite >> 8);
    B19_12de(a);
}

static void MakeTrainObject(uint8_t a, uint8_t off) {
    uint8_t *om = &g_wram[RAM_object_memory - 0x6000 + off];
    om[0] = a;
    om[OBJM_SPRITE_BASE] = (uint8_t)CPU_SPRITEDEF_TRAIN_DL;
    om[OBJM_SPRITE_BASE + 1] = (uint8_t)(CPU_SPRITEDEF_TRAIN_DL >> 8);
    const uint16_t cfg = (uint16_t)(CPU_Object_Configs + (uint8_t)(a << 2));
    om[OBJM_TILES] = fixed_rd((uint16_t)(cfg + 2));
    om[OBJM_BITFIELD1] = fixed_rd((uint16_t)(cfg + 3));
}

static void MaxCurrCharaHP(void) {
    ind_wr(RAM_UNK_60, 0x14, ind_rd(RAM_UNK_60, 3));
    ind_wr(RAM_UNK_60, 0x15, ind_rd(RAM_UNK_60, 4));
}
static void MaxCurrCharaPP(void) {
    ind_wr(RAM_UNK_60, 0x16, ind_rd(RAM_UNK_60, 5));
    ind_wr(RAM_UNK_60, 0x17, ind_rd(RAM_UNK_60, 6));
}

/* B19_1561: heal the living party (sleeping at a hotel). */
void B19_1561(void) {
    for (uint8_t x = 0; x < 4; x++) {
        const uint8_t id = WRAMB(CPU_party_members + x);
        if (!id) continue;
        GetPartyMemberPtr(id);
        if (ind_rd(RAM_UNK_60, 1) & 0x80) continue;
        MaxCurrCharaHP();
        MaxCurrCharaPP();
    }
    B30_0de4(0x20);
}

static void B19_15c2(uint8_t y) { OSO = y; LoadCurrPlayerPtr(); }

/* In a talk started with the Talk button, a window the command window
 * draws before Talk (the cash window, or the party window with a "Who?"
 * choice's names), under what is on screen (its tiles go back over the
 * window, and the NMI queue, which keeps the message box's rows for its
 * scroll, is put back). */
static void talk_button_window(uint16_t pack) {
    static uint8_t vram[sizeof(g_hw.vram)], drawn[sizeof(g_hw.vram)], queue[0x100];
    WaitNMI();
    memcpy(vram, g_hw.vram, sizeof(vram));
    memcpy(drawn, g_hw.vram_written, sizeof(drawn));
    memcpy(queue, &g_ram[RAM_nmi_queue], sizeof(queue));
    /* The text engine's state ($28-$7F, as roll_redraw keeps it): the
     * talk goes on where it was. */
    uint8_t zp[0x58];
    memcpy(zp, &g_ram[0x28], sizeof(zp));
    const uint8_t banks[2] = { g_ram[RAM_current_banks + BANK_PRG8000], g_ram[RAM_current_banks + BANK_PRGA000] };
    SetupPartyUi();
    DrawWindowJpDirect(pack);
    WaitNMI();
    BANK_SWAP(banks[1], BANK_PRGA000);
    BANK_SWAP(banks[0], BANK_PRG8000);
    memcpy(&g_ram[0x28], zp, sizeof(zp));
    for (size_t i = 0; i < sizeof(vram); i++) /* tiles; the party window's colours stay */
        if (drawn[i] && (i & 0x3ff) < 0x3c0) g_hw.vram[i] = vram[i];
    memcpy(&g_ram[RAM_nmi_queue], queue, sizeof(queue));
}

/* The cash window, for a price, a choice or money changing hands. */
static void talk_button_cash(void) {
    if (TalkButtonNeeds(TB_CASH)) talk_button_window(CPU_cash_box_top_2);
}

/* B19_1763: the "Who?" party menu. Carry set if cancelled. */
int B19_1763_who(void);
static int B19_1763(void) {
    Z(ntbl_x) = 2;
    Z(ntbl_y) = 0x19;
    for (int x = 2; x >= 0; x--) {
        if (!g_wram[RAM_party_choice_is - 0x6000 + x]) break;
        AddTileViaNMI(TILE_SPACE);
        Z(ntbl_y) -= 2;
    }
    Z(ntbl_x)--;
    Z(ntbl_y) = (uint8_t)(Z(ntbl_y) - 4);
    DrawWindowJpDirect(CPU_window_who);
    B19_0b41();
    ZW_SET(UNK_80, CPU_Who_Choicer);
    PRINT_CURR_CHOICER();
    if (!(Z1(menucursor_pos) & 0x80)) return 1;
    B31_10b0(0xff); /* '>' */
    CURR_PLR = g_wram[RAM_party_choice_is - 0x6000 + Z(menucursor_pos)];
    return 0;
}

/* OINST_PromptInputNum. */
static int OINST_PromptInputNum(uint8_t y) {
    OSO = y;
    talk_button_cash();
    B19_1c28();
    for (int x = (int)(CPU_number_input_placeholder_END - CPU_number_input_placeholder) - 1; x >= 0; x--)
        g_ram[0x68 + x] = fixed_rd((uint16_t)(CPU_number_input_placeholder + x));
    Z(tilepack_ptr) = (uint8_t)CPU_do_numinput_load;
    Z(text_id) = (uint8_t)(CPU_do_numinput_load >> 8);
    if (RT_ON()) Z(ntbl_x)++; /* $BFA2: one column right */
    O_TextInterpretString(0x1c);
    ZW_SET(UNK_80, CPU_numinput_choicer);
    ZW_SET(UNK_84, 0x6c);
    Z(menu_x_pos) = 0;
    Z(menu_y_pos) = 0;
    Z(menucursor_pos) = 0;
    for (;;) {
        Z(ntbl_x) = RT_ON() ? 0x07 : VER_JP ? 0x10 : 0x0c;
        B31_0f7c();
        const uint8_t b = Z1(menucursor_pos) & 0x0c;
        if (!b) break;
        const uint8_t x = Z(menucursor_pos);
        uint8_t t = g_ram[0x6c + x];
        if (VER_JP) {
            /* MOTHER's digits are two runs: 0-4 at $5B, 5-9 at $7B. */
            if (b & 0x08) { t++; if (t == 0x5f + 1) t = 0x7b; if (t == 0x7f + 1) t = 0x5b; }
            else { t--; if (t == 0x5b - 1) t = 0x7f; if (t == 0x7b - 1) t = 0x5f; }
        } else if (b & 0x08) { t++; if (t == 0xb9 + 1) t = 0xb0; }  /* '9'+1 -> '0' */
        else { t--; if (t == 0xb0 - 1) t = 0xb9; }
        g_ram[0x6c + x] = t;
        B31_10b0(t);
    }
    B31_11a4();
    g_ram[ZP_input_word] = g_ram[0x60];
    g_ram[ZP_input_word + 1] = g_ram[0x61];
    Z(ntbl_x) = RT_ON() ? 2 : VER_JP ? 0x0b : 8;
    return JumpNE((Z1(menucursor_pos) & 0x40) == 0, OSO);
}

/* Character/item menus used by scripts live in commands.c. */
int OpenOverworldGoods(void);
int OpenMenuStorage(void);
int B19_1814(void);
int B19_19e4(void);
void EquipItemStart_confiscated(void);
void B19_1d3b(void);
void REMOVE_PARTY_MEMBER(uint8_t id, int *carry);
int B30_1759(uint8_t id);
void B30_1b40(uint8_t level);
void ReconfigurePartyRoutine(void);
void OINST_DoLiveHouse_impl(void);
/* TempUpperBankswitch: the cutscenes run in their own bank and the $A000
 * bank the script ran with (bank $13: the text engine's choicers, the
 * "more" arrow's tile among them) is back afterwards; what they call can
 * swap it (the tombstone's message box showed a wrong arrow). */
static void temp_upper(void (*fn)(void)) {
    const uint8_t keep = g_ram[RAM_current_banks + BANK_PRGA000];
    fn();
    BANK_SWAP(keep, BANK_PRGA000);
}
void OINST_DoTombstone_impl(void);

/* Pass on items (an option): a shop item bought several at once. The
 * count applies to the next TryGiveItem of the same shopkeeper's script
 * (object_data), so no later gift can come in multiples. */
static uint8_t s_buy_count;
static uint16_t s_buy_unit, s_buy_from;

/* The shop scripts' own room check: they set flag 0, clear it when the
 * buyer has a free Goods slot, and right after the item list jump on it
 * (op $12, flag 0) to the clerk's "you can't carry more" line. at is
 * where that check would be. */
static int shop_room_check_at(uint8_t at) { return od(at) == 0x12 && od((uint8_t)(at + 1)) == 0; }
static int shop_says_no_room(void) { return (WRAMB(RAM_event_flags) & all_bits(0)) != 0; }

/* How many? after a shop pick: up to 9, as many as the wallet pays for.
 * The price (input_word) becomes the total, so the script's own money
 * check and text use it. Asking for more than the party has room for
 * (the buyer's free slots, then everyone else's, as the items are passed
 * on) sets the script's no-room flag, so the clerk says so in the game's
 * own words and nothing is bought. Without Pass on items only the
 * buyer's free slots count. Returns 0 when cancelled. */
static int buy_quantity(void) {
    s_buy_count = 1;
    if (!g_config.buy_many || VER_JP) return 1; /* the US item names */
    const uint8_t check = (uint8_t)(OSO + 2);
    if (!shop_room_check_at(check) || shop_says_no_room()) return 1; /* the game decides */
    const unsigned unit = g_ram[ZP_input_word] | (g_ram[ZP_input_word + 1] << 8);
    const unsigned wallet = W(wallet_money) | (W(wallet_money + 1) << 8);
    unsigned max = unit ? wallet / unit : 9;
    if (max > 9) max = 9;
    if (max < 2) return 1;
    unsigned room = 0;
    for (uint8_t x = 0; x < 4; x++) {
        const uint8_t id = WRAMB(CPU_party_members + x);
        if (!id || (!g_config.easy_inventory && id != CURR_PLR)) continue; /* passed on only with Pass on items */
        for (int i = 0; i < 8; i++)
            if (!WRAMB(CPU_party_data - 0x40 + id * 0x40 + 0x20 + i)) room++;
    }
    options_open_quantity(CURR_ITEM, unit, (uint8_t)max);
    while (options_is_open()) sched_wait_frame();
    do sched_wait_frame(); while (Z(pad1_hold)); /* as CommandSetup (commands.c) */
    Z(pad1_forced) = 0;
    const unsigned n = options_quantity();
    if (!n) return 0;
    if (n > room) { /* the script's own check turns it down */
        WRAMB(RAM_event_flags) |= all_bits(0);
        return 1;
    }
    const unsigned total = unit * n;
    g_ram[ZP_input_word] = (uint8_t)total;
    g_ram[ZP_input_word + 1] = (uint8_t)(total >> 8);
    s_buy_count = (uint8_t)n;
    s_buy_unit = (uint16_t)unit;
    s_buy_from = ZW(object_data);
    return 1;
}

static int choose_and_load(int (*menu)(void), uint8_t state, uint8_t y) {
    PS = state;
    OSO = y;
    const uint8_t sx = Z(ntbl_x), sy = Z(ntbl_y);
    const int cancelled = menu();
    Z(ntbl_y) = sy;
    Z(ntbl_x) = sx;
    if (cancelled) return JMP(OSO);
    LOAD_ITEM_PRICE();
    B19_1b8c();
    if (state == 0x22 && !buy_quantity()) return JMP(OSO);
    return (uint8_t)(OSO + 2);
}

/* TryGiveItem's slot: CURR_PLR's first free one; with Pass on items,
 * when that is full, the next member with room takes it (and becomes
 * CURR_PLR, so the script's text names them). */
static int give_slot(uint8_t *idx) {
    if (!GetItemInventorySlot(0, idx)) return 1;
    if (!g_config.easy_inventory || VER_JP) return 0;
    const uint8_t was = CURR_PLR;
    for (uint8_t x = 0; x < 4; x++) {
        uint8_t id;
        if (GetXCharacter(x, &id) || id == was) continue;
        CURR_PLR = id;
        if (!GetItemInventorySlot(0, idx)) return 1;
    }
    CURR_PLR = was;
    GetItemInventorySlot(0, idx);
    return 0;
}

static int run_op(uint8_t op, uint8_t y) {
    uint8_t a, bit, idx;
    int c;
    switch (op) {
    case 0x01: return JMP(y);
    case 0x02: { /* OINST_JSR */
        const uint16_t saved = ZW(object_data);
        const uint8_t lo = od((uint8_t)(y + 1)), hi = od((uint8_t)(y + 2));
        OSO = od((uint8_t)(y + 3));
        y = (uint8_t)(y + 4);
        Z(object_data) = lo;
        Z1(object_data) = hi;
        const uint8_t ret = y;
        B19_0b19(OSO);
        ZW_SET(object_data, saved);
        if (s_phone_done) return OP_EXIT_RTS; /* the call ended the phone's script */
        return ret;
    }
    case 0x03: s_exit_carry = 0; return OP_EXIT_RTS; /* OINST_RTS */
    case 0x04: { /* OINST_MelodyDelayHook */
        const uint8_t m = W(xpos_music) & 0x3f;
        /* VER_JP: instruction 04 is OINST_Delay (no melody screen). */
        if (VER_JP || m < 0x24 || m >= 0x2c) {
            y++;
            const uint8_t n = od(y);
            y++;
            WaitXFrames_Min1(n);
            return y;
        }
        y++;
        MelodyScene(od(y));
        y++;
        return y;
    }
    case 0x05: case 0x06: return (uint8_t)(y + 2); /* OINST_SpawnIfFlag */
    case 0x07: case 0x0E: case 0x5E: /* OINST_InfiniteLoop */
        for (;;) WaitNMI();
    case 0x08: /* OINST_Dialogue */
        if (phone_intro_call(y)) {
            const int who = PhoneWhoToCall();
            if (who) {
                if (who == 1) PhoneCallMinnie(); /* her script closes the window */
                else OINST_END();
                s_exit_carry = 0;
                s_phone_done = 1;
                return OP_EXIT_RTS;
            }
        }
        y++; Z(tilepack_ptr) = od(y);
        y++; Z(text_id) = od(y);
        if (RT_ON()) { RT_ZP(0xfb) = Z(tilepack_ptr); RT_ZP(0xfa) = Z(text_id); } /* $BF3B */
        y++;
        OSO = y;
        if (message_has_money()) talk_button_cash(); /* a price: the wallet beside it */
        O_PrintText();
        return OSO;
    case 0x09: /* OINST_PromptYesNo */
        OSO = y;
        talk_button_cash();
        DrawYesNoPrompt();
        return JumpNE(Z(menucursor_pos) == 0, OSO);
    case 0x0A: case 0x0B: case 0x34: case 0x35: case 0x40: /* OINST_JMP_NotCondition */
        if (op != Z(UNK_34)) return JMP(y);
        return skip2(y);
    case 0x0C: /* OINST_JMP_NotPSI */
        y++;
        a = (uint8_t)(od(y) + 0xc0);
        if (a != CURR_ITEM) return JMP(y);
        if (op != Z(UNK_34)) return JMP(y);
        return skip2(y);
    case 0x0D: /* OINST_JMP_NotItem */
        y++;
        a = od(y);
        if (a != CURR_ITEM) return JMP(y);
        if (op != Z(UNK_34)) return JMP(y);
        return skip2(y);
    case 0x0F: /* OINST_Reset */
        OINST_END();
        OT0_DefaultTransition();
        game_reset();
        return 0; /* (not reached: game_reset jumps back to the start) */
    case 0x10: /* OINST_SetFlag */
        a = B19_0e58(y, &bit, &idx);
        WRAMB(RAM_event_flags + idx) = a | all_bits(bit);
        return (uint8_t)(OSO + 1);
    case 0x11: /* OINST_ClearFlag */
        a = B19_0e58(y, &bit, &idx);
        WRAMB(RAM_event_flags + idx) = (uint8_t)((a | all_bits(bit)) ^ all_bits(bit));
        return (uint8_t)(OSO + 1);
    case 0x12: /* OINST_JMP_FlagClear */
        a = B19_0e58(y, &bit, &idx);
        a = (uint8_t)((a & all_bits(bit)) ^ all_bits(bit));
        return JumpNE(a == 0, OSO) ;
    case 0x13: y++; WRAMB(RAM_script_counters + od(y))--; return (uint8_t)(y + 1);
    case 0x14: y++; WRAMB(RAM_script_counters + od(y))++; return (uint8_t)(y + 1);
    case 0x15: y++; WRAMB(RAM_script_counters + od(y)) = 0; return (uint8_t)(y + 1);
    case 0x16: /* OINST_JMP_LessThan */
        y++;
        a = WRAMB(RAM_script_counters + od(y));
        y++;
        return JumpCS(a >= od(y), y);
    case 0x17: /* OINST_WriteSaveMeta */
        y++;
        idx = od(y) & 0x3f;
        y++;
        WRAMB(CPU_starting_sram + idx) = od(y);
        return (uint8_t)(y + 1);
    case 0x18: { /* OINST_ChooseChara */
        PS = 0x18;
        const uint8_t sx = Z(ntbl_x), sy = Z(ntbl_y);
        talk_button_cash();
        if (TalkButtonNeeds(TB_PARTY)) talk_button_window(CPU_window_unk);
        OSO = y;
        c = B19_1763();
        Z(ntbl_y) = sy;
        Z(ntbl_x) = sx;
        if (c) return JMP(OSO);
        B19_1b6f();
        return (uint8_t)(OSO + 2);
    }
    case 0x19: B19_1032(y); return (uint8_t)(OSO + 1); /* OINST_LoadChara */
    case 0x1A: y++; return JumpNE(CURR_PLR == od(y), y); /* OINST_JMP_NotChara */
    case 0x1B: /* OINST_JMP_DadMoneyClr */
        a = (uint8_t)(W(dad_money) | W(dad_money + 1) | W(dad_money + 2));
        return a == 0 ? JMP(y) : skip2(y);
    case 0x1C: return OINST_PromptInputNum(y);
    case 0x1D: /* OINST_LoadNum */
        y++; g_ram[ZP_input_word] = od(y);
        y++; g_ram[ZP_input_word + 1] = od(y);
        return (uint8_t)(y + 1);
    case 0x1E: { /* OINST_JMP_Compare2Inputs */
        c = 1;
        y++; (void)sbc8(g_ram[ZP_input_word], od(y), &c);
        y++; (void)sbc8(g_ram[ZP_input_word + 1], od(y), &c);
        return JumpCS(c, y);
    }
    case 0x1F: OSO = y; B19_1c28(); return (uint8_t)(OSO + 1); /* OINST_ShowWallet */
    case 0x20: return choose_and_load(OpenOverworldGoods, 0x20, y);
    case 0x21: return choose_and_load(OpenMenuStorage, 0x21, y);
    case 0x22: return choose_and_load(B19_1814, 0x22, y);
    case 0x23: /* OINST_JMP_ItemNotInCurrentCharaInv */
        LoadGenericItemData(y);
        return GetItemInventorySlot(CURR_ITEM, &idx) ? B19_1023() : B19_101e();
    case 0x24: /* OINST_JMP_ItemNotInStorage */
        LoadGenericItemData(y);
        return GetItemStorageSlot(CURR_ITEM, &idx) ? B19_1023() : B19_101e();
    case 0x25: LoadGenericItemData(y); return (uint8_t)(OSO + 1); /* OINST_LoadItem */
    case 0x26: y++; return CURR_ITEM == od(y) ? skip2(y) : JMP(y); /* OINST_JMP_NotItemSelected */
    case 0x27: /* OINST_JMP_ItemNotInInv */
        LoadGenericItemData(y);
        for (uint8_t x = 0; x < 4; x++) {
            uint8_t id;
            if (GetXCharacter(x, &id)) continue;
            CURR_PLR = id;
            if (!GetItemInventorySlot(CURR_ITEM, &idx)) return B19_101e();
        }
        return B19_1023();
    case 0x28: case 0x29: { /* OINST_JMP_GiveMoney / TakeMoney */
        talk_button_cash();
        const uint16_t w = (uint16_t)(W(wallet_money) | (W(wallet_money + 1) << 8));
        const uint16_t n = (uint16_t)(g_ram[ZP_input_word] | (g_ram[ZP_input_word + 1] << 8));
        uint32_t r;
        int ok;
        if (op == 0x28) { r = (uint32_t)w + n; ok = r <= 0xffff; }
        else { r = (uint32_t)(w - n) & 0xffff; ok = w >= n; }
        ZW_SET(temp_word, r);
        if (!ok) return JMP(y);
        W(wallet_money) = (uint8_t)r;
        W(wallet_money + 1) = (uint8_t)(r >> 8);
        return skip2(y);
    }
    case 0x2A: case 0x2B: { /* OINST_TryDeposit / TryWithdrawl */
        talk_button_cash();
        const uint32_t b = (uint32_t)W(bank_money) | ((uint32_t)W(bank_money + 1) << 8) | ((uint32_t)W(bank_money + 2) << 16);
        const uint32_t n = (uint32_t)(g_ram[ZP_input_word] | (g_ram[ZP_input_word + 1] << 8));
        uint32_t r;
        int ok;
        if (op == 0x2A) { r = b + n; ok = r <= 0xffffff; }
        else { r = (b - n) & 0xffffff; ok = b >= n; }
        g_ram[0x60] = (uint8_t)r; g_ram[0x61] = (uint8_t)(r >> 8); g_ram[0x62] = (uint8_t)(r >> 16);
        if (!ok) return JMP(y);
        W(bank_money) = g_ram[0x60];
        W(bank_money + 1) = g_ram[0x61];
        W(bank_money + 2) = g_ram[0x62];
        return skip2(y);
    }
    case 0x2C: { /* OINST_JMP_CurrItemKey */
        OSO = y;
        const int key = IsKeyItem();
        B19_0b41();
        if (key) return B19_1023();
        if (GetItemInventorySlot(CURR_ITEM, &idx)) return B19_1023();
        B19_107e(idx);
        return B19_101e();
    }
    case 0x2D: { /* OINST_TryGiveItem */
        OSO = y;
        const unsigned n = s_buy_count > 1 && ZW(object_data) == s_buy_from ? s_buy_count : 1;
        s_buy_count = 0;
        unsigned given = 0;
        while (given < n && give_slot(&idx)) {
            ind_wr(RAM_UNK_60, idx, CURR_ITEM);
            given++;
        }
        if (!given) return B19_1023();
        if (given < n) { /* the ones that did not fit are paid back */
            unsigned w = W(wallet_money) | (W(wallet_money + 1) << 8);
            w += (n - given) * s_buy_unit;
            if (w > 0xffff) w = 0xffff;
            W(wallet_money) = (uint8_t)w;
            W(wallet_money + 1) = (uint8_t)(w >> 8);
        }
        return (uint8_t)(OSO + 2);
    }
    case 0x2E: /* OINST_TryRemoveItem */
        OSO = y;
        if (GetItemInventorySlot(CURR_ITEM, &idx)) return B19_1023();
        B19_107e(idx);
        return B19_101e();
    case 0x2F: /* OINST_TryDepositItem */
        OSO = y;
        if (GetItemStorageSlot(0, &idx)) return B19_1023();
        ind_wr(RAM_UNK_60, idx, CURR_ITEM);
        return (uint8_t)(OSO + 2);
    case 0x30: /* OINST_TryWithdrawItem */
        OSO = y;
        if (GetItemStorageSlot(CURR_ITEM, &idx)) return B19_1023();
        B19_107e(idx);
        return B19_101e();
    case 0x31: { /* OINST_TrySelectCharaInvSlot */
        y++;
        const uint8_t slot = od(y);
        OSO = y;
        GetInventoryPointer(CURR_PLR);
        a = ind_rd(RAM_UNK_60, slot);
        if (!a) return B19_1023();
        CURR_ITEM = a;
        LOAD_ITEM_PRICE();
        B19_1b8c();
        return B19_101e();
    }
    case 0x32: /* OINST_DivideNumBy100 */
        y++;
        g_ram[0x64] = od(y);
        OSO = y;
        g_ram[0x60] = g_ram[ZP_input_word];
        g_ram[0x61] = g_ram[ZP_input_word + 1];
        Mult16x8();
        g_ram[0x64] = 100;
        B31_113d();
        y = (uint8_t)(OSO + 1);
        if (g_ram[0x62]) { B19_0f87(); return y; }
        g_ram[ZP_input_word] = g_ram[0x60];
        g_ram[ZP_input_word + 1] = g_ram[0x61];
        return y;
    case 0x33: { /* OINST_JMP_CharaNotInParty */
        B19_1032(y);
        uint8_t x;
        return GetPlayerPosInParty(&x) ? B19_1023() : B19_101e();
    }
    case 0x36: /* OINST_JMP_NotFacing */
        OSO = y;
        a = od(2) & 0x3f;
        return a == g_wram[RAM_object_memory - 0x6000 + OBJM_DIRECTION] ? skip2(OSO) : JMP(OSO);
    case 0x37: /* OINST_CustomMenu */
        y++; Z(tilepack_ptr) = od(y);
        y++; Z(text_id) = od(y);
        y++;
        OSO = y;
        O_TextInterpretString(0x37);
        if (RT_ON()) rt_prompt_width(); /* $BFBC */
        B19_0dc1();
        y = OSO;
        if (Z1(menucursor_pos) & 0x40) return JMP(y);
        if (Z(menucursor_pos)) return od(y);
        return skip2(y);
    case 0x38: /* OINST_JMP_InvEmpty */
        OSO = y;
        for (uint8_t x = 0; x < 4; x++) {
            uint8_t id;
            if (GetXCharacter(x, &id)) continue;
            GetInventoryPointer(id);
            for (uint8_t i = 0; i < 8; i++) if (ind_rd(RAM_UNK_60, i)) return (uint8_t)(OSO + 2);
        }
        return JMP(OSO);
    case 0x39: /* OINST_JMP_StorageEmpty */
        OSO = y;
        GetItemStoragePointer();
        for (uint8_t i = 0; i < 0x50; i++) if (ind_rd(RAM_UNK_60, i)) return (uint8_t)(OSO + 2);
        return JMP(OSO);
    case 0x3A: { /* OINST_LoadCharaInParty */
        y++;
        const uint8_t x = od(y);
        OSO = y;
        if (x >= 4 || !WRAMB(CPU_party_members + x)) return JMP(OSO);
        CURR_PLR = WRAMB(CPU_party_members + x);
        B19_1b6f();
        return (uint8_t)(OSO + 2);
    }
    case 0x3B: /* OINST_SetObjectType */
        y++;
        OSO = y;
        SetObjectType(od(y));
        return (uint8_t)(OSO + 1);
    case 0x3C: y++; Z(fade_type) = od(y); return (uint8_t)(y + 1); /* OINST_SetFadeType */
    case 0x3D: /* OINST_Teleport */
        y++;
        obj_prep_teleport(y);
        return (uint8_t)(y + 4);
    case 0x3E: { /* OINST_MoveObject */
        y++; const uint8_t lo = od(y);
        y++; const uint8_t hi = od(y);
        y++;
        OSO = y;
        OBJ_WR(OBJM_UNK2 + 2, hi);
        OBJ_WR(OBJM_UNK2 + 1, lo);
        OBJ_WR(OBJM_TYPE, 7);
        OBJ_WR(OBJM_UNK2, od(0) & 0x3f);
        OBJ_WR(OBJM_BITFIELD1, OBJ_RD(OBJM_BITFIELD1) & (uint8_t)~OBJ_BF1_INTERACTABLE);
        OBJ_WR(OBJM_SCRIPT_OFFSET, OSO);
        const uint8_t d = g_wram[RAM_object_memory - 0x6000 + OBJM_DIRECTION];
        g_wram[RAM_object_memory - 0x6000 + OBJM_UNK1 + 1] =
            (uint8_t)(fixed_rd((uint16_t)(CPU_xy_unknown + (uint8_t)(d << 3) + 4)) >> 2);
        return OP_EXIT_B23;
    }
    case 0x3F: /* OINST_Signal */
        y++;
        Z(is_scripted) = (uint8_t)(od(y) + 4);
        return (uint8_t)(y + 1);
    case 0x41: /* OINST_WarpToSaveSpot */
        for (int x = 3; x >= 0; x--) W(xpos_music + x) = W(save_coordinates + x);
        Z(fade_flag) = 0x20;
        Z(autowalk_direction) = 0;
        return (uint8_t)(y + 1);
    case 0x42: { /* OINST_AddChara */
        B19_1032(y);
        const uint16_t op_ = ZW(object_pointer);
        c = B30_1759(CURR_PLR);
        if (!c) RecruitCatchUp(CURR_PLR);
        ZW_SET(object_pointer, op_);
        return JumpCS(!c, OSO);
    }
    case 0x43: { /* OINST_RemoveChara */
        B19_1032(y);
        const uint16_t op_ = ZW(object_pointer);
        REMOVE_PARTY_MEMBER(CURR_PLR, &c);
        ZW_SET(object_pointer, op_);
        return JumpCS(!c, OSO);
    }
    case 0x44: /* OINST_StartEncounter */
        y++;
        Z(enemy_group) = od(y);
        Z(is_scripted) = B19_12c3();
        OSO = (uint8_t)(y + 1);
        return OP_EXIT_END;
    case 0x45: { /* OINST_MultiplyByPartySize */
        OSO = y;
        const uint16_t base = (uint16_t)(g_ram[ZP_input_word] | (g_ram[ZP_input_word + 1] << 8));
        for (uint8_t x = 1; x < 4; x++) {
            uint8_t id;
            if (GetXCharacter(x, &id)) continue;
            GetPartyMemberPtr(id);
            if (ind_rd(RAM_UNK_60, 1) & 0x80) continue;
            uint32_t s2 = (uint32_t)base + (uint32_t)(g_ram[ZP_input_word] | (g_ram[ZP_input_word + 1] << 8));
            g_ram[ZP_input_word] = (uint8_t)s2;
            g_ram[ZP_input_word + 1] = (uint8_t)(s2 >> 8);
            if (s2 > 0xffff) B19_0f87();
        }
        return (uint8_t)(OSO + 1);
    }
    case 0x46: /* OINST_MoveRocket */
        if (B19_129c(g_ram[RAM_current_banks + 1], y)) return OP_EXIT_END;
        return (uint8_t)(OSO + 2);
    case 0x47: /* OINST_DoPlane */
        if (B19_129c(0x74, y)) return OP_EXIT_END;
        B19_12d8(9, CPU_SPRITEDEF_PLANE);
        g_wram[RAM_object_memory - 0x6000 + OBJM_UNK1 + 2] = 0x0f;
        B30_0daf(0x10);
        return (uint8_t)(OSO + 2);
    case 0x48: /* OINST_DoTank */
        if (B19_129c(0x74, y)) return OP_EXIT_END;
        B19_12d8(0x0a, CPU_SPRITEDEF_TANK);
        B30_0daf(8);
        return (uint8_t)(OSO + 2);
    case 0x49: /* OINST_DoBoat */
        if (B19_129c(0x74, y)) return OP_EXIT_END;
        B19_12d8(0x0b, CPU_SPRITEDEF_BOAT);
        return (uint8_t)(OSO + 2);
    case 0x4A: { /* OINST_DoTrain */
        OSO = y;
        Z(is_tank) = 0xf0;
        Z(map_area) = 0x3f;
        uint8_t *om = &g_wram[RAM_object_memory - 0x6000];
        om[0x40] = 0;
        om[0x60] = 0;
        MakeTrainObject(0x0d, 0);
        MakeTrainObject(0x0e, 0x20);
        om[OBJM_UNK2 + 1] = (uint8_t)(CURR_ITEM - 0x8f);
        om[OBJM_UNK2 + 2] = 0;
        om[OBJM_UNK1 + 2] = 0;
        GetItemDataPointer(); /* B19_1bd4: the item holds the destination */
        obj_do_teleport(2);
        B19_0b41();
        B30_0daf(0x10);
        return (uint8_t)(OSO + 1);
    }
    case 0x4B: /* OINST_DoElevator */
        if (B19_129c(0xf2, y)) return OP_EXIT_END;
        B19_12de(0x0f);
        return (uint8_t)(OSO + 2);
    case 0x4C: { /* OINST_DismountVehicle */
        y++;
        OSO = y;
        Z(fade_flag) = od(y) | 0x80;
        Z(is_tank) = 0;
        B30_0daf(0);
        const uint16_t op_ = ZW(object_pointer);
        InitPartyObjects();
        ZW_SET(object_pointer, op_);
        return (uint8_t)(OSO + 1);
    }
    case 0x4D: /* OINST_EndPlane */
        g_wram[RAM_object_memory - 0x6000 + OBJM_UNK1 + 2] = 0xf8;
        return (uint8_t)(y + 1);
    case 0x4E: OSO = y; TeleportParty(); return (uint8_t)(OSO + 1); /* OINST_TeleportUpdate */
    case 0x4F: { /* OINST_JMP_HasMoved */
        OSO = y;
        const int same = (od(0) & 0xc0) == OBJ_RD(4) && od(1) == OBJ_RD(5) &&
                         (od(2) & 0xc0) == OBJ_RD(6) && od(3) == OBJ_RD(7);
        return same ? (uint8_t)(OSO + 2) : JMP(OSO);
    }
    case 0x50: case 0x60: { /* OINST_JMP_CharaHPNotFull / PPNotFull */
        B19_15c2(y);
        const uint8_t cur = op == 0x50 ? 0x14 : 0x16, max = op == 0x50 ? 3 : 5;
        c = 1;
        (void)sbc8(ind_rd(RAM_UNK_60, cur), ind_rd(RAM_UNK_60, max), &c);
        (void)sbc8(ind_rd(RAM_UNK_60, (uint8_t)(cur + 1)), ind_rd(RAM_UNK_60, (uint8_t)(max + 1)), &c);
        return JumpCS(c, OSO);
    }
    case 0x51: case 0x61: { /* OINST_RecoverHP / RecoverPP */
        y++;
        B19_15c2(y);
        const uint8_t cur = op == 0x51 ? 0x14 : 0x16, max = op == 0x51 ? 3 : 5;
        uint32_t v = (uint32_t)od(OSO) + ind_rd(RAM_UNK_60, cur) + ((uint32_t)ind_rd(RAM_UNK_60, (uint8_t)(cur + 1)) << 8);
        const uint32_t m = ind_rd(RAM_UNK_60, max) | ((uint32_t)ind_rd(RAM_UNK_60, (uint8_t)(max + 1)) << 8);
        if (v > m) v = m;
        ind_wr(RAM_UNK_60, cur, (uint8_t)v);
        ind_wr(RAM_UNK_60, (uint8_t)(cur + 1), (uint8_t)(v >> 8));
        return (uint8_t)(OSO + 1);
    }
    case 0x52: /* OINST_JMP_CharaHasStatus */
        y++;
        B19_15c2(y);
        a = (uint8_t)(ind_rd(RAM_UNK_60, 1) & od(OSO));
        return JumpNE(a == 0, OSO);
    case 0x53: { /* OINST_CharaHealStatusExcept */
        y++;
        B19_15c2(y);
        const uint8_t keep = od(OSO);
        const uint8_t old = ind_rd(RAM_UNK_60, 1);
        ind_wr(RAM_UNK_60, 1, keep & old);
        if (!(keep & 0x80)) {
            MaxCurrCharaHP();
            if (old & 0x80) ReconfigurePartyRoutine();
        }
        return (uint8_t)(OSO + 1);
    }
    case 0x54: /* OINST_JMP_CharaLvLessThan */
        /* Bug fix: the Magicant guitarist compared the level of whoever was
         * loaded last (after a menu, maybe Ana or Lloyd) instead of Ninten's,
         * so his song could come early or late. MOTHER Restored loads
         * Ninten first. */
        if (mod_on(MOD_RESTORED_FIXES) && ZW(object_data) == CPU_OBJ_MAGICANT_GUITARIST &&
            g_ram[RAM_current_banks + BANK_PRG8000] == BANK_OBJ_MAGICANT_GUITARIST) {
            CURR_PLR = 1;
            B19_1b6f();
        }
        y++;
        B19_15c2(y);
        return JumpCS(ind_rd(RAM_UNK_60, 0x10) >= od(OSO), OSO);
    case 0x55: /* OINST_Sleep */
        OSO = y;
        WaitXFrames_Min1(60);
        OT0_DefaultTransition();
        B19_1561();
        B19_1c0a();
        PS = 0x55;
        B31_0e30();
        return (uint8_t)(OSO + 1);
    case 0x56: OSO = y; Game_Begin(); return (uint8_t)(OSO + 1); /* OINST_Save */
    case 0x57: { /* OINST_GetCharaNextLv */
        OSO = y;
        LoadCurrPlayerPtr();
        B30_1b40(ind_rd(RAM_UNK_60, 0x10));
        LoadCurrPlayerPtr();
        const uint16_t need = (uint16_t)(ZW(UNK_64) - (ind_rd(RAM_UNK_60, 0x11) | (ind_rd(RAM_UNK_60, 0x12) << 8)));
        g_ram[ZP_input_word] = (uint8_t)need;
        g_ram[ZP_input_word + 1] = (uint8_t)(need >> 8);
        B19_0b41();
        for (int x = 3; x >= 0; x--) W(save_coordinates + x) = W(xpos_music + x);
        W(dad_money) = W(dad_money + 1) = W(dad_money + 2) = 0;
        return (uint8_t)(OSO + 1);
    }
    case 0x58: /* OINST_LoadWallet */
        g_ram[ZP_input_word] = W(wallet_money);
        g_ram[ZP_input_word + 1] = W(wallet_money + 1);
        return (uint8_t)(y + 1);
    case 0x59: /* OINST_GiveStatusToChara */
        y++;
        B19_15c2(y);
        ind_wr(RAM_UNK_60, 1, ind_rd(RAM_UNK_60, 1) | od(OSO));
        return (uint8_t)(OSO + 1);
    case 0x5A: /* OINST_PlayTrack */
        y++;
        PlayMusic(od(y));
        W(xpos_music) = (uint8_t)((W(xpos_music) & 0xc0) | od(y));
        return (uint8_t)(y + 1);
    case 0x5B: y++; g_ram[RAM_soundqueue_noise] = od(y); return (uint8_t)(y + 1);
    case 0x5C: y++; g_ram[RAM_soundqueue_pulseg0] = od(y); return (uint8_t)(y + 1);
    case 0x5D: y++; g_ram[RAM_soundqueue_triangle] = od(y); return (uint8_t)(y + 1);
    case 0x5F: /* OINST_TeachTeleport */
        WRAMB(CPU_party_data + 0x30) |= 0x20;
        WRAMB(CPU_party_data + 0x70) |= 0x20;
        return (uint8_t)(y + 1);
    case 0x62: { /* OINST_RemoveWeapon */
        OSO = y;
        LoadCurrPlayerPtr();
        a = ind_rd(RAM_UNK_60, 0x28);
        if (!a) return JMP(OSO);
        WRAMB(RAM_confiscated_weapon) = a;
        g_ram[0x62] = 0x28;
        EquipItemStart_confiscated();
        B19_0b41();
        return (uint8_t)(OSO + 2);
    }
    case 0x63: /* OINST_LoadConfiscatedWeapon */
        a = WRAMB(RAM_confiscated_weapon);
        if (!a) return JMP(y);
        CURR_ITEM = a;
        OSO = y;
        LOAD_ITEM_PRICE();
        B19_1b8c();
        return (uint8_t)(OSO + 2);
    case 0x64: OSO = y; temp_upper(OINST_DoLiveHouse_impl); return (uint8_t)(OSO + 1);
    case 0x65: /* OINST_JMP_NotHas8Melodies */
        if (VER_JP) {
            /* MOTHER: no jump. With seven melodies, set the eighth, put
             * the save point at the Mt. Itoi cabin and warp to the door
             * at B30_196f+8 (GAME_OVER_looper, y = $b). */
            if (WRAMB(RAM_learned_melodies) != 0x7f) return (uint8_t)(y + 1);
            OSO = y;
            for (int x = 3; x >= 0; x--) W(save_coordinates + x) = fixed_rd((uint16_t)(CPU_MtItoiCabinCoords + x));
            WRAMB(RAM_learned_melodies) = 0xff;
            GAME_OVER_looper(0x0b);
            Z(fade_type) = 2;
            return (uint8_t)(OSO + 1);
        }
        if (WRAMB(RAM_learned_melodies) != 0xff) return JMP(y);
        for (int x = 3; x >= 0; x--) W(save_coordinates + x) = fixed_rd((uint16_t)(CPU_MtItoiCabinCoords + x));
        return (uint8_t)(y + 2);
    case 0x66: { /* OINST_RegisterName */
        PS = 0x66;
        OSO = y;
        const uint8_t sx = Z(ntbl_x), sy = Z(ntbl_y);
        B19_19e4();
        Z(ntbl_y) = sy;
        Z(ntbl_x) = sx;
        return (uint8_t)(OSO + 1);
    }
    case 0x67: PpuSync(); DarkenPalette(); return (uint8_t)(y + 1);
    case 0x68: B19_1d3b(); RestoreAndUpdatePalette(); return (uint8_t)(y + 1);
    case 0x69: /* OINST_ScreenShake (EVE's explosion) */
        for (int x = 16; x; x--) {
            input_rumble(0.4f, 50); /* port option: the one shake with no sound */
            DoHorizontalShake();
        }
        return (uint8_t)(y + 1);
    case 0x6A: OSO = y; temp_upper(OINST_DoTombstone_impl); B19_0b41(); return (uint8_t)(OSO + 1);
    case 0x6B: OSO = y; B19_0b41(); return (uint8_t)(OSO + 1);
    default:
        fprintf(stderr, "[port] script opcode %02X not handled\n", op);
        return OP_EXIT_END;
    }
}

int B19_1763_who(void) { return B19_1763(); }

/* Debug: M1_TEXTSWEEP=from-to (hex message numbers) prints those messages
 * one after another in the map's dialogue, on the first step (with
 * M1_TEXTCHECK=1, the rows that go past the box are logged). */
void text_sweep(void) {
    const char *e = getenv("M1_TEXTSWEEP");
    if (!e) return;
    unsigned from = 1, to = 0x6a0;
    sscanf(e, "%x-%x", &from, &to);
    for (unsigned id = from; id <= to; id++) {
        const unsigned o = (unsigned)CPU_MSG_pointerList - 0x8000u + id * 3u;
        if (!prg8(BANK_MSG_pointerList, 0x8000u + o) && !prg8(BANK_MSG_pointerList, 0x8001u + o) &&
            !prg8(BANK_MSG_pointerList, 0x8002u + o)) continue;
        g_text_msg = id;
        fprintf(stderr, "[sweep] %04X\n", id);
        Z(tilepack_ptr) = (uint8_t)id;
        Z(text_id) = (uint8_t)(id >> 8);
        if (RT_ON()) { RT_ZP(0xfb) = Z(tilepack_ptr); RT_ZP(0xfa) = Z(text_id); }
        O_PrintText();
        FinishedTextboxRoutine();
    }
    fprintf(stderr, "[sweep] done\n");
}

/* Debug: M1_OBJRUN=bank:address (hex; an object's BANK_ and CPU_ symbols)
 * runs that object's script as when talked to (from just after its
 * sprite), on the first step: shops, nurses, hotels without going there. */
void obj_run(void) {
    const char *e = getenv("M1_OBJRUN");
    if (!e) return;
    unsigned bank = 0, addr = 0;
    if (sscanf(e, "%x:%x", &bank, &addr) != 2) return;
    uint8_t area = 0;
    for (int a = 1; a < 64; a++) {
        uint8_t b;
        uint16_t p[0x28];
        map_area_objects((uint8_t)a, &b, p);
        if (b == bank) { area = (uint8_t)a; break; }
    }
    ZW_SET(object_pointer, RAM_object_memory + 0x80);
    OBJ_WR(OBJM_AREA, area);
    OBJ_WR(OBJM_DATA_PTR, (uint8_t)addr);
    OBJ_WR(OBJM_DATA_PTR + 1, (uint8_t)(addr >> 8));
    GetObjectDataAndBank();
    fprintf(stderr, "[objrun] bank %02X area %02X\n", bank, area);
    Z(UNK_34) = 0x0a; /* TALK */
    if (getenv("M1_OBJRUN_TALK")) TalkButtonDebug(1); /* as the Talk button */
    B19_0b19(6);
    TalkButtonDebug(0);
    OINST_END();
    CLEAR_TEXTBOXES_ROUTINE();
    fprintf(stderr, "[objrun] done\n");
}
