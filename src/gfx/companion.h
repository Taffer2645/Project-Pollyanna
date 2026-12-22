#pragma once
#include <stdint.h>

/* The second screen (port option, Settings > Graphics > Second screen):
 * what a second monitor, or a dual-screen handheld's other screen, shows
 * beside the game. Three pages, picked from tabs along the top:
 *
 * - Map: the new map (gfx/world_map.c) of the party's place, following
 *   the party; dragged with the mouse or a finger, zoomed with the slider
 *   on the right or the mouse wheel.
 * - State: each member's stats, and the EXP still needed for the next
 *   level (B30_1b40's formula).
 * - Goods: each member's items and what they wear. Tapping an item offers
 *   the Goods menu's Use, Eat, Give, Drop and Look; the action runs in the
 *   game as if chosen through its command window, when the party could
 *   open it (overworld.h GoodsRequest).
 *
 * It is drawn by the port into its own picture, in the game's window
 * style, at a size the window chooses: the shorter side 240 pixels, as
 * the game's picture (the window shows it at the game's scale, smoothed
 * the same "sharp bilinear" way). */

enum { COMPANION_MAX = 640 };

/* Draws it into px (w x h, ARGB, w and h at most COMPANION_MAX). */
void companion_draw(uint32_t *px, int w, int h);

/* Input, in its pixels (of the last size drawn). */
enum { COMPANION_DOWN, COMPANION_MOVE, COMPANION_UP };
void companion_pointer(int what, float x, float y);
/* The mouse wheel at x,y: dy > 0 zooms in. */
void companion_wheel(float x, float y, float dy);

/* Debug and tests: the page shown (0 Map, 1 State, 2 Goods). */
void companion_set_page(int page);
/* Whether it is worth drawing again on this game frame: the map (it
 * glides) and an item's windows each frame, the other pages every third
 * frame or straight after a touch. */
int companion_wants_frame(uint32_t frame);
