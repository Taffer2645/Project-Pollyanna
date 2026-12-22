#pragma once
#include <stdint.h>

/* NmiHandler (constant.asm) and what it calls, run once per frame by the
 * host between game-thread slices. */
void nmi_handler(void);
/* The music step alone (the port's Settings pause). */
void nmi_music_only(void);

/* Pieces drawn by SpriteObjectsToOam this frame with their full position.
 * The NES only shows pieces whose 9-bit X/Y is on screen and at most 64 of
 * them; the native renderer draws all of these. */
typedef struct NativeSprite {
    int16_t x, y;       /* screen position relative to the 256x240 view */
    uint8_t tile, attr; /* tile in the sprite pattern table, OAM attributes */
    uint8_t object;     /* SpriteObject index (0..31) */
} NativeSprite;

#define MAX_NATIVE_SPRITES 512
extern NativeSprite g_native_sprites[MAX_NATIVE_SPRITES];
extern int g_native_sprite_count;
/* The list built on the previous NMI: what is on screen this frame,
 * matching the OAM copied at the start of this NMI. */
extern NativeSprite g_native_sprites_shown[MAX_NATIVE_SPRITES];
extern int g_native_sprites_shown_count;

/* CHR banks in effect from a scanline on (set by the frame's IRQs). */
typedef struct IrqSplit {
    int scanline;
    uint8_t chr[6];
    int32_t vaddr; /* PPUADDR written by the handler (new scroll), or -1 */
    /* MOTHER (Japan)'s menu letters: on the span_lines lines after the
     * split, the background tiles fetched in slots span_k0[i]..span_k1[i]
     * (8-pixel slots from the left of the picture) read CHR $1400-$17FF
     * from span_bank. span_n = 0: none. */
    uint8_t span_n, span_bank, span_lines;
    uint8_t span_k0[2], span_k1[2];
} IrqSplit;
/* Set by an IRQ handler for the split being recorded (irq_jp.c). */
extern IrqSplit g_irq_span;
/* An IRQ handler set PPUADDR mid-frame (rendering continues from there). */
void irq_write_ppuaddr(uint16_t v);
#define IRQ_MAX_SPLITS 16
extern IrqSplit g_irq_splits[IRQ_MAX_SPLITS];
extern int g_irq_split_count;
/* CHR banks at the top of the frame (before its IRQs). */
extern uint8_t g_frame_chr[6];
/* 1: this NMI skips the sound driver (fast-forward keeps the sound at
 * normal speed; main.c). */
extern int g_music_hold;
/* 1: fast-forward is on this frame (4 game frames per real frame). */
extern int g_fast_forward;
/* Real time in quarter game frames: 4 a game frame, 1 under fast-forward
 * (main.c). For what should keep its speed under fast-forward. */
extern uint32_t g_real_quarters;
#define REAL_FRAMES() (g_real_quarters >> 2)

/* Game-side waits. */
void WaitNMI(void);
void PpuSync(void);
void WaitXFrames(uint8_t x);
void WaitXFrames_Min1(uint8_t x);

/* Shared OAM helpers. */
void ClearOam(uint8_t x);
void ClearSprites(void);

/* Pad state fed by the platform layer before each NMI. */
extern uint8_t g_nmi_pad1, g_nmi_pad2;

