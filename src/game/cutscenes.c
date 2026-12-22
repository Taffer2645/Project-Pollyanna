/* Script cutscenes from the US antipiracy bank ($19): the Live House show
 * (Livehouse_Antipiracy) and the tombstone crystal (Tombstone_AntiPiracy),
 * with the ROM checksums they run first. */
#include "game/port.h"
#include "platform/config.h"
#include "game/field.h"
#include "game/text.h"
#include "rom/rom.h"
#include <stdio.h>

static uint8_t b19(uint16_t a) { return prg8(0x19, a); }

/* ValidateBanks / ValidateBanks2_Useless: 16-bit sums of whole PRG banks.
 * A mismatch shows the copy protection screen on the NES; the port only
 * reports it (a patched ROM). */
static void validate_banks(uint16_t table) {
    for (uint16_t t = table; !(b19(t) & 0x80); t = (uint16_t)(t + 3)) {
        const uint8_t bank = b19(t);
        unsigned sum = 0;
        for (unsigned i = 0; i < 0x2000; i++) sum += prg8(bank, i);
        const uint8_t hi = (uint8_t)(sum >> 8), lo = (uint8_t)sum;
        if (b19((uint16_t)(t + 1)) != hi || b19((uint16_t)(t + 2)) != lo) {
            fprintf(stderr, "[port] ROM bank $%02X checksum differs (patched ROM?)\n", bank);
            return;
        }
    }
}

/* ---------------------------------------------------------------- */
/* Live House                                                        */

static void movespr(uint8_t x) {
    PpuSync();
    const uint16_t p = (uint16_t)((SPR_OBJ(x, 6) | (SPR_OBJ(x, 7) << 8)) + ZW(UNK_60));
    SPR_OBJ(x, 6) = (uint8_t)p;
    SPR_OBJ(x, 7) = (uint8_t)(p >> 8);
}

static void zerovel(uint8_t x) { SPR_OBJ(x, 4) = 0; SPR_OBJ(x, 5) = 0; }

static void LIVEHOUSE_setupParty(uint16_t d) {
    ZW_SET(UNK_60, d);
    for (uint8_t x = 8; x < 4 * 8; x = (uint8_t)(x + 8)) {
        movespr(x);
        Z(new_animation_timer) = 0x30;
    }
    PpuSync();
    Z(new_animation_timer) = 0x30;
}

/* One dance step for every SpriteObject 1..31: frame +4 while the party
 * (1..3) moves by UNK_64, stop, frame back. */
static void B25_07bb(void) {
    ZW_SET(UNK_60, 4);
    for (unsigned x = 8; x < 256; x += 8) {
        movespr((uint8_t)x);
        if (x < 4 * 8) { SPR_OBJ(x, 4) = Z(UNK_64); SPR_OBJ(x, 5) = Z1(UNK_64); }
        else zerovel((uint8_t)x);
    }
    Z(new_animation_timer) = 2;
    for (unsigned x = 8; x < 256; x += 8) { PpuSync(); zerovel((uint8_t)x); }
    Z(new_animation_timer) = 0x16;
    ZW_SET(UNK_60, 0xfffc);
    for (unsigned x = 8; x < 256; x += 8) movespr((uint8_t)x);
    Z(new_animation_timer) = 0x18;
}

static void LIVEHOUSE_domotion(uint8_t vx, uint8_t vy) {
    Z(UNK_64) = vx;
    Z1(UNK_64) = vy;
    B25_07bb();
    B25_07bb();
}

static void LIVEHOUSE_domotionStop(void) { LIVEHOUSE_domotion(0, 0); }
static void LIVEHOUSE_domotionStopTwice(void) { LIVEHOUSE_domotionStop(); LIVEHOUSE_domotionStop(); }

static void LIVEHOUSE_setmotion(uint8_t y) {
    do {
        LIVEHOUSE_domotion(b19((uint16_t)(CPU_LIVEHOUSE_motions + y)),
                           b19((uint16_t)(CPU_LIVEHOUSE_motions + y + 1)));
        y = (uint8_t)(y + 2);
    } while (y & 7);
}

void OINST_DoLiveHouse_impl(void) {
    if (!VER_JP) validate_banks(CPU_Bank_Checksum); /* MOTHER has no check */
    Refresh_SpriteObjects();
    PlayMusic(0xff);
    WaitXFrames_Min1(60);
    g_ram[RAM_soundqueue_track] = 0x23;
    LIVEHOUSE_setupParty(0xfff8);
    LIVEHOUSE_setupParty(16);
    LIVEHOUSE_domotionStopTwice();
    LIVEHOUSE_domotionStopTwice();
    LIVEHOUSE_setmotion(0);
    LIVEHOUSE_setmotion(8);
    LIVEHOUSE_setmotion(0);
    LIVEHOUSE_setmotion(8);
    LIVEHOUSE_domotionStopTwice();
    LIVEHOUSE_setmotion(0x10);
    LIVEHOUSE_setmotion(0x18);
    LIVEHOUSE_setmotion(0x10);
    LIVEHOUSE_setmotion(0x18);
    PpuSync();
    WaitXFrames_Min1(96);
    LIVEHOUSE_setmotion(0);
    LIVEHOUSE_setmotion(8);
    LIVEHOUSE_setmotion(0);
    LIVEHOUSE_domotionStop();
    WaitXFrames_Min1(120);
}

/* ---------------------------------------------------------------- */
/* Tombstone                                                         */

void OINST_DoTombstone_impl(void) {
    validate_banks(CPU_Bank_Checksum_2);
    Z(UNK_2C) = 0;
    CLEAR_TEXTBOXES_ROUTINE();
    BANK_SWAP(0x6a, BANK_CHR0800);
    PpuSync();
    /* Shift SpriteObjects 0..27 up by four to make room for the sparkles. */
    for (int x = 28 * 8 - 1; x >= 0; x--)
        g_ram[RAM_SPRITE_OBJECTS + 4 * 8 + x] = g_ram[RAM_SPRITE_OBJECTS + x];
    for (int x = 4 * 8 - 1; x >= 0; x--)
        g_ram[RAM_SPRITE_OBJECTS + x] = b19((uint16_t)(CPU_tombstone_spritedata + x));
    /* The tombstone's screen position: (object - (player + $60/$A4)) / 4. */
    const uint8_t sx = (uint8_t)((uint16_t)(OBJ_RD16(OBJM_XPOS) - (uint16_t)(ZW(player_x) + 0x60)) >> 2);
    const uint8_t sy = (uint8_t)((uint16_t)(OBJ_RD16(OBJM_YPOS) - (uint16_t)(ZW(player_y) + 0xa4)) >> 2);
    ZW_SET(UNK_60, (uint16_t)((OBJ_RD16(OBJM_XPOS) - (uint16_t)(ZW(player_x) + 0x60)) >> 2));
    ZW_SET(UNK_64, (uint16_t)((OBJ_RD16(OBJM_YPOS) - (uint16_t)(ZW(player_y) + 0xa4)) >> 2));
    for (int i = 0; i < 4; i++) { SPR_OBJ(i * 8, 2) = sx; SPR_OBJ(i * 8, 3) = sy; }
    Z(new_animation_timer) = 90;
    BackupAndFillPalette(g_config.reduce_flashing ? 0x10 : 0x30); /* port option: grey, not white */
    PpuSync();
    /* Sparkles off, the crystal in their place. */
    SPR_OBJ(0, 4) = 0;
    SPR_OBJ(0, 5) = 0;
    SPR_OBJ(8, 0) = 0;
    SPR_OBJ(16, 0) = 0;
    SPR_OBJ(24, 0) = 0;
    SPR_OBJ(0, 2) = sx;
    SPR_OBJ(0, 3) = sy;
    SPR_OBJ(0, 6) = (uint8_t)CPU_SPRITEDEF_TOMBSTONE_CRYSTAL;
    SPR_OBJ(0, 7) = (uint8_t)(CPU_SPRITEDEF_TOMBSTONE_CRYSTAL >> 8);
    Z(new_animation_timer) = 1;
    RestoreAndUpdatePalette();
    WaitXFrames_Min1(60);
}
