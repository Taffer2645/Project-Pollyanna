#pragma once
#include <SDL3/SDL.h>

int video_init(const char *title, int headless);
/* 1: CRT draws through Lola Retro; 0: its simpler version (lola_why says why). */
int video_lola_ok(void);
void video_shutdown(void);
/* The game's window (NULL headless). */
SDL_Window *video_window(void);
/* Recompute the internal framebuffer width from the window and settings. */
void video_update_layout(void);
/* A new window size takes effect here, before a game frame is run: the
 * frame shown until then keeps the width it was drawn at. */
void video_apply_resize(void);
/* alpha: how far the display is between the last two game frames (0-1),
 * for smooth motion; ignored otherwise. */
void video_present(float alpha);
void video_toggle_fullscreen(void);
void video_set_fullscreen(int on);
void video_set_vsync(int on);
/* Re-apply the VSync setting. */
void video_apply_vsync(void);
/* Window size as a multiple of the 240-line picture (windowed only). */
void video_set_window_scale(int scale);
void video_handle_event(const SDL_Event *e);
/* A point in the window (SDL's window coordinates) on the game's picture,
 * in its pixels (g_fb); 0 when it is outside it. */
int video_point_to_fb(float wx, float wy, float *fx, float *fy);
/* Pictures drawn over the game picture at the window's resolution (the
 * visible enemies: their battle pictures, smaller): px is w x h ARGB,
 * shown over the NES-pixel rectangle (x, y, dw, dh) of the frame,
 * mirrored when flip. Set by the game for each frame it draws; kept until
 * the next. */
typedef struct VideoSprite {
    const uint32_t *px;
    int w, h;
    float x, y, dw, dh;
    int flip;
    int key;   /* the same thing from frame to frame (0: none), for smooth motion */
} VideoSprite;
enum { VIDEO_MAX_SPRITES = 12 };
void video_set_sprites(const VideoSprite *s, int n);
/* Save the current framebuffer as a BMP (with the sprites above, at 3x). */
int video_screenshot(const char *path);
