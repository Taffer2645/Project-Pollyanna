/* Giegue's cliff scenes before and after the last battle (title.asm
 * GiegueIntro .. GiegueGeneric, bank $14 at $8000). The cliff and the
 * mothership are nametable rows stored in CHR, copied to WRAM $6000 and
 * streamed to the nametables as the ship rises; a raster IRQ (B31_0dcb)
 * keeps the cliff still below line $9F. */
#include "game/port.h"
#include "platform/config.h"
#include "game/field.h"
#include "game/sounds.h"
#include "game/title.h"
#include "game/ui_layer.h"
#include "engine/nmi.h"
#include "game/menu.h"
#include "game/text.h"

#define Q(i) g_ram[RAM_nmi_queue + (uint8_t)(i)]

void B31_0087(void);
void Credits_Entry(void);

/* B31_0dcb (IRQ): rendering continues from VRAM $241F (the cliff). */
void B31_0dcb(void) { irq_write_ppuaddr(0x241f); }

/* B20_188f: queue map row `a` (two tile rows, 64 bytes, plus its 8
 * attribute bytes) from WRAM to nametable `ntb` ($20 or $24). Rows past
 * the 4 loaded pages are blank. */
static void B20_188f(uint8_t a, uint8_t ntb) {
    Z(UNK_62) = ntb;
    uint8_t x = 0;
    while (a >= 0x0f) { a = (uint8_t)(a - 0x0f); x++; }
    Z(UNK_6E) = (uint8_t)(a << 2);
    /* txa / lsr / ror / ror: x's low two bits to bits 7-6. */
    Z(UNK_60) = (uint8_t)((((x & 3) << 6) & 0xc0) | Z(UNK_6E));
    uint8_t hi = 6;
    for (int i = 0; i < 4; i++) {
        const uint8_t c = Z(UNK_60) >> 7;
        Z(UNK_60) = (uint8_t)(Z(UNK_60) << 1);
        hi = (uint8_t)((hi << 1) | c);
    }
    Z1(UNK_60) = hi;
    Z1(UNK_64) = (uint8_t)(hi | 3);
    Z(UNK_64) = (uint8_t)((Z(UNK_6E) & 0x38) | 0xc0);
    PpuSync();
    Q(0) = 5; /* PPU_WRITE */
    Q(1) = 0x40;
    Q(0x44) = 5;
    Q(0x45) = 8;
    Q(2) = (uint8_t)((Z1(UNK_60) & 3) | Z(UNK_62));
    Q(3) = Z(UNK_60);
    Q(0x46) = (uint8_t)((Z1(UNK_64) & 3) | Z(UNK_62));
    Q(0x47) = Z(UNK_64);
    for (int y = 0x3f; y >= 0; y--) Q(4 + y) = x >= 4 ? 0 : ind_rd(RAM_UNK_60, (uint8_t)y);
    for (int y = 7; y >= 0; y--) Q(0x48 + y) = x >= 4 ? 0 : ind_rd(RAM_UNK_64, (uint8_t)y);
    Q(0x50) = 0;
    Z(nmi_data_offset) = 0;
}

static void B20_188d(uint8_t a) { B20_188f(a, 0x24); }

static void B20_1883(uint8_t a, uint8_t x) {
    Z(UNK_6A) = x;
    B20_188d(a);
    Z(new_animation_timer) = 0x80;
}

/* B20_183d: scroll the ship view a line (down for arg %11, up for %10),
 * streaming in a new map row at each 16-line boundary. */
static void B20_183d(void) {
    const uint8_t f = Z1(UNK_6C);
    if (!(f & 0x80)) return;
    uint8_t a;
    int carry;
    if (f & 0x40) {
        PpuSync();
        uint8_t x = Z(UNK_6A);
        if (!(Z(scroll_y) & 0x0f)) {
            x--;
            if (x < 5) return;
            B20_1883(x, x);
        }
        carry = Z(scroll_y) >= 1;
        a = (uint8_t)(Z(scroll_y) - 1);
    } else {
        PpuSync();
        uint8_t x = Z(UNK_6A);
        if (((Z(scroll_y) & 0x0f) ^ 0x0f) == 0) {
            x++;
            if (x >= 0x3c) return;
            B20_1883((uint8_t)(x + 10), x);
        }
        carry = Z(scroll_y) + 0x11 > 0xff;
        a = (uint8_t)(Z(scroll_y) + 0x11);
    }
    /* Keep scroll_y in 0..$EF. */
    if (!carry) a = (uint8_t)(a - 0x10);
    Z(scroll_y) = a;
}

/* GiegueCommandInterpreter: 2-byte commands (frames, flags) until 0. */
static void GiegueCommandInterpreter(uint16_t ptr) {
    ZW_SET(UNK_68, ptr);
    uint8_t y = 0;
    Z1(UNK_6A) = 0;
    for (;;) {
        const uint8_t len = ind_rd(RAM_UNK_68, y);
        if (!len) return;
        Z(UNK_6C) = len;
        y++;
        const uint8_t f = ind_rd(RAM_UNK_68, y);
        Z1(UNK_6C) = f;
        y++;
        if (f & 0x20) Z1(UNK_6A) = (uint8_t)((Z1(UNK_6A) << 1) | 1);
        if (f & 3) {
            /* Reduce flashing (port option): no lightning flash. */
            FillBackgroundColor(g_config.reduce_flashing ? 0x0f : cpu_read((uint16_t)(CPU_GiegueCliff_BGFlash + (f & 3))));
            WaitNMI();
            FillBackgroundColor(0x0f);
        }
        do {
            WaitNMI();
            uint8_t a = Z1(UNK_6A);
            int roll = 1;
            if (!a) {
                a = Z(UNK_6C) & 3;
                if (a) roll = 0;
            }
            if (roll) {
                for (int8_t n = (int8_t)(a >> 1); n >= 0; n--) B20_183d();
            }
            if (((uint8_t)(Z(UNK_6C) << 2) & Z1(UNK_6C)) & 4) {
                if (g_config.screen_shake) Z(scroll_x) ^= 2; /* shake (port option: can be off) */
                g_ram[RAM_soundqueue_noise] = Noise_RocketLand;
            }
        } while (--Z(UNK_6C));
    }
}

static void B20_198b(void) {
    int a = Z(UNK_6A) + 11;
    for (;;) {
        B20_188d((uint8_t)a);
        Z(new_animation_timer) = 0x80;
        a--;
        if (a < 0 || (uint8_t)a < Z(UNK_6A)) return;
    }
}

static void LoadGiegueCliffTiles(uint8_t a) {
    B30_0e08(0x6000, a);
    B30_0e08(0x6800, (uint8_t)(a + 2));
}

static void GiegueGeneric(uint8_t a) {
    /* The cliff is a nametable picture. */
    g_field_visible = 0;
    /* The cliff's ground, wrapped around: the rocks its edges cut in half
     * are whole across the seam. */
    g_scene_fill = 256;
    g_scene_fill_from = 0x9f; /* above it the ship's arms run on straight */
    Z(UNK_6A) = a;
    PlayMusic(0x0b);
    SetScroll(0xfc, (uint8_t)(a << 4)); /* B20_19a3 */
    ClearSprites();
    PpuSync();
    for (int x = 2 * 8 - 1; x >= 0; x--)
        g_ram[RAM_SPRITE_OBJECTS + 8 * 8 + x] = cpu_read((uint16_t)(CPU_GiegueCliff_Sprites + x));
    ZW_SET(UNK_60, CPU_GiegueCliff_PartyPos);
    B31_0087();
    LoadGiegueCliffTiles(0x54);
    BankswitchCHRFromTable(CPU_GiegueCliff_CHR);
    Z(new_animation_timer) = 1;
    for (int y = 4; y >= 0; y--) {
        B20_188f((uint8_t)y, 0x20);
        Z(new_animation_timer) = 0x80;
    }
    B20_198b();
    for (int x = 3; x >= 0; x--)
        g_ram[RAM_irq_pointers + x] = cpu_read((uint16_t)(CPU_Giegue_IRQ_Routines + x));
    Z(irq_count) = 0x9f;
    for (int x = 0x1f; x >= 0; x--)
        g_ram[RAM_palette_backup + x] = cpu_read((uint16_t)(CPU_GiegueCliff_BGPal + x));
    B31_0e30();
}

void GiegueIntro(void) {
    BANK_SWAP(0x14, BANK_PRG8000); /* BANKSET_H14 */
    B31_0e21(0x38);
    GiegueGeneric(5);
    GiegueCommandInterpreter(CPU_GiegueCommandIntro1); /* rise + flash */
    PlayMusic(0xff);
    WaitXFrames_Min1(180);
    BackupAndFillPalette(0x0f);
    Z(irq_count) = 0;
    LoadNamingScreen2();
    InitPartyObjects();
}

/* MOTHER (Japan) has no credits engine: after the ship leaves, the party
 * on the cliff, the staff roll scrolling down the cliff picture (B20_19f2
 * until row $34), the sprites gone and the end tiles $E0-$EE written one
 * by one; then it stays there (@INFLOOP). */
static void GiegueOutro_jp(void) {
    PlayMusic(0x2d);
    WaitXFrames_Min1(0xef);
    for (int x = 8; x < 5 * 8; x += 8) {
        PpuSync();
        const uint16_t def = (uint16_t)(g_ram[RAM_SPRITE_OBJECTS + x + 6] | g_ram[RAM_SPRITE_OBJECTS + x + 7] << 8);
        g_ram[RAM_SPRITE_OBJECTS + x + 6] = (uint8_t)(def + 0x10);
        g_ram[RAM_SPRITE_OBJECTS + x + 7] = (uint8_t)((def + 0x10) >> 8);
        Z(new_animation_timer) = 0x78;
    }
    WaitXFrames_Min1(240);
    Z(UNK_6A) = 0;
    LoadGiegueCliffTiles(0x4c);
    /* The player's name for the roll (temp_playerName, $6E48). */
    for (int x = 0;; x++) {
        const uint8_t c = W(player_name + x);
        g_wram[0x6e48 - 0x6000 + x] = c;
        if (!c || x >= 0x20) break;
    }
    BankswitchCHRFromTable(CPU_Credits_CHR);
    B20_198b();
    PpuSync();
    SetScroll(0xfc, (uint8_t)(Z(UNK_6A) << 4)); /* B20_19a3 */
    do {
        GiegueCommandInterpreter(CPU_B20_19f2);
        WaitXFrames_Min1(9);
    } while (Z(UNK_6A) < 0x34);
    WAIT_CLOSE_MENU();
    for (int x = 7 * 8; x >= 0; x -= 8) {
        PpuSync();
        g_ram[RAM_SPRITE_OBJECTS + x] = 0;
    }
    Z(new_animation_timer) = 0x3c;
    Z(ntbl_x) = 0x0a;
    Z(ntbl_y) = 0x10;
    for (uint8_t t = 0xe0; t < 0xef; t++) {
        AddTileViaNMI(t);
        Z(ntbl_x)++;
        WaitXFrames_Min1(2);
    }
    for (;;) WaitNMI(); /* @INFLOOP: the end */
}

void GiegueOutro(void) {
    BANK_SWAP(0x14, BANK_PRG8000); /* BANKSET_H14 */
    GiegueGeneric(0x0e);
    GiegueCommandInterpreter(CPU_GiegueCommandOutro1); /* 3... 2... 1... */
    PlayMusic(0xff);
    GiegueCommandInterpreter(CPU_GiegueCommandOutro2); /* rumble */
    g_ram[RAM_soundqueue_noise] = Noise_Rocket;
    g_ram[RAM_soundqueue_pulseg1] = PulseG1_DimensionSlip;
    GiegueCommandInterpreter(CPU_GiegueCommandOutro3); /* blast off */
    if (VER_JP) { GiegueOutro_jp(); return; }
    BANK_SWAP(BANK_Credits_Entry, BANK_PRGA000);
    Credits_Entry();
}
