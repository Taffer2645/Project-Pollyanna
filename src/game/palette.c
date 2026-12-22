/* Palette fades, scroll and small screen effects (constant.asm
 * OT0_DefaultTransition .. DoHorizontalShake, B31_0ef0). */
#include "game/port.h"
#include "platform/config.h"
#include "game/field.h"
#include "game/sounds.h"

#define PQ(i) g_ram[RAM_palette_queue + (i)]
#define PB(i) g_ram[RAM_palette_backup + (i)]

void BackupPalette(void) {
    PpuSync();
    for (int x = 0x1f; x >= 0; x--) PB(x) = PQ(x);
}

void RestorePalette(void) {
    PpuSync();
    for (int x = 0x1f; x >= 0; x--) PQ(x) = PB(x);
}

/* B31_0eb5: queue a palette upload and wait `frames` frames (min 1). */
void B31_0eb5(uint8_t frames) {
    g_ram[RAM_nmi_queue] = 4; /* UPDATE_PALETTE */
    g_ram[RAM_nmi_queue + 1] = 0;
    Z(nmi_data_offset) = 0;
    Z(new_animation_timer) = 0x80;
    WaitXFrames_Min1(frames);
}

void UpdatePalette(void) { B31_0eb5(1); }

void RestoreAndUpdatePalette(void) {
    RestorePalette();
    UpdatePalette();
}

void LoadPalette(uint16_t addr) {
    ZW_SET(UNK_60, addr);
    PpuSync();
    for (int y = 0x1f; y >= 0; y--) PQ(y) = cpu_read((uint16_t)(addr + y));
    UpdatePalette();
}

void DarkenPalette(void) {
    for (int x = 0x0f; x >= 0; x--) {
        if (x == 0x0e) continue;
        PQ(x) = PQ(x) >= 0x10 ? (uint8_t)(PQ(x) - 0x10) : 0x0f;
    }
    UpdatePalette();
}

void FillPalette(uint8_t a) {
    for (int x = 0x1f; x >= 0; x--) PQ(x) = a;
    UpdatePalette();
}

void BackupAndFillPalette(uint8_t a) {
    BackupPalette();
    FillPalette(a);
}

void FillBackgroundColor(uint8_t a) {
    PpuSync();
    for (int x = 0x1c; x >= 0; x -= 4) PQ(x) = a;
    UpdatePalette();
}

/* B31_0e33: fade palette_queue toward palette_backup over 4 steps. */
static void B31_0e33(void) {
    for (uint8_t y = 5; y != 1; y--) {
        for (int x = 0x1f; x >= 0; x--) {
            const uint8_t q = PQ(x), b = PB(x);
            if (q == b) continue;
            const uint8_t diff = (uint8_t)(q - b);
            const int c = q >= b;
            uint8_t v;
            if (diff & 0x0f) {
                if ((b & 0x0f) < 0x0d) {
                    v = (uint8_t)((q & 0x30) | (b & 0x0f));
                    PQ(x) = v;
                    continue;
                }
                v = q >= 0x10 ? (uint8_t)(q - 0x10) : 0x0f;
            } else if (c) {
                v = q >= 0x10 ? (uint8_t)(q - 0x10) : 0x0f;
            } else {
                v = (uint8_t)(q + 0x10);
            }
            PQ(x) = v;
        }
        B31_0eb5(y);
    }
}

void B31_0e30(void) {
    PpuSync();
    B31_0e33();
}

/* Lighten from a solid colour back to the backup palette. */
void B31_0e21(uint8_t a) {
    PpuSync();
    for (int x = 0x1f; x >= 0; x--) PB(x) = a;
    B31_0e33();
}

void B31_0ddf(void) {
    for (uint8_t y = 5; y != 1; y--) {
        for (int x = 0x1f; x >= 0; x--)
            PQ(x) = PQ(x) >= 0x10 ? (uint8_t)(PQ(x) - 0x10) : 0x0f;
        B31_0eb5(y);
    }
}

void OT0_DefaultTransition(void) {
    BackupPalette();
    B31_0ddf();
}

void SetScroll(uint8_t x, uint8_t y) {
    PpuSync();
    Z(shift_x) = 0;
    Z(shift_y) = 0;
    Z(irq_count) = 0;
    Z(ram_PPUCTRL) &= 0xfc;
    Z(scroll_x) = x;
    Z(scroll_y) = y;
    WaitNMI();
}

void ResetScroll(void) { SetScroll(0, 0); }

void DoHorizontalShake(void) {
    PpuSync();
    if (g_config.screen_shake) Z(scroll_x) ^= 4; /* port option: can be off */
    WaitNMI();
}

void Refresh_SpriteObjects(void) {
    PpuSync();
    Z(UNK_E7) &= (uint8_t)~0x40;
    Z(shift_x) = 0;
    Z(shift_y) = 0;
    uint8_t x = 0;
    do {
        SPR_OBJ(x, 1) &= (uint8_t)~0x40;
        SPR_OBJ(x, 4) = 0;
        SPR_OBJ(x, 5) = 0;
        x = (uint8_t)(x + 8);
    } while (x);
}

/* Random poltergeist-style shake once story flags allow it. */
void B31_0ef0(void) {
    const uint8_t f = g_wram[RAM_event_flags - 0x6000 + 0x1f] & 0xf0;
    if (!f) return;
    Z(UNK_60) = (uint8_t)(f << 1);
    if (!(f & 0x80)) return;
    if (RNG_BYTE() & 0xc0) return;
    BackupPalette();
    DarkenPalette();
    for (int x = 10; x; x--) {
        g_ram[RAM_soundqueue_noise] = Noise_Junk;
        DoHorizontalShake();
    }
    RestoreAndUpdatePalette();
}

void PlayMusic(uint8_t a) {
    if (a != g_ram[RAM_current_music]) g_ram[RAM_soundqueue_track] = a;
    WaitNMI();
}

void ChangeMusic(uint8_t a) {
    if (a != g_ram[RAM_current_music]) g_ram[RAM_soundqueue_track] = a;
}
