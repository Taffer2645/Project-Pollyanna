#pragma once
#include <stdint.h>

/* Tap (or click) to walk (port only): a touch or a click on the field
 * walks the party there, round walls and trees (a path over the map's
 * 16x16 cells); held down, the party follows the finger. Tapping a person
 * or a thing walks up to it and talks to it or checks it (the Talk
 * button's request); a door or stairs, into it. While a window waits (a
 * message, a menu) a tap is A. Keys or a gamepad take over at once. */

/* Set by the field loop each pass: the party is free to walk (no menu,
 * message, script or transition). */
extern int g_walk_ready;

enum { TAP_DOWN, TAP_MOVE, TAP_UP };
/* A pointer on the game's picture, in its pixels (g_fb). */
void tap_walk_pointer(int what, float x, float y);
/* Per game frame (input): the pad bits walking there needs now; real
 * buttons pressed (any) end it. */
uint8_t tap_walk_pad(uint8_t real_pad);
void tap_walk_cancel(void);
