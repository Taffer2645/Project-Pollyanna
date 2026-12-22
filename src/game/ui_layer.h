#pragma once
/* The game draws windows, text and full-screen pictures into the NES
 * nametables. The port keeps those writes (engine/hw.c marks every
 * nametable byte the game writes) and draws them over the native field.
 * The field itself is never written to the nametables in the port, so a
 * full field redraw (STORE_COORDINATES) clears the marks. */

void ui_layer_clear(void);

/* Set while the field is on screen. */
extern int g_field_visible;

/* The battle swirl's progress (Battle_circle entries done), drawn by the
 * renderer at full width; -1 when none is running. */
extern int g_swirl_progress;

/* Widescreen: full-screen pictures whose edges are a texture continue
 * into the margins. Set by the scene, cleared by the next field, battle
 * or credits.
 *  > 0: repeat each line's outermost g_scene_fill pixels (the whirlpool;
 *       256, the whole line: Giegue's ground); lines above g_scene_fill_from repeat only their
 *       last pixel (thin lines run on straight);
 *  < 0: tile the picture's most common -g_scene_fill square cell over the
 *       margins (the town map's graph paper);
 *  0:   plain margins. */
extern int g_scene_fill, g_scene_fill_from;
/* 1: the fill shows even with Cutscenes: Default (the intro's lines). */
extern int g_scene_fill_always;
