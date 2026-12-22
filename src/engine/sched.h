#pragma once

/* The game's main program runs on its own thread as ordinary C, exactly as
 * the original main loop runs between NMIs. Whenever the ported code waits
 * for the next frame (WaitNMI, PpuSync, timer loops) it calls
 * sched_wait_frame(), which hands control back to the host. The host then
 * runs the ported NMI, renders and presents, and resumes the game thread.
 * Only one side runs at a time, so there is no shared-state racing and runs
 * are deterministic. */

#include <stdint.h>

typedef void (*GameMain)(void);

/* Frames the game thread has waited through (one per game frame). */
extern uint32_t g_game_frames;

int sched_start(GameMain main_fn);
/* Host side: run the game thread until it waits for the next frame.
 * Returns 0 if the game thread has exited. */
int sched_run_until_frame(void);
void sched_stop(void);

/* Game side. */
void sched_wait_frame(void);
/* Game side: called on the game thread after each frame's wait while set
 * (the port's rolling HP meter); not again while it runs. */
extern void (*g_frame_hook)(void);
/* Host side: the next time the game thread resumes it calls fn (which
 * does not return; game_reset). */
void sched_request_jump(void (*fn)(void));
