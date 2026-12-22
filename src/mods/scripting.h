#pragma once
#include <stdint.h>

/* Mod scripts (port feature): a mod folder may hold a Lua script
 * (main.lua, or `script = ...` in mod.ini) that adds mechanics through
 * the `game` API documented in docs/MODDING.md. Scripts run sandboxed
 * (no files, no OS) in one Lua state, each mod in its own environment.
 * The game calls in at fixed points; nothing here runs unless a mod with
 * a script is turned on. */

/* Loads and runs a mod's script once (from mods_apply). Returns NULL, or
 * why it failed for Settings (until the next call). */
const char *scripting_load(const char *mod_name, const char *dir, const char *script_path);
int scripting_active(void);

/* game_reset: drops actors and queued actions; mods get "reset". */
void scripting_reset(void);
/* Host side, once per game frame (game_tick): "frame" while the party is
 * free to walk, and actor animation. */
void scripting_frame(void);
/* Field loop: the party goes to another area (its map is not loaded yet:
 * no actors are drawn), and it was entered. */
void scripting_leave_area(void);
void scripting_area(void);
/* Field loop, every step after the step animation: input, menus and
 * scripts may follow, so actors stop until scripting_step says the party
 * walks freely again. */
void scripting_pause(void);
/* Field loop, every step before the battle check: "step", touches, and
 * the queued battle and messages when free_walk. */
void scripting_step(int free_walk);
/* The random encounter roll chose `group` (DoWalkingStep): returns the
 * group to fight, 0 for none. */
uint8_t scripting_encounter(uint8_t group);
void scripting_battle_start(uint8_t group);
void scripting_battle_end(uint8_t group, int lost);
/* KillTargetInY: an enemy (enemies.txt's number) fell; a script may
 * change what it gives. */
void scripting_enemy_defeated(uint8_t enemy, unsigned *exp, unsigned *money);
/* render_game_frame: actors over the field, under windows. off: the
 * picture's left margin; cx, cy: the field camera (world units). */
void scripting_draw(int off, uint16_t cx, uint16_t cy);
