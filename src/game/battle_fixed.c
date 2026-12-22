#include <stdlib.h>
/* Fixed-bank code around the battle engine (constant.asm): entering and
 * leaving battle, the raster IRQs that show enemy graphics, the battle UI
 * list drawer, sound effects, party status sprites, experience and
 * level-ups; and the battle swirl (title.asm B20_1630). */
#include "game/battle.h"
#include "rom/rom.h"
#include "mods/mods.h"
#include "game/field.h"
#include "game/text.h"
#include "game/menu.h"
#include "game/overworld.h"
#include "game/ui_layer.h"
#include "game/title.h"
#include "game/sounds.h"
#include "audio/music.h"
#include "game/alu.h"
#include "platform/config.h"
#include <stdio.h>
#include "engine/sched.h"
#include "game/visible_enemies.h"
#include <string.h>

#define Q(i)  g_ram[RAM_nmi_queue + (uint8_t)(i)]
#define PQ(i) g_ram[RAM_palette_queue + (uint8_t)(i)]
#define REWARD(i) g_ram[BZ_REWARD + (i)]
#define WRAMB(a) g_wram[(a) - 0x6000]
#define P38(y) ind_rd(RAM_UNK_38, (y))
#define P38_W(y, v) ind_wr(RAM_UNK_38, (y), (uint8_t)(v))

void BANKSWAP_L16(void) { BANK_SWAP(0x16, BANK_PRG8000); }
void BANKSWAP_L00(void) { BANK_SWAP(0x00, BANK_PRG8000); }
void BANKSET_H17(void) { BANK_SWAP(0x17, BANK_PRGA000); }
static void BANKSET_H14(void) { BANK_SWAP(0x14, BANK_PRG8000); }
static void BANKSET_H13(void) { BANK_SWAP(0x13, BANK_PRGA000); }

/* ------------------------------------------------------------------ */
/* Palette and sound                                                   */

void QueuePaletteUpdate(void) {
    Q(0) = 4; /* UPDATE_PALETTE */
    Q(1) = 0;
    Z(nmi_data_offset) = 0;
    Z(new_animation_timer) = 0x80;
}

void LoadPaletteFrom(void) {
    PpuSync();
    for (int y = 0x1f; y >= 0; y--) PQ(y) = ind_rd(RAM_UNK_60, (uint8_t)y);
    QueuePaletteUpdate();
}

void SetBGColorA(uint8_t a) {
    PpuSync();
    for (int y = 0x1c; y >= 0; y -= 4) PQ(y) = a;
    QueuePaletteUpdate();
    WaitNMI();
}

void SetBGColorBlack(void) { SetBGColorA(0x0f); }

void PlayBattleSFX(uint8_t a) {
    const uint8_t x = (uint8_t)(a << 2);
    if (!x) return;
    const uint8_t snd = cpu_read((uint16_t)(CPU_battle_sfx + 1 + x));
    const uint8_t wait = cpu_read((uint16_t)(CPU_battle_sfx + 2 + x));
    Z1(UNK_64) = snd;
    Z1(UNK_66) = wait;
    const uint8_t ch = cpu_read((uint16_t)(CPU_battle_sfx + x));
    /* Remove Battle Delay: the battle goes on while the sound plays, and a sound
     * the next one on its channel would cut short (a PSI's by the hit)
     * plays to its end. */
    static uint32_t busy_until[4];
    const int quick = battle_quick();
    if (quick && g_game_frames < busy_until[ch & 3]) { BANKSWAP_L16(); return; }
    switch (ch) {
    case 0: g_ram[RAM_soundqueue_noise] = snd; break;
    case 1: g_ram[RAM_soundqueue_pulseg0] = snd; break;
    case 2: g_ram[RAM_soundqueue_triangle] = snd; break;
    default: g_ram[RAM_soundqueue_pulseg1] = snd; break;
    }
    if (quick) busy_until[ch & 3] = g_game_frames + wait;
    else WaitXFrames(wait);
    BANKSWAP_L16();
}

/* RNGifySpeed: speed varied by RNG_WORD, capped at 255. */
uint8_t RNGifySpeed(uint8_t a) {
    const uint8_t s0 = Z(UNK_60), s1 = Z1(UNK_60);
    Z(UNK_60) = a;
    Z1(UNK_60) = 0;
    RNG_WORD();
    if (Z1(UNK_60)) Z(UNK_60) = 0xff;
    const uint8_t r = Z(UNK_60);
    Z(UNK_60) = s0;
    Z1(UNK_60) = s1;
    return r;
}

void WaitABPressed(void) {
    Z(pad1_forced) = 0;
    uint8_t a;
    do {
        WaitNMI();
        a = Z(pad1_forced);
        Z(pad1_forced) = 0;
    } while (!(a & 0xc0));
}

/* Giegue's song: the backdrop cycles through blues. */
static void B31_127c(void) {
    for (uint8_t x = 0x2f; x; x--) {
        /* Reduce flashing (port option): a new blue every 32 frames, not 4. */
        const uint8_t i = g_config.reduce_flashing ? (uint8_t)((x >> 4) & 7) : (uint8_t)((x & 0x0f) >> 1);
        SetBGColorA(fixed_rd((uint16_t)(CPU_GIEGUE_SING_COLORS + i)));
        WaitNMI();
        WaitNMI();
    }
}

void B31_126b(uint8_t x) {
    x++;
    do { B31_127c(); } while (--x);
    B31_127c();
    SetBGColorBlack();
}

void GetEnemyGroupPointer(void) {
    Z(UNK_60) = Z(enemy_group);
    Z1(UNK_60) = 0;
    Z(UNK_64) = 10;
    Mult16x8();
    const uint16_t p = (uint16_t)(CPU_BATTLES_START + ZW(UNK_60));
    g_ram[BZ_CHARA] = (uint8_t)p;
    g_ram[BZ_CHARA + 1] = (uint8_t)(p >> 8);
}

void GetPsiDataPointer(uint8_t a) {
    ZW_SET(UNK_62, CPU_PSI_Data + (uint16_t)a * 8);
}

/* ------------------------------------------------------------------ */
/* Battle UI lists (B31_14ce)                                          */

/* Draw UI list a from ui_list (bank $00): a step, an optional fixed
 * position, then runs of [mode] count pointer entries. */
static void ui_draw(void) {
    const uint8_t s60 = Z(UNK_60), s61 = Z1(UNK_60), s62 = Z(UNK_62);
    const uint8_t s64 = Z(UNK_64), s65 = Z1(UNK_64), s66 = Z(UNK_66), s67 = Z1(UNK_66);
    uint8_t row;
    switch (Z1(UNK_66)) {
    case 0: /* $FC: a printed string */
        row = (uint8_t)(Z1(UNK_62) + Z(UNK_66));
        Z(ntbl_y) = row;
        PRINT_STRING();
        break;
    case 1: /* $FD: a tile pack, clearing its area first */
        row = (uint8_t)(Z1(UNK_62) + Z(UNK_66));
        Z(ntbl_y) = row;
        DrawTilepackClear();
        break;
    default: /* $FE: a tile pack */
        row = Z1(UNK_62);
        Z(ntbl_y) = row;
        DrawTilepack();
        break;
    }
    Z1(UNK_62) = row;
    Z(UNK_66) = s66; Z1(UNK_66) = s67;
    Z(UNK_64) = s64; Z1(UNK_64) = s65;
    Z(UNK_62) = s62;
    Z(UNK_60) = s60; Z1(UNK_60) = s61;
}

void B31_14ce(uint8_t a) {
    Z(UNK_60) = (uint8_t)(a << 1);
    BANKSWAP_L00();
    const uint8_t idx = Z(UNK_60);
    ZW_SET(UNK_60, cpu_read16((uint16_t)(CPU_ui_list + idx)));
    uint8_t y = 0;
    Z(UNK_66) = ind_rd(RAM_UNK_60, y++);
    uint8_t v = ind_rd(RAM_UNK_60, y++);
    Z(UNK_62) = (v != 0xff) ? v : Z(ntbl_x);
    v = ind_rd(RAM_UNK_60, y);
    Z1(UNK_62) = (v != 0xff) ? v : Z(ntbl_y);
    for (;;) {
        y++;
        const uint8_t e = ind_rd(RAM_UNK_60, y);
        if (e == 0xfc) { Z1(UNK_66) = 0; continue; }
        if (e == 0xfd) { Z1(UNK_66) = 1; continue; }
        if (e == 0xfe) { Z1(UNK_66) = 2; continue; }
        if (e == 0xff) break;
        /* @parse_entry: e copies of the entry at the pointer. */
        y++;
        Z(UNK_64) = ind_rd(RAM_UNK_60, y);
        y++;
        Z1(UNK_64) = ind_rd(RAM_UNK_60, y);
        uint8_t n = e;
        do {
            PpuSync();
            Z(UNK_70) = 0;
            Z(ntbl_x) = Z(UNK_62);
            Z(tilepack_ptr) = Z(UNK_64);
            if (VER_JP) { /* MOTHER: through the text id */
                Z(text_id) = Z1(UNK_64);
                GetTextData();
            } else Z1(tilepack_ptr) = Z1(UNK_64);
            ui_draw();
            Z1(UNK_62) = (uint8_t)(Z1(UNK_62) + Z(UNK_66));
        } while (--n);
    }
    BANKSWAP_L16();
}

/* B31_15c2: wait for A/B with the blinking arrow in the message box. */
void B31_15c2(void) {
    const uint8_t save = Z(UNK_50 + 0xa);
    battle_roll_pause(1); /* rolling HP: still while the message waits (CC_13_14) */
    B31_1765();
    ZW_SET(UNK_84, CPU_B31_15df);
    ZW_SET(UNK_80, CPU_B31_15df);
    B31_0f4b();
    Z(UNK_50 + 0xa) = save;
    battle_roll_pause(0);
}

/* ------------------------------------------------------------------ */
/* Party status                                                        */

/* SavePlayerBattlers: copy status (masked by a) and HP/PP back to the
 * party data, then redraw the HP/PP window (B30_043f). */
/* Instant win on the field: no battle party window (battle_instant_show;
 * the messages go to the map's dialogue box). */
static int s_mute;

void SavePlayerBattlers(uint8_t a) {
    Z(UNK_60) = a;
    for (unsigned x0 = 0; x0 < 0x80; x0 += 0x20) {
        uint8_t x = (uint8_t)x0;
        if (!BTL(BF_ID, x)) continue;
        Z(tilepack_ptr) = BTL(BF_FULL, x);
        Z1(tilepack_ptr) = BTL(BF_FULL + 1, x);
        ind_wr(RAM_tilepack_ptr, 1, (uint8_t)(BTL(BF_STATUS, x) & Z(UNK_60)));
        for (uint8_t y = 0x14; y < 0x18; y++, x++) ind_wr(RAM_tilepack_ptr, y, BTL(BF_HP, x));
    }
    B30_043f();
}

void B30_043f(void) {
    if (s_mute) return; /* instant win on the map: the battle's party window isn't there */
    if (RT_ON()) rt_save_line(); /* $FEBD */
    SetupPartyUi();
    const uint8_t bank = g_ram[RAM_current_banks + BANK_PRG8000];
    BANK_SWAP(0, BANK_PRG8000);
    ZW_SET(tilepack_ptr, CPU_window_unk);
    int skip_clear = DrawTilepack() != 0;
    do {
        if (!skip_clear) DrawTilepackClear();
        skip_clear = 0;
        AddTo_UNK_74(2);
    } while (Z(UNK_72));
    Z(ntbl_y)++;
    DrawTilepack();
    BANK_SWAP(bank, BANK_PRG8000);
    if (RT_ON()) rt_restore_line(); /* $FEAE */
}

/* Carry: HP >= max HP / 4. */
int B31_1673(uint8_t y) {
    ZW_SET(UNK_60, btl16(BF_FULL, y));
    ZW_SET(UNK_64, btl16(BF_HP, y));
    const uint16_t max = (uint16_t)(ind_rd(RAM_UNK_60, 3) | ((ind_rd(RAM_UNK_60, 4) & 3) << 8));
    ZW_SET(UNK_62, max >> 2);
    return ZW(UNK_64) >= ZW(UNK_62);
}

static void B31_16f9(uint8_t a, uint16_t def) {
    ZW_SET(UNK_60, def);
    const uint8_t x = Z(UNK_68);
    SPR_OBJ(x, 0) = a;
    SPR_OBJ(x, 1) = 8;
    SPR_OBJ(x, 2) = VER_JP ? 0x18 : RT_ON() ? 0x58 : 0x70; /* beside the translation's HP */
    SPR_OBJ(x, 3) = Z1(UNK_68);
    SPR_OBJ(x, 4) = 0;
    SPR_OBJ(x, 5) = 0;
    SPR_OBJ(x, 6) = (uint8_t)def;
    SPR_OBJ(x, 7) = (uint8_t)(def >> 8);
}

static void B31_1724(uint8_t a) {
    SPR_OBJ(Z(UNK_68), 0) = a;
    Z(new_animation_timer) = 1;
    WaitXFrames(VER_JP ? 12 : 8);
}

/* The wounded / unconscious marker beside a character's HP. */
static void B31_16aa(uint8_t a) {
    PpuSync();
    switch (a) {
    case 0: B31_16f9(0, CPU_SPRITEDEF_STAT_WOUNDED); break;
    case 1: {
        const uint8_t t = SPR_OBJ(Z(UNK_68), 0);
        /* MOTHER's marker frame is 6, the US's 3. */
        const uint8_t on = VER_JP ? 6 : 3;
        B31_16f9(on, CPU_SPRITEDEF_STAT_WOUNDED);
        /* Remove Battle Delay: the marker comes on without blinking, which held
         * the battle up (EarthBound's status changes do not). */
        if (t != on && !battle_quick()) {
            for (uint8_t x = 4; x; x--) {
                B31_1724(0);
                B31_1724(on);
            }
        }
        break;
    }
    default: B31_16f9(VER_JP ? 6 : 3, CPU_SPRITEDEF_STAT_UNCON); break;
    }
    Z(new_animation_timer) = 1; /* B31_16ba */
}

static void B31_1614(void) {
    PpuSync();
    Z(UNK_68) = 0xe8;
    Z1(UNK_68) = 0xdf;
    uint8_t y = g_wram[RAM_pc_count - 0x6000];
    do { Z1(UNK_68) = (uint8_t)(Z1(UNK_68) - 0x10); } while (--y);
    Z(UNK_66) = 0;
    do {
        PpuSync();
        y = Z(UNK_66);
        if (BTL(BF_ID, y) && (BTL(BF_PID, y) & 6) != 6) {
            uint8_t x = 2;
            if (!(BTL(BF_STATUS, y) & 0x80)) {
                x = 1;
                if (B31_1673(y)) x = 0;
            }
            B31_16aa(x);
            Z(UNK_68) = (uint8_t)(Z(UNK_68) + 8);
        }
        Z1(UNK_68) = (uint8_t)(Z1(UNK_68) + 0x10);
        Z(UNK_66) = (uint8_t)(Z(UNK_66) + 0x20);
    } while (Z(UNK_66) != 0x60);
}

void B31_15e5(void) {
    SavePlayerBattlers(0xff);
    B31_1614();
}

/* ------------------------------------------------------------------ */
/* Post-NMI hook: B cancels auto battle                                */

void B31_174c(void) {
    g_ram[RAM_post_nmi_callback + 1] = (uint8_t)CPU_B31_176a;
    g_ram[RAM_post_nmi_callback + 2] = (uint8_t)(CPU_B31_176a >> 8);
    g_ram[RAM_post_nmi_callback] = 0x4c; /* JMP */
}

void B31_1759(void) {
    g_ram[RAM_post_nmi_callback] = 0;
    WaitNMI();
}

void B31_1760(void) { Z(UNK_50 + 0xa) = 1; }
void B31_1765(void) { Z(UNK_50 + 0xa) = 0; }

static void B31_1772(void) {
    if (!g_ram[BZ_AUTO]) return;
    if (Z(oam_and_300_clear_flag) & 0x40) return;
    const uint8_t a = Z(pad1_forced);
    Z(pad1_forced) = 0;
    if (!(a & 0x40)) return;
    g_ram[BZ_AUTO] = 0;
    SPR_OBJ(0x1c * 8, 0) = 0;
    const uint8_t y = (uint8_t)(SPR_OBJ(0x1c * 8, 1) << 2);
    for (int i = 0; i < 16; i += 4) g_ram[RAM_shadow_oam + (uint8_t)(y + i)] = 0xf0;
}

void B31_176a(void) {
    if (Z(UNK_50 + 0xa)) B31_1772();
}

/* ------------------------------------------------------------------ */
/* Raster IRQs: enemy CHR between two scanlines                        */

/* SetIRQLatchBankselect: returns the BANKSELECT value for CHR $1000. */
static uint8_t SetIRQLatchBankselect(uint8_t latch) {
    g_hw.irq_reload = latch;
    return (uint8_t)(BANK_CHR1000 | Z(bankswitch_flags));
}

static void B31_0d2e(uint8_t x) {
    for (int i = 0; i < 4; i++) {
        uint8_t a = g_ram[RAM_UNK_40 + i];
        if (a & 0x80) a = 0x7c;
        mmc3_bank_write((uint8_t)(x + i), a);
    }
}

static void B31_0d6f(uint8_t x) {
    for (int i = 0; i < 4; i++) mmc3_bank_write((uint8_t)(x + i), g_ram[RAM_UNK_40 + i] & 0x7f);
}

void B31_0d22(void) {
    const uint8_t x = SetIRQLatchBankselect((uint8_t)(2 + Z(UNK_46)));
    if (Z(UNK_45) & 0x80) B31_0d2e(x);
    else B31_0d6f(x);
}

void B31_0d62(void) {
    const uint8_t x = SetIRQLatchBankselect((uint8_t)((uint8_t)(0x23 - Z(UNK_46)) << 1));
    if (Z(UNK_45) & 0x40) B31_0d2e(x);
    else B31_0d6f(x);
}

void B31_0d9b(void) {
    Z(UNK_46) = Z(UNK_44);
    const uint8_t x = SetIRQLatchBankselect(0xc8);
    for (int i = 0; i < 4; i++)
        mmc3_bank_write((uint8_t)(x + i), g_ram[RAM_current_banks + BANK_CHR1000 + i]);
}

void B31_0d1a(void) { Z(irq_count) = (uint8_t)(0x59 - Z(scroll_y)); }

/* Slide the battle view to show (4) or hide (-4) the command window.
 * With Remove Battle Delay (port option, or Rolling HP) four times as fast, the
 * same distance, so the menu is there sooner. */
static void B31_0cff_x(uint8_t x) {
    const int fast = battle_quick();
    PpuSync();
    Z(shift_y) = (uint8_t)(fast ? x * 4 : x);
    for (uint8_t n = fast ? 0x05 : 0x14; n; n--) {
        Z(new_animation_timer) = 1;
        PpuSync();
        B31_0d1a();
    }
    Z(shift_y) = 0;
}
void B31_0cfc(void) { B31_0cff_x(0xfc); }
void B31_0cff(void) { B31_0cff_x(4); }

/* ------------------------------------------------------------------ */
/* Entering and leaving                                                */

void ClearTilemaps(void) {
    PpuSync();
    Q(0) = 8; /* PPU_WRITE_BYTE */
    Q(1) = 0x80;
    Q(3) = 0x00;
    Q(2) = 0x20;
    Q(4) = 0;
    Q(5) = 0;
    do {
        Z(nmi_data_offset) = 0;
        Z(new_animation_timer) = 0x80;
        PpuSync();
        int c = 0;
        Q(3) = adc8(Q(3), 0x80, &c);
        Q(2) = adc8(Q(2), 0, &c);
    } while (Q(2) < 0x28);
}

static void B31_0c65(void) {
    OT0_DefaultTransition();
    SetScroll(0, 8);
    BankswitchCHRFromTable(CPU_B31_0cec);
    g_hw.mirror = 1;
    g_ram[RAM_sram_mode] = 0x80;
    g_ram[RAM_UNK_40] = g_ram[RAM_UNK_41] = g_ram[RAM_UNK_42] = g_ram[RAM_UNK_43] = 0x7c;
    Z(UNK_46) = 0;
    Z(UNK_45) = 0;
    for (int x = 9; x >= 0; x--) g_ram[RAM_irq_pointers + x] = fixed_rd((uint16_t)(CPU_IRQ_Routines + x));
    g_field_visible = 0;
    g_scene_fill = 0;
    B31_0d1a();
    WaitNMI();
}

/* --- Experience and level-ups --- */

static void B30_1ce8(uint8_t a) {
    ZW_SET(UNK_68, CPU_ItemTable + (uint16_t)a * 8);
    BANK_SWAP(0, BANK_PRG8000);
}
static void B30_1ce6(void) { B30_1ce8(Z1(UNK_28)); }
static void B30_1cdf(void) {
    const unsigned a = (unsigned)Z(UNK_28) + (uint8_t)((CPU_CharacterRates - CPU_ItemTable) >> 3);
    if (a > 0xff) B30_1ce6();
    else B30_1ce8((uint8_t)a);
}

static void B30_1c64(uint8_t y, uint8_t a) {
    const uint16_t v = (uint16_t)((P38(y) | (P38(y + 1) << 8)) + a);
    P38_W(y, v);
    P38_W(y + 1, v >> 8);
}

static uint8_t B30_1c71(uint8_t a) {
    if (a >= 0x10) a = 0x10;
    const uint8_t x = a;
    a = (uint8_t)(RNG_BYTE() >> 4);
    return (uint8_t)(Mult8x8(a, x, 0) >> 4);
}

/* SaveTargetVal: raise the stat at y towards a + UNK_60. */
static void SaveTargetVal(uint8_t y, uint8_t a) {
    int c = 0;
    Z(UNK_60) = adc8(a, Z(UNK_60), &c);
    Z1(UNK_60) = (uint8_t)c;
    const uint16_t target = ZW(UNK_60);
    const uint16_t cur = (uint16_t)(P38(y) | (P38(y + 1) << 8));
    const unsigned d = (unsigned)target - cur;
    uint8_t x = (uint8_t)d;
    if ((d >> 8) & 0xff) x = (target >= cur) ? 8 : 1;
    a = B30_1c71((uint8_t)(x << 1));
    Z(UNK_50 + 0xd) = a;
    B30_1c64(y, a);
}

/* Party catch-up: level-ups and PSI without the battle's messages,
 * music and window refresh. */
static int s_quiet;

static void TryPrintPointsIncrease(uint8_t a) {
    if (Z(UNK_50 + 0xd) && !s_quiet) DisplayText_battle(a);
}

/* Carry set when already at level 99. */
static int TryLevelUp(void) {
    const uint8_t level = P38(0x10);
    if (level >= 0x63) return 1;
    P38_W(0x10, level + 1);
    if (!s_quiet) {
        B30_043f();
        PlayMusic(Track_Clear);
        PlayMusic(Track_LevelUp);
        DisplayText_battle(0x82);
    }
    B30_1cdf();
    for (uint8_t y = 3; y < 8; y++) {
        uint8_t a = (uint8_t)(RNG_BYTE() >> 6);
        a = (uint8_t)(a + ind_rd(RAM_UNK_68, y));
        g_ram[0x55 + y] = (uint8_t)(a >> 1);
    }
    for (uint8_t y = 0x0b; y < 0x10; y++) {
        int c = 0;
        uint8_t a = adc8(P38(y), g_ram[0x4d + y], &c);
        if (c) {
            g_ram[0x4d + y] = (uint8_t)~P38(y);
            a = 0xff;
        }
        P38_W(y, a);
        if (g_ram[0x4d + y] && !s_quiet) DisplayText_battle((uint8_t)(y + 0x7b));
    }
    B30_1c64(7, g_ram[0x58]);
    B30_1c64(9, g_ram[0x59]);
    Z(UNK_60) = P38(0x0e);
    unsigned t = (unsigned)Z(UNK_60) + 20;
    SaveTargetVal(3, t > 0xff ? 0xff : (uint8_t)t);
    TryPrintPointsIncrease(0x84);
    if (Z(UNK_28) < 3) {
        Z(UNK_60) = P38(0x0f);
        SaveTargetVal(5, (uint8_t)(Z(UNK_60) >> 1));
        TryPrintPointsIncrease(0x85);
    }
    return 0;
}

/* B30_1c87: chance to learn PSI the character's level allows. Quiet
 * (party catch-up): every one the level allows, without a word. */
static void B30_1c87(void) {
    if (Z(is_scripted) && !s_quiet) return;
    B30_1cdf();
    const uint8_t p = ind_rd(RAM_UNK_68, 2);
    if (!p) return;
    uint8_t x = 0xc0;
    do {
        Z1(UNK_28) = x;
        B30_1ce6();
        const uint8_t req = ind_rd(RAM_UNK_68, p);
        if (req < P38(0x10)) {
            int c = 0;
            uint8_t a = adc8(Z1(UNK_28), 0xc0, &c);
            a = ror8(a, &c);
            const uint8_t y = (uint8_t)(a >> 2);
            const uint8_t bit = fixed_rd((uint16_t)(CPU_All_Bits + (Z1(UNK_28) & 7)));
            if (!(P38(y) & bit) && (s_quiet || !(RNG_BYTE() & 0xc0))) {
                P38_W(y, P38(y) | bit);
                if (!s_quiet) {
                    g_ram[RAM_soundqueue_pulseg0] = PulseG0_LearnedPSI;
                    DisplayText_battle(0x83);
                }
            }
        }
        x = (uint8_t)(Z1(UNK_28) + 1);
    } while (x);
}

/* Party catch-up (an option, as EarthBound's later recruits): Ana, Lloyd
 * or Teddy joining (OINST_AddChara) below Ninten's level - 2 is raised to
 * it by TryLevelUp, their own random growth, silently. EXP is set to the
 * start of that level (B30_1b40), every PSI the level allows is learnt
 * (B30_1c87 without its 1-in-4 roll: normal play rolls it after every
 * battle) and HP and PP are full. This runs inside an object script, so
 * the zero page it uses (past the RNG) and the PRG banks are put back. */
void RecruitCatchUp(uint8_t id) {
    if (!g_config.party_catch_up || id < 2 || id > 4) return;
    const uint8_t lead = WRAMB(CPU_party_data + 0x10);
    if (lead < 3) return;
    const uint8_t target = (uint8_t)(lead - 2);
    const uint16_t data = (uint16_t)(CPU_party_data - 0x40 + id * 0x40);
    if (WRAMB(data + 0x10) >= target) return;

    uint8_t zp[0x48];
    memcpy(zp, &g_ram[0x28], sizeof(zp)); /* $28-$6F */
    const uint8_t b8 = g_ram[RAM_current_banks + BANK_PRG8000];
    const uint8_t ba = g_ram[RAM_current_banks + BANK_PRGA000];
    ZW_SET(UNK_38, data);
    Z(UNK_28) = id;
    s_quiet = 1;
    while (P38(0x10) < target)
        if (TryLevelUp()) break;
    B30_1b40((uint8_t)(P38(0x10) - 1));
    P38_W(0x11, Z(UNK_64));
    P38_W(0x12, Z1(UNK_64));
    P38_W(0x13, Z(UNK_66));
    B30_1c87();
    s_quiet = 0;
    for (int i = 0; i < 4; i++) P38_W(0x14 + i, P38(3 + i)); /* HP, PP = max */
    BANK_SWAP(ba, BANK_PRGA000);
    BANK_SWAP(b8, BANK_PRG8000);
    memcpy(&g_ram[0x28], zp, sizeof(zp));
}

static void StoreRewardMoney(uint16_t addr) {
    int c = 0;
    WRAMB(addr) = adc8(REWARD(3), WRAMB(addr), &c);
    WRAMB(addr + 1) = adc8(REWARD(4), WRAMB(addr + 1), &c);
    WRAMB(addr + 2) = adc8(0, WRAMB(addr + 2), &c);
    if (c) {
        WRAMB(addr) = 0xff;
        WRAMB(addr + 1) = 0xff;
        WRAMB(CPU_save_slot + (addr - CPU_starting_sram)) = 0xff;
    }
}

static void BattleRewardsRoutine(void) {
    Z(UNK_64) = Z(UNK_37);
    Z(UNK_60) = REWARD(0);
    Z1(UNK_60) = REWARD(1);
    Z(UNK_62) = REWARD(2);
    B31_113d();
    int c = 0;
    REWARD(0) = adc8(Z(UNK_68) ? 1 : 0, Z(UNK_60), &c);
    REWARD(1) = adc8(0, Z1(UNK_60), &c);
    REWARD(2) = adc8(0, Z(UNK_62), &c);

    for (uint8_t x = 0; x < 4; x++) {
        uint8_t id;
        if (GetXCharacter(x, &id)) continue;
        Z(UNK_28) = id;
        g_ram[BZ_ATK] = (uint8_t)(x << 5);
        B30_18ba(x);
        if (P38(1) & 0x80) continue;
        if (!Z(UNK_47)) {
            c = 0;
            P38_W(0x11, adc8(REWARD(0), P38(0x11), &c));
            P38_W(0x12, adc8(REWARD(1), P38(0x12), &c));
            P38_W(0x13, adc8(REWARD(2), P38(0x13), &c));
            if (c) { P38_W(0x11, 0xff); P38_W(0x12, 0xff); P38_W(0x13, 0xff); }
            for (;;) {
                B30_1b40(P38(0x10));
                const uint32_t exp = (uint32_t)P38(0x11) | ((uint32_t)P38(0x12) << 8) | ((uint32_t)P38(0x13) << 16);
                const uint32_t need = (uint32_t)Z(UNK_64) | ((uint32_t)Z1(UNK_64) << 8) | ((uint32_t)Z(UNK_66) << 16);
                if (exp < need) break;
                if (TryLevelUp()) break;
            }
        }
        B30_1c87();
    }
    B30_043f();
    if (Z(UNK_47)) return;
    StoreRewardMoney(CPU_bank_money);
    StoreRewardMoney((uint16_t)(CPU_starting_sram + 0x15)); /* dad_money */

    const uint8_t item = Z(enemy_group);
    if (!item) return;
    Z1(UNK_28) = item;
    BANKSET_H13();
    LOAD_ITEM_PRICE();
    /* Drop chance from the price: one in 2^(bits above the top of hi|$1F). */
    g_ram[ZP_input_word] = 0xff;
    uint8_t a = (uint8_t)(g_ram[ZP_input_word + 1] | 0x1f);
    for (;;) {
        g_ram[ZP_input_word] = (uint8_t)(g_ram[ZP_input_word] << 1);
        const int carry = (a & 0x80) != 0;
        a = (uint8_t)(a << 1);
        if (carry) break;
    }
    if (RNG_BYTE() & g_ram[ZP_input_word]) return;
    B19_1b8c();
    for (uint8_t x = 0; x < 4; x++) {
        uint8_t id;
        if (GetXCharacter(x, &id)) continue;
        Z(UNK_28) = id;
        if (!IsTargetInventoryFull()) {
            /* ItemDropGetFX */
            BANKSET_H17();
            g_ram[RAM_soundqueue_pulseg0] = PulseG0_ItemDropGet;
            DisplayText_battle(0x8c);
            return;
        }
    }
}

/* Carry set: the party was wiped out (game over). */
static int B31_0ca3(void) {
    SavePlayerBattlers(0xc3);
    WaitXFrames_Min1(30);
    int c = RECONFIGURE_PARTY();
    if (!c) {
        restored_easyring_rewards(); /* MOTHER Restored: EXP and money scaled */
        BattleRewardsRoutine();
        c = 0;
    }
    B30_1977();
    for (uint8_t x = 0x3c; x; x--) {
        WaitNMI();
        if (Z(pad1_hold)) break;
    }
    PpuSync();
    B31_0ddf();
    RestorePalette();
    BANK_SWAP(0x60, BANK_CHR0000);
    g_hw.mirror = 0;
    Z(irq_count) = 0;
    Z(UNK_70) = 0;
    Z1(UNK_70) = 0;
    Z(enemy_group) = 0;
    g_ram[RAM_sram_mode] = 0;
    g_ram[RAM_post_nmi_callback] = 0;
    WaitNMI();
    return c;
}

/* ------------------------------------------------------------------ */
/* The battle swirl (B20_1630, bank $14 at $8000)                      */

static void B20_16b8(void) {
    if (Q(1) >= 20) {
        Z(nmi_data_offset) = 0;
        Z(new_animation_timer) = 1;
        PpuSync();
        Q(1) = 0;
    }
    CalculateNTAddr();
    const uint8_t x = (uint8_t)(Q(1) * 3);
    Q(2 + x) = Z(UNK_78);
    Q(3 + x) = Z(UNK_79);
    Q(4 + x) = 0;
    Q(5 + x) = 0;
    Q(1)++;
}

static void BattleCircle_Render(void) {
    const uint8_t hi = Z1(UNK_60), lo = Z(UNK_62);
    const uint8_t top = (lo <= 14) ? (uint8_t)(14 - lo) : 0;
    Z(ntbl_y) = top;
    Z(ntbl_x) = (uint8_t)(15 - hi);
    B20_16b8();
    uint8_t a = (uint8_t)(0x0f + lo);
    if (a >= 0x1e) a = 0x1d;
    Z(ntbl_y) = a;
    B20_16b8();
    Z(ntbl_x) = (uint8_t)(0x10 + hi);
    B20_16b8();
    Z(ntbl_y) = top;
    B20_16b8();
}

void B20_1641(void);
static void B20_1630(void) {
    if (Z(enemy_group) == (uint8_t)((CPU_BATTLE_A2 - CPU_BATTLES_START) / 10)) return;
    visible_enemies_swirl_begins(); /* the frames before were run unseen */
    BackupAndFillPalette(g_config.reduce_flashing ? 0x00 : 0x30); /* port option: grey, not white */
    RestoreAndUpdatePalette();
    Refresh_SpriteObjects();
    B20_1641();
}

/* B20_1641: the swirl without the white flash (also the lab flood). */
void B20_1641(void) {
    /* Visible enemies: while enemies are still walking in to join, the
     * swirl takes EarthBound's 120 frames (BATTLE_SWIRL_COUNTDOWN), ending
     * at its own pace once none are left coming (C0D5B0). */
    const uint32_t start = g_game_frames;
    unsigned steps = 0;
    while (steps < 256 && cpu_read((uint16_t)(CPU_Battle_circle + steps)) != 0xff) steps++;
    g_swirl_progress = 0; /* the renderer draws the swirl at full width */
    Q(0) = 7; /* PPU_WRITE_ADDRS */
    Q(1) = 0;
    Z(UNK_60) = 0;
    do {
        const uint8_t b = cpu_read((uint16_t)(CPU_Battle_circle + Z(UNK_60)));
        if (b == 0xff) break;
        Z1(UNK_60) = (uint8_t)(b >> 4);
        Z(UNK_62) = b & 0x0f;
        BattleCircle_Render();
        const uint8_t t = Z1(UNK_60);
        Z1(UNK_60) = Z(UNK_62);
        Z(UNK_62) = t;
        BattleCircle_Render();
        g_swirl_progress = Z(UNK_60) + 1;
        while (steps && visible_enemies_joining() && g_game_frames - start < 120u * (Z(UNK_60) + 1u) / steps)
            sched_wait_frame();
    } while (++Z(UNK_60));
    g_swirl_progress = 0x7fff;
    if (Q(1)) {
        Z(nmi_data_offset) = 0;
        Z(new_animation_timer) = 1;
    }
}

/* ---- Instant win on the field (EarthBound's) ----------------------- */

/* The battle as it was won (battle_instant_field), kept while the map
 * comes back: its battlers, the rewards counted, the item an enemy left. */
static uint8_t s_iw_battlers[0x100], s_iw_reward[5], s_iw_item;
static int s_iw_pending;

/* After an instant win (decided before the swirl, so the screen is still
 * the map's): the state a battle leaves (B31_0ca3's end), so the field
 * loop goes on as after one; the rewards are given there
 * (battle_instant_show). */
static void instant_rewards(void) {
    memcpy(s_iw_battlers, &g_ram[RAM_BATTLER], sizeof(s_iw_battlers));
    memcpy(s_iw_reward, &g_ram[BZ_REWARD], sizeof(s_iw_reward));
    s_iw_item = Z(enemy_group);
    Z(irq_count) = 0;
    Z(UNK_70) = 0;
    Z1(UNK_70) = 0;
    Z(enemy_group) = 0;
    g_ram[RAM_sram_mode] = 0;
    g_ram[RAM_post_nmi_callback] = 0;
    WaitNMI();
    s_iw_pending = 1;
}

int battle_instant_pending(void) { return s_iw_pending; }

/* game_reset: an instant win's box, or a level gained in silence, left
 * half-way. */
void battle_fixed_reset(void) {
    s_iw_pending = 0;
    s_mute = 0;
    s_quiet = 0;
}

/* The win on the map, as EarthBound's: a flash and a blow, the win music,
 * then the battle's own win message and B31_0ca3's rewards, their
 * messages (EXP, level and stats, PSI, the item) in the map's dialogue
 * box instead of the battle log, without the battle's party window. */
void battle_instant_show(void) {
    if (!s_iw_pending) return;
    s_iw_pending = 0;
    const uint8_t banks[2] = { g_ram[RAM_current_banks + BANK_PRG8000], g_ram[RAM_current_banks + BANK_PRGA000] };
    BackupAndFillPalette(g_config.reduce_flashing ? 0x00 : 0x30);
    WaitXFrames(3);
    RestoreAndUpdatePalette();
    BANKSWAP_L16(); /* the battle's sound table (battle_sfx, bank $16) */
    PlayBattleSFX(SFX_Crit);
    const uint8_t music = g_ram[RAM_current_music];
    ChangeMusic(0x05); /* b_win */
    memcpy(&g_ram[RAM_BATTLER], s_iw_battlers, sizeof(s_iw_battlers));
    memcpy(&g_ram[BZ_REWARD], s_iw_reward, sizeof(s_iw_reward));
    /* Won: BattleMain clears it as a battle starts, and none was fought. A
     * last one run from left it set, and BattleRewardsRoutine gave nothing. */
    g_ram[BZ_ENDTYPE] = 0;
    battle_field_text(1);
    s_mute = 1; /* only the party window; the messages go to the box */
    g_ram[ZP_printing_state] = 0;
    g_ram[BZ_ATK] = 0;
    DisplayText_battle(0x0d); /* PlayersWinRoutine's */
    SavePlayerBattlers(0xc3);
    if (!RECONFIGURE_PARTY()) {
        restored_easyring_rewards();
        Z(enemy_group) = s_iw_item;
        BattleRewardsRoutine();
        Z(enemy_group) = 0;
    }
    B30_1977();
    s_mute = 0;
    battle_field_text(0);
    BANK_SWAP(0x13, BANK_PRGA000);
    OINST_END();
    CLEAR_TEXTBOXES_ROUTINE();
    BANK_SWAP(banks[0], BANK_PRG8000);
    BANK_SWAP(banks[1], BANK_PRGA000);
    ChangeMusic(music);
}

int ENTERBATTLE(void) {
    BANKSET_H17();
    BANKSWAP_L16();
    /* Instant win: decided at the touch, as EarthBound's (no battle music,
     * no swirl), with the enemies in the battle by then. */
    if (battle_instant_field()) {
        visible_enemies_no_swirl();
        instant_rewards();
        return 0;
    }
    GetEnemyGroupPointer();
    uint8_t x = 0x2c;
    const uint8_t a = ind_rd(BZ_CHARA, 9) & 0xf0;
    if (a != 0x50) x = (uint8_t)(a >> 4);
    if (x != g_ram[RAM_current_music]) music_rumble_next_song(); /* port option: the battle starts */
    ChangeMusic(x);
    BANKSET_H14();
    B20_1630();
    BANKSWAP_L16();
    ClearSprites();
    ClearTilemaps();
    B31_0c65();
    BattleMain();
    return B31_0ca3();
}

/* Debug: M1_BATTLESWEEP=from-to (hex) prints those battle messages in the
 * map's dialogue as an instant win does, on the first step (with
 * M1_TEXTCHECK=1, the rows that go past the box are logged). */
void battle_text_sweep(void) {
    const char *e = getenv("M1_BATTLESWEEP");
    if (!e) return;
    unsigned from = 1, to = 0xfe;
    sscanf(e, "%x-%x", &from, &to);
    const uint8_t banks[2] = { g_ram[RAM_current_banks + BANK_PRG8000], g_ram[RAM_current_banks + BANK_PRGA000] };
    BANKSWAP_L16();
    battle_field_text(1);
    s_mute = 1;
    for (unsigned a = from; a <= to && a < 0xff; a++) {
        g_text_msg = 0x8000u | a;
        fprintf(stderr, "[bsweep] %02X\n", a);
        g_ram[ZP_printing_state] = 0;
        DisplayText_battle((uint8_t)a);
    }
    s_mute = 0;
    battle_field_text(0);
    BANK_SWAP(0x13, BANK_PRGA000);
    OINST_END();
    CLEAR_TEXTBOXES_ROUTINE();
    BANK_SWAP(banks[0], BANK_PRG8000);
    BANK_SWAP(banks[1], BANK_PRGA000);
    fprintf(stderr, "[bsweep] done\n");
}
