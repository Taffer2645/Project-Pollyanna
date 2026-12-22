#pragma once
#include <stdint.h>

/* Software framebuffer at the game's internal resolution. Width follows the
 * window aspect (256 for 4:3 up to ~512); height is the NES 240 lines. */
#define FB_MAX_W 640
#define FB_H 240

typedef struct Framebuffer {
    int w, h;
    uint32_t px[FB_MAX_W * FB_H]; /* ARGB8888 */
} Framebuffer;

extern Framebuffer g_fb;

/* Where the overlays (Settings, the map, their text) draw: the frame,
 * g_fb, unless the second screen (gfx/companion.h) is being drawn. */
typedef struct DrawTarget { uint32_t *px; int w, h; } DrawTarget;
extern DrawTarget g_dst;
static inline void draw_to_frame(void) { g_dst = (DrawTarget){ g_fb.px, g_fb.w, g_fb.h }; }
/* The NES colours as ARGB (gfx/nes_palette.c), set by nes_palette_apply. */
enum { NES_PALETTE_ORIGINAL, NES_PALETTE_NTSC, NES_PALETTE_SONY, NES_PALETTE_MONITOR, NES_PALETTE_RGB, NES_PALETTE_SOFT, NES_PALETTE_COUNT };
extern uint32_t g_nes_rgb[64];
/* The window flavour's colour for the port's own windows; 0 with Plain. */
uint32_t render_flavour_rgb(void);
void nes_palette_apply(int palette);

/* Draw the current frame: native field, the game's nametable drawing
 * (windows, text) and sprites. */
void render_game_frame(void);
/* The field pixel (as game/visible_enemies.h's) at the frame's top left
 * in the last frame drawn; 0 when it showed no field. */
int render_field_view(double *x0, double *y0);
/* The same frame's field camera (world units, field_camera): it scrolls
 * smoothly through each step, as the party's own position does not. */
int render_field_camera(uint16_t *cx, uint16_t *cy);
/* Whether the game drew a window (its nametable layer) at x, y of the
 * 256 x 240 screen; with an item's windows on the second screen, theirs. */
int render_ui_at(int x, int y);
/* Where render_second_windows put the screen's 0, 0 in its picture. */
void render_second_offset(int *ox, int *oy);
/* The windows of an item used from the second screen (engine/hw.h
 * divert): drawn into px (w x h) over a darkened page, centred below
 * line top. 0 when there are none. */
int render_second_windows(uint32_t *px, int w, int h, int top);
