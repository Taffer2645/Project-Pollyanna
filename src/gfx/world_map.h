#pragma once
#include <stdint.h>

/* The world map (port option, Settings > Gameplay > Map: New): a map of
 * the region the party is in, drawn from the game's own map data, in
 * place of the original town map. */

/* Opens it and waits until it is closed (the game's frames run, paused). */
/* Returns 0 when there is no map of the place (world_map.c MAX_MAP_ROOMS). */
int world_map_run(void);
/* game_reset: the title screen came from inside it. */
void world_map_reset(void);
/* Draws it over the frame while it is open; 1 if it did. */
int world_map_draw(void);


/* The second screen's map (gfx/companion.c), apart from the one Select
 * opens (its own view; the same picture). */
/* Per frame: builds the map of the party's place when the party has left
 * the one built (at most once a second, and only on the field; on a
 * thread). 1 when there is a map to show, 0 none, -1 still building. */
int world_map_track(void);
/* Waits for a build still running (before the program ends). */
void world_map_track_stop(void);
/* Changes each time it builds a map (a new place). */
int world_map_generation(void);
/* The map's size, and the party on it, in map pixels (4 game pixels). */
void world_map_size(int *w, int *h);
void world_map_party(float *x, float *y);
/* Draws it into g_dst's rectangle x,y,w,h: map pixel cx,cy in the
 * middle, `scale` screen pixels per map pixel. */
void world_map_draw_view(int x, int y, int w, int h, float cx, float cy, float scale);
