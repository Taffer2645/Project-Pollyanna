#pragma once
#include <stddef.h>
#include <stdint.h>

/* The info bar (game/info_bar.c): a line about the highlighted entry of
 * the menu waiting for a choice. Returns 1 and fills out when there is
 * one. */
int info_bar_text(char *out, size_t n);
/* Arrow glyphs in that text: better, worse, the same. */
#define INFO_UP   "\x05"
#define INFO_DOWN "\x06"
#define INFO_SAME "\x07"

/* Set by menu.c while its cursor waits for a choice. */
extern int g_menu_waiting;
/* The member the State screen shows (commands.c). */
extern uint8_t g_state_member;
