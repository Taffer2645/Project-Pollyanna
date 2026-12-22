#pragma once
#include <stdint.h>

/* Running: Fixed (an option). Vanilla running (holding B with the
 * Setup button mode) halves the step time of the whole field, so the NPCs
 * walk twice as fast too. With Fixed, the party still runs, but each
 * wandering or spinning NPC only takes a new step every other running
 * step (the step in between finishes its move) and its sprite moves at
 * walking pace.
 *
 * run_begin_pass: once per field pass, after the run button is read
 * (UNK_1F = 1 when running). Letting go while NPCs are halfway through a
 * move runs one more step, so they end on their tiles. */
void run_begin_pass(void);
/* This pass: fixed running in effect. */
extern int g_run_fixed_active;
/* SpriteObjects slots (offset / 8) of the slowed NPCs. */
extern uint32_t g_run_slow_sprites;
/* Object types that walk or spin on their own. */
int run_slow_type(uint8_t type);

/* Run button: Toggle (an option): B, SELECT and START presses since the
 * field loop last read them (ReadPads adds them every frame). */
extern uint8_t g_run_presses;

/* Per object slot (0-43): an NPC that moved on a running step is halfway
 * through it. run_npc_step returns 1 when this pass only finishes the
 * move (and clears the mark), else marks the slot and returns 0 (tick). */
int run_npc_step(int slot);
void run_npc_clear(int slot);
