/* Overworld screen transitions 2-7 and the landmine flash (overworld.asm
 * OT2_OnyxHook .. B19_1e0f), and the helpers they share with the Giegue
 * scenes (constant.asm B31_0087, B30_0e6d). */
#include "game/port.h"
#include "platform/config.h"
#include "game/field.h"
#include "game/sounds.h"
#include "game/ui_layer.h"
#include "game/battle.h"
#include <stdio.h>
#include <stdlib.h>

#define Q(i) g_ram[RAM_nmi_queue + (uint8_t)(i)]

void B19_1561(void);
void B20_1641(void);

/* B31_0087: place the party's SpriteObjects (1..) from the table at UNK_60:
 * 4 bytes per member (x, y, flags, sprite offset). */
void B31_0087(void) {
    BeginPartyObjectIteration();
    Z(UNK_36) = 4;
    Z(UNK_62) = 0;
    uint8_t x = 8;
    do {
        const uint8_t t = OBJ_RD(0);
        if (t && !(t & 0x80)) {
            uint8_t y = Z(UNK_62);
            SPR_OBJ(x, 2) = ind_rd(RAM_UNK_60, y++);
            SPR_OBJ(x, 3) = ind_rd(RAM_UNK_60, y++);
            Z1(UNK_62) = ind_rd(RAM_UNK_60, y++);
            const unsigned lo = (unsigned)ind_rd(RAM_UNK_60, y) + OBJ_RD(OBJM_SPRITE_BASE);
            SPR_OBJ(x, 6) = (uint8_t)lo;
            SPR_OBJ(x, 7) = (uint8_t)(OBJ_RD(OBJM_SPRITE_BASE + 1) + (lo >> 8));
            /* asl UNK_62+1 / ror a: flag bits 7 and 6 become the X and Y
             * 9th bits. */
            uint8_t f = Z1(UNK_62);
            SPR_OBJ(x, 0) = (uint8_t)((OBJ_RD(OBJM_TILES) & 0x3f) | (f & 0x80));
            f = (uint8_t)(f << 1);
            SPR_OBJ(x, 1) = (uint8_t)(0x38 | (f & 0x80));
            SPR_OBJ(x, 4) = 0;
            SPR_OBJ(x, 5) = 0;
            x = (uint8_t)(x + 8);
        }
        Z(UNK_62) = (uint8_t)(Z(UNK_62) + 4);
        NextEntity();
    } while (--Z(UNK_36));
}

/* B30_0eb2: one 64-byte PPU command (y = 9 read, 5 write) at ax. */
static void B30_0eb2(uint8_t lo, uint8_t hi, uint8_t cmd) {
    PpuSync();
    Q(3) = lo;
    Q(2) = hi;
    Q(0) = cmd;
    Q(1) = 64;
    Q(4 + 64) = 0;
    Z(nmi_data_offset) = 0;
    Z(new_animation_timer) = 0x80;
}

/* B30_0e6d: copy pattern bytes $0000-$03FF into nametable $2000 (the
 * whirlpool picture is stored as CHR data). */
void B30_0e6d(void) {
    uint16_t src = 0, dst = 0x2000;
    for (uint8_t n = 0x10; n; n--) {
        B30_0eb2((uint8_t)src, (uint8_t)(src >> 8), 9);
        B30_0eb2((uint8_t)dst, (uint8_t)(dst >> 8), 5);
        src = (uint16_t)(src + 0x40);
        dst = (uint16_t)(dst + 0x40);
    }
}

/* B19_1d3b: landmine / explosion flash. */
void B19_1d3b(void) {
    BackupPalette();
    g_ram[RAM_soundqueue_noise] = Noise_Bomb;
    /* Reduce flashing (port option): a steady grey instead of the strobe. */
    const int calm = g_config.reduce_flashing;
    for (uint8_t a = 0x14; a; a--) {
        FillPalette(calm ? 0x10 : 0x34);
        FillPalette(calm ? 0x10 : 0x38);
        FillPalette(calm ? 0x10 : 0x30);
    }
}

static void B19_1d34(void) {
    Z(fade_flag) = 0x20;
    OT0_DefaultTransition();
}

static void OT2_OnyxHook(void) {
    g_ram[RAM_soundqueue_pulseg0] = PulseG0_MagicantWarp;
    B31_0e21(0x34);
    /* US: the copy protection screen only runs once a check has failed
     * (UNK_6), which the port's checks never do. */
    if (Z(UNK_6)) fprintf(stderr, "[port] antipiracy screen requested (ShowAntipiracy)\n");
    WaitXFrames_Min1(60);
}

static void OT3_LabExplosion(void) {
    B19_1d3b();
    B19_1d34();
}

static void OT4_Whirlpool(void) {
    g_ram[RAM_soundqueue_noise] = Noise_Rocket;
    B31_0e21(0x11);
    ClearSprites();
    ResetScroll();
    /* The drain picture is a nametable; show it as one. */
    g_field_visible = 0;
    g_scene_fill = 16;
    g_scene_fill_from = 0;
    BANK_SWAP(0x5d, BANK_CHR1000);
    B30_0e6d();
    BANK_SWAP(0x5c, BANK_CHR1000);
    ZW_SET(temp_word, CPU_B19_1E1F);
    B31_0087();
    LoadPalette(CPU_DrainAnimation_Palette);
    for (uint8_t y = 0x16; y; y--) {
        for (uint8_t x = 8; x < 5 * 8; x = (uint8_t)(x + 8)) {
            PpuSync();
            SPR_OBJ(x, 5) = 1;
            /* Rotate 90 degrees clockwise; at the end of a turn go back
             * to facing up. */
            const int16_t d = (SPR_OBJ(x, 3) & 0x1f) ? 8 : -24;
            const uint16_t p = (uint16_t)((SPR_OBJ(x, 6) | (SPR_OBJ(x, 7) << 8)) + d);
            SPR_OBJ(x, 6) = (uint8_t)p;
            SPR_OBJ(x, 7) = (uint8_t)(p >> 8);
        }
        Z(new_animation_timer) = 8;
    }
    ClearSprites();
    OT0_DefaultTransition();
    WaitXFrames_Min1(90);
}

static void OT5_Flood(void) {
    FillBackgroundColor(0x11);
    g_ram[RAM_soundqueue_noise] = Noise_Thunder;
    Refresh_SpriteObjects();
    uint8_t x = 8;
    for (int y = 7; y >= 0; y -= 2) {
        SPR_OBJ(x, 5) = cpu_read((uint16_t)(CPU_EVE_Fling + y));
        SPR_OBJ(x, 4) = cpu_read((uint16_t)(CPU_EVE_Fling + y - 1));
        x = (uint8_t)(x + 8);
    }
    BANK_SWAP(0x14, BANK_PRG8000); /* BANKSET_H14 */
    B20_1641();
    BackupAndFillPalette(0x11);
    WaitXFrames_Min1(90);
}

static void B19_1e0f(void) {
    B19_1d34();
    PlayMusic(0xff);
    WaitXFrames_Min1(90);
    B19_1561();
}

void OverworldTransitionIntepreter(void) {
    /* Debug: M1_TRANSITION=n plays transition n at the first door. */
    static int calls;
    if (getenv("M1_TRANSITION") && ++calls == 2) /* 1 is the boot's fade */
        Z(fade_type) = (uint8_t)atoi(getenv("M1_TRANSITION"));
    const uint8_t t = Z(fade_type);
    Z(fade_type) = 0;
    switch (t) {
    case 0: OT0_DefaultTransition(); break;
    case 1: /* OT1_Stairs */
        g_ram[RAM_soundqueue_noise] = Noise_Stairs;
        OT0_DefaultTransition();
        break;
    case 2: OT2_OnyxHook(); break;
    case 3: OT3_LabExplosion(); break;
    case 4: OT4_Whirlpool(); break;
    case 5: OT5_Flood(); break;
    case 6: B19_1d34(); break;
    case 7: B19_1e0f(); break;
    default:
        /* The table has 8 entries; larger values jump into code after it. */
        fprintf(stderr, "[port] transition %d out of range\n", t);
        OT0_DefaultTransition();
        break;
    }
}
