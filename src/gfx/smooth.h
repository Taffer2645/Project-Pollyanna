#pragma once
#include <stdint.h>
#include "gfx/render.h"

/* Smooth motion (the Frame rate option). The game still runs at 60.1 Hz;
 * each game frame, render_game_frame also records the field as a layer
 * and the sprites as separate pieces. Between two game frames, video.c
 * draws the field and each piece at positions interpolated between the
 * last two frames (one frame behind), at the display's rate. Frames with
 * windows, the swirl, menus or notes are not layered and are shown as
 * they are. */

#define SM_MARGIN 16                       /* field layer border, pixels */
#define SM_MAX_PIECES 320
#define SM_FIELD_W (FB_MAX_W + 2 * SM_MARGIN)
#define SM_FIELD_H (FB_H + 2 * SM_MARGIN)

typedef struct SmPiece {
    int16_t x, y;      /* top-left in the picture, pixels */
    uint8_t id;        /* object it belongs to (0 = none: not interpolated) */
    uint8_t ord;       /* n-th piece of that object */
    uint8_t behind;    /* behind the background */
    uint32_t px[64];   /* 8x8 ARGB, alpha 0 = transparent */
} SmPiece;

typedef struct SmFrame {
    int ok;            /* layered (else show the plain frame) */
    int w;             /* picture width when recorded */
    uint16_t vx, vy;   /* world units (4 per pixel) of the picture's top-left */
    uint32_t backdrop;
    unsigned gen;      /* changes with every recorded frame */
    int n;
    SmPiece p[SM_MAX_PIECES];
    /* Per object id: its sprite's position (9-bit screen), when known. */
    uint8_t has_anchor[256];
    uint8_t party[256];    /* the object is a party member (area $FF) */
    int16_t ax[256], ay[256];
    uint32_t field[SM_FIELD_W * SM_FIELD_H]; /* stride SM_FIELD_W, alpha 0 = backdrop */
} SmFrame;

/* Set by the host: render_game_frame records the layers. */
extern int g_smooth_capture;
/* The frame just rendered got overlays (menus, notes): show it plainly. */
void smooth_invalidate(void);
const SmFrame *smooth_cur(void);
/* M1_SMOOTH_STATS: recorded frames, and why frames were not layered
 * (no field, window cells, swirl, rendering off, overlays, too many pieces). */
enum { SMS_FRAMES, SMS_NOFIELD, SMS_WINDOW, SMS_SWIRL, SMS_MASK, SMS_OVERLAY, SMS_PIECES, SMS_COUNT };
extern unsigned g_sm_stats[SMS_COUNT];
const SmFrame *smooth_prev(void);
