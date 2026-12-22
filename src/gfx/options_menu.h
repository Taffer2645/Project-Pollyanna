#pragma once
#include <stdint.h>

/* The port's Settings screen: an overlay drawn in the game's window style
 * while the game is paused. Opened with SELECT on the title and file
 * select (g_main_menu) or with the options key (Esc) at any time. */

void options_open(void);
/* The game's Setup command: the main Settings page, the game running
 * underneath while it waits. */
void options_open_setup(void);
/* Opens straight on a page. */
enum { OPTIONS_PAGE_GAMEPLAY = 1 };
void options_open_page(int page);
/* Pass on items's How many? for a shop item: 1..max; options_quantity
 * is the choice once closed (0: cancelled). */
void options_open_quantity(uint8_t item, unsigned unit_price, uint8_t max);
unsigned options_quantity(void);
/* The Unequip page for party member id (the State screen's Start). */
void options_open_unequip(uint8_t id);
int options_is_open(void);
/* A tap on the picture (g_fb pixels) while it is open: a row chosen (as
 * A), outside the window back (as B). */
void options_tap(float x, float y);
/* 1 once, after Quit game > Yes: the program should end. */
int options_take_quit(void);
/* The save file couldn't be written: "Failed" instead of "Saved". */
void options_save_failed(void);
/* 1 once, after Title screen > Yes: back to the title. */
int options_take_title(void);
/* Open on a page the game asked for (it waits, still running, for it to
 * close), rather than Esc's pause. */
int options_game_runs(void);
/* One tick of menu input (pad bits as in input.h). */
void options_update(uint8_t pad_pressed);
/* Drawn over the finished frame in g_fb. */
/* Returns 1 when it drew anything over the game (menus, notes). */
int options_draw(void);
/* Game text (font codes, ended by 0) in the game's font, at most max
 * characters. */
void options_draw_game_text(int x, int y, const uint8_t *s, int max);

/* title.c: 1 on the title, 2 on the file select (where the hint shows), 0 else. */
extern int g_main_menu;

/* The Settings screen's drawing, for the second screen (gfx/companion.c),
 * into g_dst: text (translated, as Settings shows it), as it is, the
 * cells it takes, a window of w x h tiles, one font tile, an item's name
 * (at most max characters). */
void options_ui_text(int x, int y, const char *s);
void options_ui_raw(int x, int y, const char *s);
int options_ui_cells(const char *s);
void options_ui_window(int x, int y, int w, int h);
/* Window flavour for the second screen: record its windows, then colour them. */
void options_ui_flavour_begin(void);
void options_ui_flavour_end(void);
void options_ui_flavour_box(int x, int y, int w, int h);
void options_ui_tile(int x, int y, uint8_t code);
/* The State page's melody marks: a note (learnt) or a dot. */
void options_ui_melody(int x, int y, int learnt);
void options_ui_item_name(int x, int y, uint8_t item, int max);
