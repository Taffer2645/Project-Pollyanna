#pragma once
#include <stdint.h>

/* Game frame of the last autosave (0: none yet), for the "Saved" note. */
extern volatile uint32_t g_autosave_frame;

/* A new area was entered or a battle won: save at the next safe moment. */
void autosave_note_event(void);
/* Once per field loop pass; safe = the player is walking freely. */
void autosave_field_tick(int safe);
/* Saving from Settings: allowed only if the party was walking freely when
 * Settings opened (autosave_can_save_now, asked then); autosave_save_now
 * saves as Dad's phone does (checked: already asked) and returns 1. */
int autosave_can_save_now(void);
int autosave_save_now(int checked);
/* The object at CPU address p in object bank `bank` is one that calls Dad. */
int autosave_is_phone(uint8_t bank, uint16_t p);
