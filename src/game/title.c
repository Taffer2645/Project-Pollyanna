/* Boot, title screen, file select and naming (constant.asm Reset_Vector /
 * PostInit, title.asm intro .. Title_Screen and NS_NamingSequence,
 * antipiracy.asm TITLE_ANTI_PIRACY / LoadNamingScreen1, and the naming
 * screen code the game copies into WRAM, naming_screen.asm).
 *
 * The naming screen's code and data live in ROM and CHR and are copied to
 * $6000 at run time; the port copies the same bytes (its data tables are
 * read from WRAM like the original) and runs the code as C. */
#include "rom/rom.h"
#include "game/port.h"
#include "platform/config.h"
#include "gfx/render.h"
#include "game/ui_layer.h"
#include "game/field.h"
#include "game/text.h"
#include "game/menu.h"
#include "game/overworld.h"
#include "game/battle.h"
#include "game/sounds.h"
#include "game/alu.h"
#include "game/title.h"
#include "gfx/options_menu.h"
#include "mods/mods.h"
#include "game/game.h"
#include "audio/apu.h"
#include <stdio.h>
#include <string.h>

#define Q(i)  g_ram[RAM_nmi_queue + (uint8_t)(i)]
#define WRAMB(a) g_wram[(a) - 0x6000]
#define NAME(i) g_ram[0x580 + (uint8_t)(i)]  /* CurrentName (UNK_580) */
#define NAME_LEN g_ram[0x56]                   /* NameLength (UNK_50+6) */
#define LETTER   g_ram[0x55]                   /* CurrentLetterIndex (UNK_50+5) */
#define PAD_A 0x80
#define PAD_B 0x40
#define PAD_START 0x10
#define NEWLINE 0x01
/* The game's character map (us/fontmap.asm). */
#define CH_SPACE TILE_SPACE
/* The blank letter of a name: '?', or '.' with MOTHER Restored's
 * translation, whose naming screen data also sits elsewhere in WRAM. */
#define CH_QMARK (VER_JP ? 0xc2 : RT_ON() ? 0xa5 : 0xa2) /* jp/fontmap.asm: '?' $C2 */
#define NS_ADDR(us, rt) (RT_ON() ? (rt) : (us))
#define NAME_CHARACTERS NS_ADDR(CPU_NameCharacters, 0x63f0)

static void BANKSET_H13(void) { BANK_SWAP(0x13, BANK_PRGA000); }
static void BANKSET_H14(void) { BANK_SWAP(0x14, BANK_PRG8000); }

/* BankswitchCHRFromTable: CHR pages from a 6-byte table (0 = keep). */
void BankswitchCHRFromTable(uint16_t addr) {
    ZW_SET(UNK_60, addr);
    for (int i = 5; i >= 0; i--) {
        const uint8_t page = cpu_read((uint16_t)(addr + i));
        if (page) BANK_SWAP(page, (uint8_t)i);
    }
}

/* fill_nmi_with_pointer_data: copy a 32-byte NMI command list. */
static void fill_nmi_with_pointer_data(uint16_t addr) {
    PpuSync();
    ZW_SET(UNK_60, addr);
    for (int y = 0x1f; y >= 0; y--) Q(y) = cpu_read((uint16_t)(addr + y));
    Z(new_animation_timer) = 0x80;
    Z(nmi_data_offset) = 0;
}

static void ErrBuzzer(void) {
    for (uint8_t x = 15; x; x--) {
        g_ram[RAM_soundqueue_pulseg0] = PulseG0_MenuBloop;
        WaitXFrames(2);
    }
}

/* ------------------------------------------------------------------ */
/* Title screen                                                        */

static void load_tilemap_into_queue(uint16_t addr) {
    ZW_SET(tilepack_ptr, addr);
    uint8_t a;
    do {
        a = DrawTilepack();
        Z(ntbl_y)--;
    } while (a);
    B31_0e30();
}

/* Wait x frames (0 = 256) or until Start is held. */
static void AdvanceIfPressStart(uint8_t x) {
    do {
        WaitNMI();
        if (Z(pad1_hold) & PAD_START) return;
    } while (--x);
}

static void DoIntroTransition(uint16_t tiles) {
    load_tilemap_into_queue(tiles);
    AdvanceIfPressStart(255);
    AdvanceIfPressStart(64);
    OT0_DefaultTransition();
    AdvanceIfPressStart(VER_JP ? 80 : 64); /* fade wait */
    ClearTilemaps();
}

/* The copyright line and its CHR are checked against the ROM's copies. */
static int checkppu(uint8_t a, uint8_t x) {
    Q(3) = (uint8_t)(a << 4);
    Q(2) = (uint8_t)(a >> 4);
    for (;;) {
        Z(nmi_data_offset) = 0;
        Z(new_animation_timer) = 0x80;
        PpuSync();
        for (uint8_t y = 0; y < 0x10; y++)
            if (Q(4 + y) != ind_rd(RAM_UNK_60, y)) return 1;
        ZW_SET(UNK_60, ZW(UNK_60) + 0x10);
        if (!--x) return 0;
        int c = 0;
        Q(3) = adc8(Q(3), 0x10, &c);
        Q(2) = adc8(Q(2), 0, &c);
        if (c) return Q(2) != 0;
    }
}

static void TITLE_ANTI_PIRACY(void) {
    int ok = 0;
    if (!Z(scroll_y) && !Z(scroll_x) && Z(ram_PPUCTRL) == 0x88) {
        PpuSync();
        Q(0) = 9; /* PPU_READ */
        Q(1) = 0x12;
        Q(2) = 0x23;
        Q(3) = 0x07;
        Q(0x16) = 0;
        Z(nmi_data_offset) = 0;
        Z(new_animation_timer) = 0x80;
        PpuSync();
        ok = 1;
        for (uint8_t x = 0; x < 18; x++)
            if (Q(4 + x) != cpu_read((uint16_t)(CPU_nmi_check_1 + x))) { ok = 0; break; }
        if (ok) {
            Q(1) = 0x10;
            Q(0x14) = 0;
            ZW_SET(UNK_60, CPU_nmi_check_2);
            ok = !checkppu(0x43, 5) && !checkppu(0x69, 8) && !checkppu(0x53, 5);
        }
    }
    /* A mod may change the checked screen: MOTHER Restored does and
     * disarms the check (TITLE_ANTI_PIRACY_fail stores 0; its translation
     * uses $06 for the battle word wrap), so any mod disarms it. */
    if (!ok && mods_active()) {
        g_ram[RAM_UNK_6] = 0;
    } else if (!ok) {
        fprintf(stderr, "[title] copyright check failed (the original flags piracy)\n");
        g_ram[RAM_UNK_6] = 0xe5;
    }
}

static void Title_Screen(void) {
    /* The intro credits count as the title for the port: Settings there
     * shows the title's rows (no Setup rows, no game yet). */
    g_main_menu = 1;
    ClearSprites();
    ClearTilemaps();
    Z(ram_PPUCTRL) &= 0xfc;
    Z(scroll_x) = 0;
    Z(scroll_y) = 0;
    BankswitchCHRFromTable(CPU_Title_CHR_Old);
    ZW_SET(UNK_60, CPU_Title_Palette_Old);
    LoadPaletteFrom();
    OT0_DefaultTransition();
    if (g_ram[RAM_current_music] != 0x16) g_ram[RAM_soundqueue_track] = 0x16; /* mother_earth */
    /* Widescreen: the red lines under "produced by" and "presents" run
     * off the picture's edge; they carry on to the window's. */
    g_scene_fill = 1;
    g_scene_fill_always = 1;
    fill_nmi_with_pointer_data(CPU_nmi_fill_map_with_palette_2);
    DoIntroTransition(CPU_produced_by_tiles);
    fill_nmi_with_pointer_data(CPU_nmi_fill_map_with_palette_2);
    DoIntroTransition(CPU_presented_by_tiles);
    g_scene_fill = 0;
    g_scene_fill_always = 0;
    /* MOTHER Restored: the original MOTHER title (an extra fill, the intro's
     * CHR banks kept, its tilemap 8 bytes earlier, the Earth moved). */
    const int restored = mod_on(MOD_RESTORED_GRAPHICS);
    if (VER_JP) {
        /* MOTHER: the title keeps the intro's CHR; B20_1EB5 sets its colours. */
        fill_nmi_with_pointer_data(CPU_B20_1EB5);
    } else {
        if (restored) fill_nmi_with_pointer_data(0x9eb5);
        ZW_SET(UNK_60, CPU_Title_Palette);
        LoadPaletteFrom();
        OT0_DefaultTransition();
        if (!restored) BankswitchCHRFromTable(CPU_Title_CHR);
    }
    load_tilemap_into_queue(restored ? 0x9f10 : CPU_title_screen_tiles);
    g_main_menu = 1; /* SELECT opens the port's options here */

    /* The spinning Earth (sprite object 28). */
    const uint8_t e = 28 * 8;
    Z(UNK_60) = 0;
    SPR_OBJ(e, 0) = 16;
    SPR_OBJ(e, 1) = 0;
    SPR_OBJ(e, 4) = 0;
    SPR_OBJ(e, 5) = 0;
    SPR_OBJ(e, 2) = restored || VER_JP ? 0x50 : 88;
    SPR_OBJ(e, 3) = restored || VER_JP ? 0x4f : 87;
    Z(pad1_forced) = 0;
    for (;;) {
        int c = 0;
        SPR_OBJ(e, 6) = adc8(Z(UNK_60), (uint8_t)CPU_SPRITEDEF_EARTH, &c);
        SPR_OBJ(e, 7) = adc8(0, (uint8_t)(CPU_SPRITEDEF_EARTH >> 8), &c);
        Z(new_animation_timer) = 10;
        uint8_t a = (uint8_t)(Z(UNK_60) + 4);
        if (a == 0x1c) a = 0;
        Z(UNK_60) = a;
        for (;;) {
            if (Z(pad1_forced) & PAD_START) goto escape;
            if (!(Z(new_animation_timer) | Z(current_animation_timer))) break;
            sched_wait_frame();
        }
    }
escape:
    Z(pad1_forced) = 0;
    OT0_DefaultTransition();
    /* MOTHER (Japan) has no anti-piracy check (VER_JP: jmp). */
    if (g_rom.region == ROM_REGION_JP) return;
    /* TempUpperBankswitch to the anti-piracy bank. */
    const uint8_t save = g_ram[RAM_current_banks + BANK_PRGA000];
    BANK_SWAP(BANK_TITLE_ANTI_PIRACY, BANK_PRGA000);
    TITLE_ANTI_PIRACY();
    BANK_SWAP(save, BANK_PRGA000);
}

/* ------------------------------------------------------------------ */
/* Copying the naming screen into WRAM                                 */

/* LoadNamingScreen2 / B30_0e08: $800 bytes of CHR page y to x:a, read
 * through the PPU in $40-byte pieces. */
void B30_0e08(uint16_t dst, uint8_t page) {
    ZW_SET(UNK_60, dst);
    PpuSync();
    BANK_SWAP(page, BANK_CHR0800);
    Q(0) = 9; /* PPU_READ */
    Q(1) = 0x40;
    Q(2) = 0x18;
    Q(3) = 0x00;
    Q(4 + 64) = 0;
    for (uint8_t x = 32; x; x--) {
        Z(nmi_data_offset) = 0;
        Z(new_animation_timer) = 0x80;
        PpuSync();
        for (uint8_t y = 0; y < 0x40; y++) ind_wr(RAM_UNK_60, y, Q(4 + y));
        ZW_SET(UNK_60, ZW(UNK_60) + 0x40);
        int c = 0;
        Q(3) = adc8(Q(3), 0x40, &c);
        Q(2) = adc8(Q(2), 0, &c);
    }
}

void LoadNamingScreen2(void) { B30_0e08(0x6c00 /* __NAMING_SCREEN_2_RUN__ */, 0x5e); }

/* LoadNamingScreen1: $800 bytes from $B800 (anti-piracy bank) to $6000. */
static void LoadNamingScreen1(void) {
    const uint8_t save = g_ram[RAM_current_banks + BANK_PRGA000];
    BANK_SWAP(BANK_LoadNamingScreen1, BANK_PRGA000);
    ZW_SET(UNK_60, 0xb800);
    ZW_SET(UNK_64, 0x6000);
    for (int i = 0; i < 0x800; i++) cpu_write((uint16_t)(0x6000 + i), cpu_read((uint16_t)(0xb800 + i)));
    Z1(UNK_60) = (uint8_t)(Z1(UNK_60) + 8);
    Z1(UNK_64) = (uint8_t)(Z1(UNK_64) + 8);
    BANK_SWAP(save, BANK_PRGA000);
}

/* ------------------------------------------------------------------ */
/* Save slots (overworld.asm B19_1e88 .. B19_1ed3)                     */

static void B19_1eca(void) { ZW_SET(UNK_64, CPU_starting_sram); }

static void B19_1ebb(uint8_t a) {
    a &= 7;
    Z(UNK_68) = 0;
    Z1(UNK_68) = (uint8_t)(a * 3 + 0x77);
    B19_1eca();
}

/* temp_word = 16-bit sum of the current save's words (0 when valid). */
static void B19_1ed3(void) {
    B19_1eca();
    uint16_t sum = 0;
    for (int i = 0; i < 0x300; i += 2) sum = (uint16_t)(sum + cpu_read16((uint16_t)(CPU_starting_sram + i)));
    ZW_SET(temp_word, sum);
    B19_1eca();
}

/* Load slot a into the current save. Returns Z: the slot is valid. */
static int B19_1e88(uint8_t a) {
    B19_1ebb(a);
    for (int i = 0; i < 0x300; i++)
        cpu_write((uint16_t)(CPU_starting_sram + i), cpu_read((uint16_t)(ZW(UNK_68) + i)));
    B19_1ed3();
    if ((W(save_slot) & 0xf0) != 0xb0) return 0;
    if (W(save_slot_state) != 0xe9) return 0;
    return ZW(temp_word) == 0;
}

/* SetupFreshSaveData: the new-game save from bank $18, flags cleared. */
static void SetupFreshSaveData(uint8_t a) {
    ZW_SET(object_pointer, RAM_save_file_current);
    ZW_SET(object_data, 0xc000 - 0x200);
    for (int i = 0; i < 0x200; i++)
        cpu_write((uint16_t)(RAM_save_file_current + i), cpu_read((uint16_t)(0xbe00 + i)));
    for (int i = 0; i < 0x100; i++) cpu_write((uint16_t)(RAM_save_file_current + 0x200 + i), 0);
    W(save_slot) |= a;
}

/* ------------------------------------------------------------------ */
/* File select                                                         */

static void ns_load_ui_element(uint8_t x) {
    ZW_SET(tilepack_ptr, cpu_read16((uint16_t)(CPU_NS_UiPointers + x)));
}
static void ns_load_choicer(uint8_t x) {
    ZW_SET(UNK_80, cpu_read16((uint16_t)(CPU_NS_ChoicerPointers + x)));
}
static void B20_150e(void) {
    PRINT_CURR_CHOICER();
    B31_10b0(VER_JP ? 0xc5 : 0xff);
}
static void B20_150b(uint8_t x) { ns_load_choicer(x); B20_150e(); }
static void B20_1505(uint8_t x) { ns_load_ui_element(x); WriteTilesIn74(); }

/* rts_1: a slot's options (Continue/Copy/Erase or Start up) at $584. */
static void rts_1(uint8_t a, uint8_t x) {
    const uint8_t y = a ? 4 : 0;
    for (int i = 0; i < 4; i++) g_ram[0x584 + (uint8_t)(x + i)] = cpu_read((uint16_t)(CPU_B25_1a22 + y + i));
    /* VER_JP: a used slot also shows the message speed (slow from 50,
     * normal from 10, else quick), printed by the slot's print_string. */
    if (VER_JP && !y) {
        const uint8_t sp = W(battle_message_speed);
        const uint16_t t = sp >= 50 ? CPU_NS_SpeedSlow : sp >= 10 ? CPU_NS_SpeedNormal : CPU_NS_SpeedQuick;
        g_ram[0x581] = (uint8_t)t;
        g_ram[0x582] = (uint8_t)(t >> 8);
        g_ram[0x580] = 4;
    }
}

/* ns_save_speedchanger (VER_JP): the next message speed, 5 / 30 / 70. */
static void ns_save_speedchanger(void) {
    uint8_t a = (uint8_t)((uint8_t)(W(battle_message_speed) + 10) << 1);
    if (a >= 100) a = 5;
    W(battle_message_speed) = a;
}

static void rts_4(void) {
    Z(UNK_D6) = 0xff;
    Z(ntbl_x) = 6;
    Z(ntbl_y) = 5;
}

/* Draw the three slots. */
static void B20_14d7(void) {
    uint8_t a = 0;
    do {
        Z1(UNK_36) = a;
        a = B19_1e88((uint8_t)(a >> 2)) ? 0 : 4;
        Z(UNK_36) = a;
        rts_1(a, Z1(UNK_36));
        B20_1505((uint8_t)((Z(UNK_36) >> 1) + Z1(UNK_36)));
        a = (uint8_t)(Z1(UNK_36) + 4);
    } while (a < 12);
    ns_load_choicer(12);
    rts_4();
}

/* B20_14c0: for a used slot, ask "will vanish. OK?". Returns 1 (carry)
 * when the slot is empty; otherwise 0 with *yes. */
static int B20_14c0(uint8_t slot, int *yes) {
    if (!B19_1e88(slot)) return 1;
    ns_load_ui_element(0x0e);
    WriteTilesIn74();
    B20_150b(0x0e);
    *yes = Z(menucursor_pos) == 0;
    return 0;
}

/* Erase */
static void B20_1472(uint8_t slot) {
    int yes = 0;
    if (!B20_14c0(slot, &yes) && yes) {
        B19_1ebb(W(save_slot));
        ind_wr(RAM_UNK_68, 3, 0);
        game_sram_written();
    }
}

/* Copy */
static void B20_148c(uint8_t slot) {
    Z(UNK_36) = slot;
    B20_1505(0x10);
    B20_150b((uint8_t)(((Z(UNK_36) << 1) | 1) << 1));
    if (Z1(menucursor_pos) & 0x40) return;
    Z(UNK_37) = Z(menucursor_pos);
    int yes = 0;
    if (!B20_14c0(Z(UNK_37), &yes) && !yes) return;
    B19_1e88(Z(UNK_36));
    W(save_slot) = (uint8_t)(Z(UNK_37) | 0xb0);
    Game_Begin();
}

/* ------------------------------------------------------------------ */
/* Naming                                                              */

static void NS_LoadTiles(uint16_t addr) {
    ZW_SET(tilepack_ptr, addr);
    WriteTilesIn74();
}

static void NS_LoadQuestionBox(void) { NS_LoadTiles(CPU_NS_QuestionBox); }

/* B20_1d50: dark transition and a clean screen. */
static void B20_1d50(void) {
    OT0_DefaultTransition();
    ClearSprites();
    ClearTilemaps();
    fill_nmi_with_pointer_data(CPU_B25_0afd);
}

static void NS_AddCharacterToOam(uint8_t y) {
    SPR_OBJ(y, 0) = 4;
    SPR_OBJ(y, 1) = Z(UNK_64);
    SPR_OBJ(y, 2) = Z(UNK_62);
    SPR_OBJ(y, 3) = Z1(UNK_62);
    SPR_OBJ(y, 4) = 0;
    SPR_OBJ(y, 5) = 0;
    SPR_OBJ(y, 6) = Z(UNK_60);
    SPR_OBJ(y, 7) = Z1(UNK_60);
    Z(new_animation_timer) = 1;
}

static void NS_DisplayCharacter(uint8_t y) {
    PpuSync();
    NS_AddCharacterToOam(y);
}

/* The question pointer is in ptr_chara ($5C): sprite, question, name. */
static uint16_t mqa(uint8_t y) {
    const uint16_t v = cpu_read16((uint16_t)(ZW(UNK_50 + 0xc) + y));
    ZW_SET(UNK_60, v);
    return v;
}

static void B20_1c04(void) {
    Z(tilepack_ptr) = Z(UNK_60);
    Z1(tilepack_ptr) = Z1(UNK_60);
    Z(ntbl_x) = 9;
    Z(ntbl_y) = 3;
    while (DrawTilepackClear()) {}
}

static void B20_1bf7(void) {
    NS_LoadQuestionBox();
    WaitXFrames(8);
    mqa(2);
    B20_1c04();
}

static void B25_1ab5(void) {
    ZW_SET(UNK_64, ZW(UNK_64) + 16);
    Z1(UNK_62) = (uint8_t)(Z1(UNK_62) + 2);
}

/* "Don't Care" (port feature, from EarthBound's naming screen): a choice
 * under the letters that fills in a name; picked again, the next one.
 * Each name list is the official one, then the port's own choices
 * (names that fit six letters; tough-guy nicknames for Teddy, the
 * Blah-Blah Gang's leader; dishes for the favourite food). NameCharacters'
 * last two rows hold
 * the choices (naming_screen.asm: Back $A1 and End $A2, Previous $A3
 * under them; MOTHER Restored's table has them too, End as "OK" a column
 * further right). They are laid out two by two, with Don't Care ($A4,
 * which no letter uses) added, in the letter box's 17 columns (8-24):
 *   *Back *Don't Care
 *   *Previous *End */
#define DONT_CARE 0xa4
static int s_ns_q;              /* the question being asked (0-4) */
static unsigned s_dont_care[5]; /* how many times Don't Care was picked */
static int s_dont_care_on;      /* the layout was recognised and set up */
static uint8_t s_apostrophe = 0xa7;

/* The game's font codes (fontmap.asm), checked against the letter table
 * in dont_care_setup. */
static uint8_t ns_code(char c) {
    if (c >= 'A' && c <= 'Z') return (uint8_t)(0xc1 + (c - 'A'));
    if (c >= 'a' && c <= 'z') return (uint8_t)(0xe1 + (c - 'a'));
    if (c == '*') return 0xc0; /* the diamond */
    if (c == '\'') return s_apostrophe;
    return CH_SPACE;
}

/* A line of text at x, y, through the game's own drawing (the name
 * buffer at $0580, as NS_LoadCursor draws the name, kept around it). */
static void ns_draw_line(uint8_t x, uint8_t y, const char *s) {
    uint8_t keep[32];
    memcpy(keep, &g_ram[0x580], sizeof(keep));
    int n = 0;
    for (; s[n] && n < 31; n++) g_ram[0x580 + n] = ns_code(s[n]);
    g_ram[0x580 + n] = 0;
    const uint8_t sx = Z(ntbl_x), sy = Z(ntbl_y);
    Z(ntbl_x) = x;
    Z(ntbl_y) = y;
    ZW_SET(tilepack_ptr, 0x0580);
    DrawTilepackClear();
    Z(ntbl_x) = sx;
    Z(ntbl_y) = sy;
    memcpy(&g_ram[0x580], keep, sizeof(keep));
}

static int row_has(uint16_t row, uint8_t v) {
    for (int i = 0; i < 16; i++) if (cpu_read((uint16_t)(row + i)) == v) return 1;
    return 0;
}

static void dont_care_setup(void) {
    s_dont_care_on = 0;
    if (!g_config.dont_care || VER_JP) return; /* Settings > Gameplay; English names only */
    const uint16_t t = NAME_CHARACTERS, r4 = (uint16_t)(t + 64), r5 = (uint16_t)(t + 80);
    /* The letters as fontmap.asm codes them ('A' and 'a' first in their
     * rows), and the choices where the game keeps them. */
    if (cpu_read(t) != 0xc1 || cpu_read((uint16_t)(t + 32)) != 0xe1) return;
    /* (End already in the lower row: set up before, the screen redrawn.) */
    if (!row_has(r4, 0xa1) || !row_has(r5, 0xa3) || !(row_has(r4, 0xa2) || row_has(r5, 0xa2))) return;
    s_apostrophe = cpu_read((uint16_t)(t + 16 + 14)); /* "VWXYZ.'" */
    for (int i = 0; i < 16; i++) { cpu_write((uint16_t)(r4 + i), 0); cpu_write((uint16_t)(r5 + i), 0); }
    cpu_write(r4, 0xa1);
    cpu_write((uint16_t)(r4 + 6), DONT_CARE);
    cpu_write(r5, 0xa3);
    cpu_write((uint16_t)(r5 + 10), 0xa2);
    /* The labels where letterSetup puts those cells (x 8 + column,
     * y 14 + 2 x row), over the game's two lines, 17 characters each. */
    ns_draw_line(8, 22, "*Back *Don't Care");
    ns_draw_line(8, 24, RT_ON() ? "*Previous *OK    " : "*Previous *End   ");
    s_dont_care_on = 1;
}

/* Fill the name with the next Don't Care name for this question (7 a
 * question, as EarthBound's DONT_CARE_NAMES). */
static void dont_care_pick(void) {
    static const char *const k_names[5][8] = {
        { "Ninten", "Kevin", "Danny", "Toby", "Max", "Owen", "Leo" },
        { "Ana", "Rosie", "Lucy", "Emma", "Nina", "Clara", "Mia" },
        { "Lloyd", "Milo", "Oscar", "Felix", "Simon", "Wes", "Hugo" },
        { "Teddy", "Butch", "Duke", "Rocco", "Spike", "Brick", "Ace" },
        { "Steak", "Pizza", "Curry", "Burger", "Tacos", "Ramen", "Pasta" },
    };
    const int q = s_ns_q < 0 ? 0 : s_ns_q > 4 ? 4 : s_ns_q;
    /* EarthBound starts the list again each time a name is asked for
     * (TEXT_INPUT_DIALOG): coming back to a name begins at its own. */
    static int s_last_q = -1;
    if (q != s_last_q) { s_dont_care[q] = 0; s_last_q = q; }
    int count = 0;
    while (count < 8 && k_names[q][count]) count++;
    const char *name = k_names[q][s_dont_care[q] % (unsigned)count];
    s_dont_care[q]++;
    int n = 0;
    for (; name[n] && n <= NAME_LEN; n++) NAME(n) = ns_code(name[n]);
    for (int i = n; i <= NAME_LEN; i++) NAME(i) = CH_QMARK;
    LETTER = (uint8_t)(n > NAME_LEN ? NAME_LEN : n);
}

static void B20_1B40(void) {
    ZW_SET(UNK_64, NAME_CHARACTERS);
    Z1(UNK_62) = 14;
    for (uint8_t x = 4; x; x--) {
        Z(UNK_62) = 8;
        Z(ntbl_x) = 8;
        Z(ntbl_y) = Z1(UNK_62);
        Z(tilepack_ptr) = Z(UNK_64);
        Z1(tilepack_ptr) = Z1(UNK_64);
        DrawTilepackClear();
        B25_1ab5();
    }
    NS_LoadTiles(CPU_NS_AlphabetOptions);
    dont_care_setup();
}

static void B20_1B2A(void) {
    B20_1d50();
    ResetScroll();
    NS_LoadTiles(CPU_NS_AlphabetBox);
    B20_1B40();
    NS_LoadQuestionBox();
    B31_0e30();
}

/* The name so far and the cursor under the next letter. */
static void NS_LoadCursor(void) {
    const uint8_t sx = Z(ntbl_x), sy = Z(ntbl_y);
    WaitNMI();
    int c = 1;
    uint8_t a = sbc8(0, NAME_LEN, &c);
    c = 1;
    a = ror8(a, &c);
    const uint8_t y = (uint8_t)(a + 15);
    g_ram[RAM_shadow_oam + 4] = 89;
    g_ram[RAM_shadow_oam + 7] = (uint8_t)((uint8_t)(y + LETTER) << 3);
    g_ram[RAM_shadow_oam + 5] = 1;
    g_ram[RAM_shadow_oam + 6] = 0;
    Z(ntbl_x) = y;
    Z(ntbl_y) = 10;
    ZW_SET(tilepack_ptr, 0x0580);
    DrawTilepackClear();
    Z(ntbl_y) = sy;
    Z(ntbl_x) = sx;
}

/* Name entry. Returns carry: "Previous" chosen. */
static int B20_1C1C(void) {
    enum { L_1C1C, L_1C1F, L_1C33, L_1C39 } at = L_1C1C;
    for (;;) {
        switch (at) {
        case L_1C1C:
            NS_LoadCursor();
            /* fallthrough */
        case L_1C1F:
            ZW_SET(UNK_80, CPU_letterSetup);
            ZW_SET(UNK_84, NAME_CHARACTERS);
            Z(UNK_D6) = 1;
            /* fallthrough */
        case L_1C33:
            B31_0f3f();
            break;
        case L_1C39:
            NS_LoadCursor();
            B31_0f7c();
            break;
        }
        /* B20_1C3f */
        const uint8_t m = Z1(menucursor_pos);
        int backspace = 0, check = 0;
        if (m & PAD_B) backspace = 1;
        else if (m & PAD_A) {
            const uint8_t ch = cpu_read((uint16_t)(NAME_CHARACTERS + Z(menucursor_pos)));
            if (ch == 0xa1) backspace = 1;       /* Back */
            else if (ch == 0xa2) check = 1;      /* End */
            else if (ch == 0xa3) return 1;       /* Previous */
            else if (ch == DONT_CARE && s_dont_care_on) { dont_care_pick(); at = L_1C39; continue; }
            else {
                const uint8_t x = LETTER;
                NAME(x) = ch;
                if (x != NAME_LEN) LETTER = (uint8_t)(x + 1);
                at = L_1C39;
                continue;
            }
        } else if (m & PAD_START) check = 1;
        else { at = L_1C33; continue; }

        if (backspace) {
            int x = LETTER;
            if (x != NAME_LEN || NAME(x) == CH_QMARK) {
                NAME(x) = CH_QMARK;
                x--;
                if (x >= 0) {
                    LETTER = (uint8_t)x;
                    NAME(x) = CH_QMARK;
                }
            } else {
                NAME(x) = CH_QMARK;
            }
            at = L_1C39;
            continue;
        }

        (void)check;
        /* NAME_CHECK: trim trailing blanks */
        int y = LETTER;
        for (; y >= 0; y--) {
            const uint8_t ch = NAME(y);
            if (ch == CH_QMARK) continue;
            if (ch != CH_SPACE) break;
            NAME(y) = CH_QMARK;
        }
        if (y != NAME_LEN) y++;
        LETTER = (uint8_t)y;
        if (!y) { at = L_1C1C; continue; }

        /* Names the game's own characters use are refused. */
        uint8_t x = 0;
        int refused = 0;
        for (;;) {
            uint8_t k = 0;
            for (;;) {
                const uint8_t e = cpu_read((uint16_t)(NS_ADDR(CPU_ExistEntries, 0x6379) + x));
                if (!e) goto accepted;
                if (e == NEWLINE) { refused = 1; goto checked; }
                x++;
                k++;
                if (e != NAME(k - 1)) break;
            }
            uint8_t e;
            do { e = cpu_read((uint16_t)(NS_ADDR(CPU_ExistEntries, 0x6379) + x)); x++; } while (e != NEWLINE);
        }
    checked:
        if (refused) {
            ErrBuzzer();
            NS_LoadQuestionBox();
            ZW_SET(UNK_60, NS_ADDR(CPU_ChangeName, 0x6367));
            B20_1c04();
            if (NAME(0) != CH_SPACE) {
                ZW_SET(tilepack_ptr, NS_ADDR(CPU_CharExists, 0x6302));
                Z(ntbl_x) = 8;
                Z(ntbl_y) = 14;
                while (DrawTilepackClear()) {}
            }
            WaitABPressed();
            B20_1B40();
            B20_1bf7();
            at = L_1C1C;
            continue;
        }
    accepted:
        Z(UNK_D6) = 0;
        return 0;
    }
}

/* One question. Returns carry: go back to the previous one. */
static int NS_LoadQuestion(uint16_t q) {
    g_ram[BZ_CHARA] = (uint8_t)q;
    g_ram[BZ_CHARA + 1] = (uint8_t)(q >> 8);
    if (mqa(0)) {
        Z(UNK_62) = 0x22;
        Z1(UNK_62) = 0xff;
        Z(UNK_64) = 0x80;
        NS_DisplayCharacter(0);
    }
    B20_1bf7();
    NS_LoadTiles(CPU_NS_NameEntry_Blankout);
    const uint16_t name = mqa(4);
    int y = NAME_LEN;
    Z(UNK_70) = 0;
    NAME(y + 1) = 0;
    LETTER = (uint8_t)y;
    for (; y >= 0; y--) {
        uint8_t ch = cpu_read((uint16_t)(name + y));
        if (!ch) {
            LETTER = (uint8_t)y;
            ch = CH_QMARK;
        }
        NAME(y) = ch;
    }
    if (B20_1C1C()) {
        ClearSprites();
        return 1;
    }
    const uint16_t dst = mqa(4);
    for (y = NAME_LEN; y >= 0; y--) {
        uint8_t ch = NAME(y);
        if (ch == CH_QMARK) ch = 0;
        cpu_write((uint16_t)(dst + y), ch);
    }
    ClearSprites();
    return 0;
}

static void NS_ShowRecap(void) {
    NS_LoadTiles(CPU_NS_Recap_Tiles);
    NS_LoadTiles(CPU_NS_Recap_Confirmation_Tiles);
    /* NS_PrepCharIcons */
    Z(UNK_62) = 0x50;
    Z1(UNK_62) = 8;
    Z(UNK_64) = 0;
    ZW_SET(UNK_60, CPU_SPRITEDEF_NINTEN + 16);
    uint8_t y = 0;
    do {
        NS_DisplayCharacter(y);
        /* B25_1a9b */
        ZW_SET(UNK_60, ZW(UNK_60) + 0x20);
        Z1(UNK_62) = (uint8_t)(Z1(UNK_62) + 0x18);
        y = (uint8_t)(y + 8);
    } while (y != 0x20);
}

static int NS_FinalChoicer(void) {
    ZW_SET(UNK_80, CPU_finalSetup);
    PRINT_CURR_CHOICER();
    return Z(menucursor_pos) != 0;
}

static void do_story_print(uint16_t text) {
    Z(UNK_70) = 0;
    ZW_SET(tilepack_ptr, text);
    do {
        PRINT_STRING();
        Z(ntbl_y)--;
    } while (Z(UNK_72));
    WaitABPressed();
    B20_1d50();
}

/* ------------------------------------------------------------------ */
/* MOTHER (Japan): its naming screen (title.asm / naming_screen.asm,     */
/* VER_JP). Five-letter names from a 10 x 25 kana grid, the name on row  */
/* 3 above it; no going back from the first question; then the message  */
/* speed.                                                                */

/* B25_1ab5_new: the next group of the kana grid (6 letters on). */
static void B25_1ab5_new(void) {
    ZW_SET(UNK_64, ZW(UNK_64) + 6);
    Z(UNK_62) = (uint8_t)(Z(UNK_62) + 6);
}

/* B25_1ab5 (VER_JP: the grid's rows are 1 byte apart in the table's
 * pointer, the screen rows 2 apart). */
static void B25_1ab5_jp(void) {
    ZW_SET(UNK_64, ZW(UNK_64) + 1);
    Z1(UNK_62) = (uint8_t)(Z1(UNK_62) + 2);
}

/* B20_1B2A (VER_JP): question box, the name's box, then the grid. */
static void B20_1B2A_jp(void) {
    B20_1d50();
    ResetScroll();
    NS_LoadQuestionBox();
    NS_LoadTiles(CPU_NS_EntryBox);
    NS_LoadTiles(CPU_NS_AlphabetBox);
    ZW_SET(UNK_64, CPU_NameCharacters);
    Z1(UNK_62) = 6;
    for (uint8_t x = 10; x; x--) {
        Z(UNK_62) = 4;
        for (uint8_t k = 4; k; k--) {
            Z(ntbl_x) = Z(UNK_62);
            Z(ntbl_y) = Z1(UNK_62);
            Z(tilepack_ptr) = Z(UNK_64);
            Z1(tilepack_ptr) = Z1(UNK_64);
            DrawTilepackClear();
            B25_1ab5_new();
        }
        B25_1ab5_jp();
    }
    NS_LoadTiles(CPU_NS_AlphabetOptions);
    B31_0e30();
}

/* B20_1c04 (VER_JP): the question at 5, 3, one pack. */
static void B20_1c04_jp(void) {
    Z(tilepack_ptr) = Z(UNK_60);
    Z1(tilepack_ptr) = Z1(UNK_60);
    Z(ntbl_x) = 5;
    Z(ntbl_y) = 3;
    DrawTilepackClear();
}

static void B20_1bf7_jp(void) {
    NS_LoadQuestionBox();
    WaitXFrames(8);
    mqa(2);
    B20_1c04_jp();
}

/* B25_1a9b_new: a blank name ('?' in each place). */
static void B25_1a9b_new(void) {
    LETTER = 0;
    Z(UNK_70) = 0;
    NAME(NAME_LEN + 1) = 0;
    for (int x = NAME_LEN; x >= 0; x--) NAME(x) = 0xc2;
}

/* NS_LoadCursor (VER_JP): the name centred on row 3, the cursor under it. */
static void NS_LoadCursor_jp(void) {
    const uint8_t sx = Z(ntbl_x), sy = Z(ntbl_y);
    WaitNMI();
    const uint8_t y = (uint8_t)(((uint8_t)(8 - NAME_LEN) >> 1) + 0x14);
    g_ram[RAM_shadow_oam + 4] = 0x21;
    g_ram[RAM_shadow_oam + 7] = (uint8_t)((uint8_t)(y + LETTER) << 3);
    g_ram[RAM_shadow_oam + 5] = 1;
    g_ram[RAM_shadow_oam + 6] = 0;
    Z(ntbl_x) = y;
    Z(ntbl_y) = 3;
    ZW_SET(tilepack_ptr, 0x0580);
    DrawTilepackClear();
    Z(ntbl_y) = sy;
    Z(ntbl_x) = sx;
}

/* B20_1C1C (VER_JP). Returns carry: "Previous" ($C1) chosen. */
static int B20_1C1C_jp(void) {
    enum { L_1C1C, L_1C1F, L_1C33, L_1C39 } at = L_1C1C;
    for (;;) {
        switch (at) {
        case L_1C1C:
            NS_LoadCursor_jp();
            /* fallthrough */
        case L_1C1F:
            ZW_SET(UNK_80, CPU_letterSetup);
            ZW_SET(UNK_84, CPU_NameCharacters);
            Z(UNK_D6) = 1;
            /* fallthrough */
        case L_1C33:
            B31_0f3f();
            break;
        case L_1C39:
            NS_LoadCursor_jp();
            B31_0f7c();
            break;
        }
        /* B20_1C3f */
        const uint8_t m = Z1(menucursor_pos);
        int check = 0;
        if (m & PAD_B) {
            /* NS_Backspace: as the US, but the last store also happens
             * when the index went below 0 (x = $FF: CurrentName+$FF). */
            uint8_t x = LETTER;
            if (x != NAME_LEN || NAME(x) == 0xc2) {
                NAME(x) = 0xc2;
                x--;
                if (!(x & 0x80)) LETTER = x;
            }
            NAME(x) = 0xc2;
            at = L_1C39;
            continue;
        } else if (m & PAD_A) {
            const uint8_t ch = cpu_read((uint16_t)(CPU_NameCharacters + Z(menucursor_pos)));
            if (ch == 0xc1) return 1;      /* B20_1c6e */
            if (ch == 0xc2) check = 1;     /* NAME_CHECK */
            else {
                const uint8_t x = LETTER;
                NAME(x) = ch;
                if (x != NAME_LEN) LETTER = (uint8_t)(x + 1);
                at = L_1C39;
                continue;
            }
        } else if (m & PAD_START) {
            check = 1;
        } else {
            at = L_1C33;
            continue;
        }
        (void)check;
        /* NAME_CHECK: a name the game's characters use (6 bytes each) is
         * refused. */
        if (!LETTER) { at = L_1C1F; continue; }
        uint8_t x = 0;
        int refused = 0;
        for (;;) {
            g_ram[0x60] = x;
            uint8_t y = 0;
            for (;;) {
                const uint8_t e = cpu_read((uint16_t)(CPU_ExistEntries + x));
                if (!e) goto accepted;
                if (e != NAME(y)) break;
                x++;
                y++;
                if (y == 6) { refused = 1; goto checked; }
            }
            x = (uint8_t)(g_ram[0x60] + 6);
        }
    checked:
        if (refused) {
            ErrBuzzer();
            ZW_SET(UNK_60, CPU_ChangeName);
            B20_1c04_jp();
            WaitABPressed();
            B20_1bf7_jp();
        }
        at = L_1C1F;
        continue;
    accepted:
        Z(UNK_D6) = 0;
        return 0;
    }
}

/* NS_LoadQuestion (VER_JP). Returns carry: back to the previous one. */
static int NS_LoadQuestion_jp(uint16_t q) {
    g_ram[BZ_CHARA] = (uint8_t)q;
    g_ram[BZ_CHARA + 1] = (uint8_t)(q >> 8);
    if (mqa(0)) {
        Z(UNK_62) = 4;
        Z1(UNK_62) = 0xf8;
        Z(UNK_64) = 0x80;
        NS_DisplayCharacter(0);
    }
    B20_1bf7_jp();
    B25_1a9b_new();
    if (B20_1C1C_jp()) {
        ClearSprites();
        return 1;
    }
    const uint16_t dst = mqa(4);
    for (int y = NAME_LEN; y >= 0; y--) {
        uint8_t ch = NAME(y);
        if (ch == 0xc2) ch = 0;
        cpu_write((uint16_t)(dst + y), ch);
    }
    ClearSprites();
    return 0;
}

/* B20_9bab: the message speed after the recap (fast, normal, slow). */
static void B20_9bab(void) {
    NS_LoadTiles(CPU_NS_Recap_Speed_Tiles);
    g_ram[0x57] = 1; /* UNK_50+7 */
    ZW_SET(UNK_80, CPU_B20_9bab_B20_9c20);
    PRINT_CURR_CHOICER();
    for (;;) {
        const uint8_t m = Z1(menucursor_pos);
        if (m & 0x80) break;
        int v = g_ram[0x57];
        if ((m & 0x02) || !(m & 0x01)) { v--; if (v < 0) v = 0; }
        else { v++; if (v == 3) v = 2; }
        g_ram[0x57] = (uint8_t)v;
        Z(ntbl_x) = (uint8_t)((v << 2) + 10);
        B31_0f7c();
    }
    static const uint8_t k_speed[3] = { 5, 30, 80 };
    W(battle_message_speed) = k_speed[g_ram[0x57] < 3 ? g_ram[0x57] : 2];
}

/* do_story_print (VER_JP): 30 frames between lines, rows not moved. */
static void do_story_print_jp(uint16_t text) {
    Z(UNK_70) = 0;
    ZW_SET(tilepack_ptr, text);
    do {
        PRINT_STRING();
        WaitXFrames(30);
    } while (Z(UNK_72));
    WaitABPressed();
    B20_1d50();
}

static void NS_NamingSequence_jp(void) {
    for (;;) {
        B20_1B2A_jp();
        NAME_LEN = 5;
        int q = 0;
        s_ns_q = 0;
        while (q < 5) {
            /* Backing out of the first question asks it again. */
            if (NS_LoadQuestion_jp((uint16_t)(CPU_NS_QuestionSetups + q * 6))) q = q ? q - 1 : 0;
            else q++;
        }
        B20_1d50();
        NS_ShowRecap();
        B31_0e30();
        if (!NS_FinalChoicer()) break;
    }
    B20_9bab();
    B20_1d50();
    WaitXFrames(60);
    B31_0e30();
    Z(ntbl_x) = 4;
    Z(ntbl_y) = 4;
    do_story_print_jp(CPU_IntroText1);
    g_ram[RAM_soundqueue_track] = 0xff; /* mute */
    B31_0e30();
    Z(ntbl_x) = 6;
    Z(ntbl_y) = 14;
    do_story_print_jp(CPU_IntroText2);
}

/* Returns carry: backed out of the first question (to the file select). */
static int NS_NamingSequence(void) {
    static const uint8_t k_len[5] = { 6, 6, 6, 6, 10 };
    memset(s_dont_care, 0, sizeof(s_dont_care));
    /* Every name starts blank, as in the US release (starting_characters
     * .asm); MOTHER Restored fills in Ana, Lloyd and Teddy. Don't Care
     * gives the official names. */
    for (int q = 0; q < 5 && g_config.dont_care && !VER_JP; q++) {
        const uint16_t dst = cpu_read16((uint16_t)(CPU_NS_QuestionSetups + q * 6 + 4));
        for (int y = 0; y <= k_len[q]; y++) cpu_write((uint16_t)(dst + y), 0);
    }
    for (;;) {
        B20_1B2A();
        int q = 0;
        while (q < 5) {
            NAME_LEN = k_len[q];
            s_ns_q = q;
            if (NS_LoadQuestion((uint16_t)(CPU_NS_QuestionSetups + q * 6))) {
                if (q == 0) return 1;
                q--;
            } else {
                q++;
            }
        }
        B20_1d50();
        NS_ShowRecap();
        B31_0e30();
        if (NS_FinalChoicer()) continue;
        break;
    }
    B20_1d50();
    WaitXFrames(60);
    B31_0e30();
    Z(ntbl_x) = 2;
    Z(ntbl_y) = RT_ON() ? 4 : 3;
    do_story_print(NS_ADDR(CPU_IntroText1, 0x6450));
    g_ram[RAM_soundqueue_track] = 0xff; /* mute */
    B31_0e30();
    Z(ntbl_x) = RT_ON() ? 5 : 6;
    Z(ntbl_y) = RT_ON() ? 11 : 10;
    do_story_print(NS_ADDR(CPU_IntroText2, 0x65d3));
    return 0;
}

/* New game in slot a. Returns 1 when the naming was backed out of. */
static int something_init(uint8_t a) {
    /* The new game's save sits at the end of the bank in $A000: the text
     * pointers' bank (US), the music's second bank (VER_JP). */
    BANK_SWAP(VER_JP ? (uint8_t)(BANK_Music_Tick + 1) : BANK_MSG_pointerList, BANK_PRGA000);
    SetupFreshSaveData(a);
    BANKSET_H13();
    if (VER_JP) NS_NamingSequence_jp();
    else if (NS_NamingSequence()) return 1;
    Game_Begin();
    return 0;
}

/* ------------------------------------------------------------------ */
/* intro: title, then the file select until a game starts             */

static void intro(void) {
    BANKSET_H13();
    Title_Screen();
    for (;;) {
        /* exited_naming_sequence */
        ClearSprites();
        ClearTilemaps();
        LoadNamingScreen2();
        PpuSync();
        /* NAMING_SCREEN_1: from the anti-piracy bank (US), CHR page $7A
         * through the PPU (VER_JP). */
        if (VER_JP) B30_0e08(0x6000, 0x7a);
        else LoadNamingScreen1();
        ResetScroll();
        BankswitchCHRFromTable(CPU_naming_screen_chr_table);
        LoadPalette(CPU_naming_screen_palettes);
        int redraw = 1;
        for (;;) {
            if (redraw) {
                /* B20_142C */
                g_main_menu = 2; /* the file select: the hint shows here */
                B20_1505(6 * 2);
                B20_14d7();
                B20_150e();
                g_main_menu = 0;
            }
            redraw = 1;
            /* B20_1437 */
            Z(UNK_D6) = 0;
            const uint8_t sel = ind_rd(RAM_UNK_84, Z(menucursor_pos));
            const uint8_t slot = (uint8_t)(Z(menucursor_pos) >> 2);
            /* unk_pointers: VER_JP adds B20X_148c (the slot's message
             * speed) before something_init. */
            uint8_t what = (uint8_t)(sel << 1) >> 1;
            if (!VER_JP && what == 3) what = 4;
            switch (what) {
            case 0: /* Continue */
                B19_1e88(slot);
                return;
            case 1: B20_148c(slot); continue; /* Copy */
            case 2: B20_1472(slot); continue; /* Erase */
            case 3: /* B20X_148c: next message speed, saved, slots redrawn */
                B19_1e88(slot);
                ns_save_speedchanger();
                Game_Begin();
                B20_14d7();
                B31_0f7c();
                redraw = 0;
                continue;
            case 4: /* Start up */
                if (something_init(slot)) goto renamed;
                return;
            default:
                fprintf(stderr, "[title] file select value %02X\n", sel);
                continue;
            }
        }
    renamed:;
    }
}

/* Reset_Vector .. PostInit: power on to the field. */
void boot_from_reset(void) {
    apu_write(0x4015, 0); /* SND_CHN, DMC_FREQ, FRAME_COUNTER */
    apu_write(0x4010, 0);
    apu_write(0x4017, 0x40);
    for (int i = 0; i < 32; i++) g_hw.palette[i] = 0x0f;
    reset_init();
    BANK_SWAP(0x13, BANK_PRGA000);
    Z(ram_PPUCTRL) |= 0x80;
    /* PostInit */
    g_ram[RAM_sram_mode] = 0xc0;
    BANKSET_H14();
    intro();
    message_speed_apply();
    g_ram[RAM_sram_mode] = 0;
    field_loop();
}
