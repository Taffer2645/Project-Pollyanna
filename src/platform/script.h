#pragma once
#include <stdint.h>

/* Test scripts drive the port without a human, mirroring the recomp
 * harness so the two can be run side by side. One command per line:
 *   WAIT n | HOLD btn | RELEASE btn | SCREENSHOT path | EXIT [code]
 *   KEY name (one key-press event, SDL key name without spaces)
 *   SIZE2 w h | SCREENSHOT2 path | TAP2 x y | DRAG2 x0 y0 x1 y1 | WHEEL2 x y dy
 *     (the second screen, gfx/companion.h, in its own pixels)
 * btn = A B SELECT START UP DOWN LEFT RIGHT, or RUN / TALK / OPTIONS (those controls). */

int script_load(const char *path);
int script_active(void);
/* Runs commands due this tick. Returns the scripted pad bits; sets *quit
 * and *exit_code when the script ends the run. */
uint8_t script_tick(int *quit, int *exit_code);
/* The RUN / TALK / OPTIONS controls the script holds (input.h ACT_ bits). */
uint32_t script_actions(void);
