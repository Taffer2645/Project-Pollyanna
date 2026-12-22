#pragma once
#include <stdint.h>
#include <SDL3/SDL.h>

/* On-screen controls for touch screens (port only): a D-pad, A, B, Start,
 * Select, Talk, Turbo and Menu drawn over the picture. Settings >
 * Controls > Touch controls: Auto shows them when the screen is touched
 * (from the start on Android) and hides them when a gamepad or the
 * keyboard is used; On always; Off never. A touch that isn't on one, and
 * the mouse's clicks, go to tap to walk (game/tap_walk.h); a right click
 * is B. */
void touch_handle_event(const SDL_Event *e);
/* The pad bits and ACT_* actions the fingers hold now. */
void touch_state(uint8_t *pad, uint32_t *actions);
/* Draws the controls over a w x h output (pixels); nothing when hidden. */
void touch_draw(SDL_Renderer *r, int w, int h);
