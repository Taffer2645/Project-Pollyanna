#pragma once
#include <SDL3/SDL.h>
#include <stdint.h>

/* The second screen's window (gfx/companion.h), open while Settings >
 * Graphics > Second screen is on and there are two displays or more: on
 * a display other than the game's. Closing it turns the setting off; F11
 * with it in front makes it fill its display. On Android it is a Presentation on
 * the other display instead (android/.../SecondScreen.java), touched
 * rather than clicked. */

/* Per displayed frame: opens or closes it to match the setting, and draws
 * and shows it. */
void second_window_frame(void);
/* 1 when it can open: two displays or more. Settings
 * shows the option only then. */
int second_window_available(void);
/* Its events (the pointer over it, closing it): 1 when the event was its
 * own and the game should not see it. */
int second_window_event(const SDL_Event *e);
/* The Fullscreen key: 1 when it was for this window (it is in front). */
int second_window_toggle_fullscreen(void);
void second_window_shutdown(void);

/* Headless tests (platform/script.c): the picture at the test size
 * (default 427x240), drawn now. */
const uint32_t *second_window_test_draw(int *w, int *h);
void second_window_test_size(int w, int h);
