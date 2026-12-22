#pragma once
#include <stdint.h>

/* Widescreen: NPCs of neighbouring map areas (margin_npcs.c). */

/* After the game's object pass (end of B30_1e99), on the game thread. */
void margin_npcs_step(void);
/* B30_1e99 just initialised slot `index` for the current area. */
void margin_npcs_handoff(uint8_t index);

typedef struct MarginPiece {
    int x, y;            /* relative to the 4:3 view's top-left */
    uint8_t tile, attr;
    uint8_t page;        /* NPC CHR page for $0800, 0 = live */
    uint8_t id;          /* which NPC (smooth motion), never 0 */
} MarginPiece;
/* Sprite pieces of the shadow NPCs for a camera at cam_x/cam_y (world
 * units of the 4:3 view's top-left). */
int margin_npcs_pieces(MarginPiece *out, int max, uint16_t cam_x, uint16_t cam_y);

extern unsigned g_margin_frame;

/* objects.c: per object slot (0-43), 1 once ticked since InitializeObject
 * (until then its sprite pointer is the slot's previous object's). */
extern uint8_t g_obj_ticked[44];

/* render.c: the map at an object's position is another (blacked-out) map. */
int field_point_blanked(uint16_t ox, uint16_t oy);
