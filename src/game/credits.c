/* The US ending credits (credits.asm, bank $1A at $A000): a byte-code
 * script that loads pictures, palettes, sprites and text, with the music
 * from the credits engine (bank $1B, see audio/music.c). */
#include "game/port.h"
#include "mods/mods.h"
#include "game/field.h"
#include "game/text.h"
#include "game/battle.h"
#include "game/ui_layer.h"
#include "engine/hw.h"

#define Q(i) g_ram[RAM_nmi_queue + (uint8_t)(i)]
#define LOOP_COUNT g_ram[RAM_UNK_47]

static uint16_t s_pc; /* UNK_40 */

static uint8_t arg(uint8_t y) { return cpu_read((uint16_t)(s_pc + y)); }

static uint8_t credits_cmd_fade_out(void) {
    OT0_DefaultTransition();
    ClearSprites();
    ClearTilemaps();
    return 1;
}

static uint8_t credits_cmd_delay(void) {
    uint8_t x = arg(1);
    do {
        PpuSync();
        Z(new_animation_timer) = 1;
    } while (--x);
    return 2;
}

/* Wait for one of the buttons in the argument. */
static uint8_t credits_cmd_unk2(void) {
    Z(pad1_forced) = 0;
    const uint8_t mask = arg(1);
    while (!(Z(pad1_forced) & mask)) WaitNMI();
    Z(pad1_forced) = 0;
    return 2;
}

static uint8_t credits_cmd_load_tilesets(uint8_t y) {
    BANK_SWAP(arg(++y), BANK_CHR1000);
    BANK_SWAP(arg(++y), BANK_CHR1400);
    BANK_SWAP(arg(++y), BANK_CHR0000);
    BANK_SWAP(arg(++y), BANK_CHR0800);
    return (uint8_t)(y + 1);
}

static uint8_t credits_cmd_set_alltilesets(void) {
    BANK_SWAP(arg(1), BANK_CHR1800);
    BANK_SWAP(arg(2), BANK_CHR1C00);
    return credits_cmd_load_tilesets(2);
}

/* 05 / 06: rows of tile (or attribute) bytes, $20 (or 8) apart. */
static uint16_t credits_cmd_write_rows(uint8_t step) {
    Z(UNK_43) = step;
    PpuSync();
    Q(0) = 5; /* PPU_WRITE */
    Z(UNK_42) = arg(4);
    Q(1) = arg(3);
    Q(2) = arg(2);
    Q(3) = arg(1);
    uint16_t y = 5;
    for (;;) {
        uint8_t x = 0;
        do {
            Q(4 + x) = cpu_read((uint16_t)(s_pc + y));
            y++;
            x++;
        } while (x != Q(1));
        Q(4 + x) = 0;
        Z(nmi_data_offset) = 0;
        Z(new_animation_timer) = 0x80;
        if (!--Z(UNK_42)) return y;
        PpuSync();
        const uint16_t a = (uint16_t)(((Q(2) << 8) | Q(3)) + Z(UNK_43));
        Q(3) = (uint8_t)a;
        Q(2) = (uint8_t)(a >> 8);
    }
}

static uint8_t credits_cmd_set_palette(void) {
    PpuSync();
    for (int x = 0x0f; x >= 0; x--) {
        g_ram[RAM_palette_queue + x] = arg((uint8_t)(x + 1));
        g_ram[RAM_palette_queue + 0x10 + x] = cpu_read((uint16_t)(CPU_credits_generic_sprite_pal + x));
    }
    for (int i = 0x10; i < 0x20; i += 4) g_ram[RAM_palette_queue + i] = g_ram[RAM_palette_queue];
    Q(0) = 4; /* UPDATE_PALETTE */
    Q(1) = 0;
    Z(nmi_data_offset) = 0;
    Z(new_animation_timer) = 0x80;
    return 0x11;
}

static uint8_t credits_cmd_init_sprite(void) {
    PpuSync();
    const uint8_t slot = arg(1);
    const uint8_t x = (uint8_t)(slot << 3);
    SPR_OBJ(x, 1) = slot & 0x80; /* SPRITE_OBJECT_OFFSCREEN_Y_DIR */
    SPR_OBJ(x, 0) = arg(2);
    SPR_OBJ(x, 2) = arg(3);
    SPR_OBJ(x, 3) = arg(4);
    uint16_t def = (uint16_t)(arg(5) | (arg(6) << 8));
    /* Bug fix: Minnie's sprite in the ending had the wrong palette;
     * MOTHER Restored uses the definition at $8910 instead. */
    if (mod_on(MOD_RESTORED_FIXES) && s_pc == 0xaf29 && def == CPU_SPRITEDEF_CREDITS_UNK30)
        def = CPU_SPRITEDEF_CHARSLOT1_RR + 0x10;
    SPR_OBJ(x, 6) = (uint8_t)def;
    SPR_OBJ(x, 7) = (uint8_t)(def >> 8);
    SPR_OBJ(x, 4) = 0;
    SPR_OBJ(x, 5) = 0;
    return 7;
}

static uint8_t credits_cmd_move_sprite(void) {
    PpuSync();
    const uint8_t x = (uint8_t)(arg(1) << 3);
    const uint16_t p = (uint16_t)((SPR_OBJ(x, 6) | (SPR_OBJ(x, 7) << 8)) + (arg(2) | (arg(3) << 8)));
    SPR_OBJ(x, 6) = (uint8_t)p;
    SPR_OBJ(x, 7) = (uint8_t)(p >> 8);
    SPR_OBJ(x, 4) = arg(4);
    SPR_OBJ(x, 5) = arg(5);
    return 6;
}

static uint8_t credits_cmd_clear_sprite(void) {
    PpuSync();
    SPR_OBJ((uint8_t)(arg(1) << 3), 0) = 0;
    return 2;
}

static uint8_t credits_cmd_draw_text(void) {
    Z(tilepack_ptr) = arg(1);
    Z(text_id) = arg(2);
    Z(ntbl_x) = 2;
    Z(ntbl_y) = 0x13;
    Z(UNK_70) = 0x1c;
    Z(UNK_71) = 0;
    for (;;) {
        GetTextData();
        if (!DrawTilepackClear()) break;
        if (!ind_rd(RAM_tilepack_ptr, 0)) break;
    }
    /* Attribute bytes $23E9.. (two rows) to $FF. */
    PpuSync();
    Q(0) = 8; /* PPU_FILL */
    Q(1) = 7;
    Q(3) = 0xe9;
    Q(2) = 0x23;
    Q(4) = 0xff;
    Q(5) = 0;
    for (uint8_t x = 2;;) {
        Z(nmi_data_offset) = 0;
        Z(new_animation_timer) = 0x80;
        if (!--x) break;
        PpuSync();
        const uint16_t a = (uint16_t)(((Q(2) << 8) | Q(3)) + 8);
        Q(3) = (uint8_t)a;
        Q(2) = (uint8_t)(a >> 8);
    }
    return 3;
}

static uint8_t credits_cmd_draw_text_xy(void) {
    Z(tilepack_ptr) = arg(1);
    Z(text_id) = arg(2);
    Z(ntbl_x) = arg(3);
    Z(ntbl_y) = arg(4);
    Z(UNK_70) = 0;
    Z(UNK_71) = 0;
    GetTextData();
    DrawTilepackClear();
    return 5;
}

void Credits_Entry(void) {
    WaitXFrames_Min1(120);
    credits_cmd_fade_out();
    PpuSync();
    g_hw.mirror = 0; /* MIRROR = 0 */
    Z(irq_count) = 0;
    Z(UNK_E7) &= (uint8_t)~0x40;
    Z(shift_x) = 0;
    Z(shift_y) = 0;
    Z(ram_PPUCTRL) &= 0xfc;
    Z(scroll_x) = 0x10;
    Z(scroll_y) = 8;
    PlayMusic(0xff);
    Z(music_bank) = BANK_CreditsMusic_Tick;
    WaitNMI();
    g_field_visible = 0;
    g_scene_fill = 0;
    s_pc = CPU_Credits_Script;
    for (;;) {
        const uint8_t cmd = arg(0);
        uint16_t y;
        switch (cmd) {
        case 0x00: for (;;) WaitNMI(); /* the end: the game stops here */
        case 0x01: y = credits_cmd_delay(); break;
        case 0x02: y = credits_cmd_unk2(); break;
        case 0x03: y = credits_cmd_fade_out(); break;
        case 0x04: y = credits_cmd_load_tilesets(0); break;
        case 0x05: y = credits_cmd_write_rows(0x20); break;
        case 0x06: y = credits_cmd_write_rows(8); break;
        case 0x07: y = credits_cmd_set_palette(); break;
        case 0x08: s_pc = (uint16_t)(arg(1) | (arg(2) << 8)); continue;
        case 0x09: y = credits_cmd_init_sprite(); break;
        case 0x0A: y = credits_cmd_move_sprite(); break;
        case 0x0B: PlayMusic(arg(1)); y = 2; break;
        case 0x0C: BANK_SWAP(arg(1), BANK_CHR0800); y = 2; break;
        case 0x0D: y = credits_cmd_set_alltilesets(); break;
        case 0x0E: LOOP_COUNT = arg(1); y = 2; break;
        case 0x0F:
            if (--LOOP_COUNT) { s_pc = (uint16_t)(arg(1) | (arg(2) << 8)); continue; }
            y = 3;
            break;
        case 0x10: y = credits_cmd_clear_sprite(); break;
        case 0x11: y = credits_cmd_draw_text(); break;
        case 0x12: y = credits_cmd_draw_text_xy(); break;
        case 0x13: RestoreAndUpdatePalette(); y = 1; break;
        default:
            /* The table has $14 entries; the script never goes past it. */
            for (;;) WaitNMI();
        }
        s_pc = (uint16_t)(s_pc + y);
    }
}
