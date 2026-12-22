#pragma once
#include <stdint.h>

/* Battery RAM ($6000-$7FFF, the .srm format emulators and the recomp use). */
/* 1 loaded; 0 no such file; -1 the file ends too soon: what it has is loaded. */
int game_load_sram(const char *path);
int game_save_sram(const char *path);
/* A save slot differs from the file as last read or written. */
int game_sram_changed(void);
/* The game wrote a save slot (Game_Begin, Erase); the host writes the
 * battery file at the end of the frame. */
void game_sram_written(void);
int game_take_sram_written(void);
/* Save slot (1-3) the debug boot continues from; 0 boots to the title. */
void game_set_boot_slot(int slot);

void game_init(void);
void game_shutdown(void);
/* One 60Hz frame: run the game until it waits for the next frame, then
 * the frame interrupt (NMI). */
void game_tick(void);
/* Draw the current state into g_fb. */
void game_render(void);

/* Game thread only: jmp Reset_Vector (back to the title screen). */
void game_reset(void);

/* Saved after the next render (used by test scripts). */
void game_request_screenshot(const char *path);

