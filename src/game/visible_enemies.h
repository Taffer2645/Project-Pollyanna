#pragma once
#include <stdint.h>

/* Visible enemies (port option, EarthBound Features): random battles are
 * replaced by enemies on the map, as in EarthBound. See visible_enemies.c
 * for the rules and the EarthBound routines they follow. */

/* Battle start initiative (EarthBound's swirls): set when an enemy is
 * touched, read by the battle's first round and the swirl. */
enum { INITIATIVE_NORMAL, INITIATIVE_PARTY, INITIATIVE_ENEMIES };
extern int g_battle_initiative;

int visible_enemies_on(void);
/* The 16x16 map cell at field pixel x, y (the party's: player_x / 4 +
 * 136, player_y / 4 + 120): open ground; a door, stairs or hole. */
int field_cell_open(double x, double y);
int field_cell_door(double x, double y);
/* Not solid, not every quarter blocked: the party can get into it (a
 * room's slanting wall leaves part of a cell). */
int field_cell_passable(double x, double y);
/* game_reset. */
void visible_enemies_reset(void);
/* Host side, once per game frame: spawning, movement, despawning,
 * contact, blinking. */
void visible_enemies_frame(void);
/* Field loop hooks (as scripting.h's). */
void visible_enemies_area(void);
void visible_enemies_pause(void);
void visible_enemies_step(int free_walk);
/* Field loop, before the buttons: a touched enemy's battle starts this
 * step (sets enemy_group). Returns 1 when it did. */
int visible_enemies_take_battle(void);
/* 1 once, when the Repel Ring sent a group away with its last charge. */
int visible_enemies_take_repel_break(void);
/* An enemy touched the party and the battle swirl has not begun yet. */
int visible_enemies_touch_pending(void);
/* B20_1630, the swirl, begins (with its white flash). */
void visible_enemies_swirl_begins(void);
/* Enemies are still walking in to join (the swirl waits for them). */
int visible_enemies_joining(void);
void visible_enemies_battle_end(int lost);
/* render_game_frame: the enemies over the field, under windows. */
void visible_enemies_draw(int off, uint16_t cx, uint16_t cy);
/* After the swirl: the enemies in the coming battle, over it. */
void visible_enemies_draw_front(int off, uint16_t cx, uint16_t cy);
/* End of render_game_frame: this frame's enemies to the video, hidden
 * where something was drawn over them. */
void visible_enemies_finish(void);
/* An instant win, decided before the swirl: those on their way to join
 * stay out of it. */
void visible_enemies_no_swirl(void);
/* The party is blinking after a battle and hidden this frame. */
int visible_enemies_party_hidden(void);
