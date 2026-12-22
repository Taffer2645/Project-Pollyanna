#pragma once
#include <stdint.h>

/* Menu cursor and arithmetic (menu.c). */
uint8_t Mult8x8(uint8_t a, uint8_t x, uint8_t *hi);
void Mult16x8(void);
void Mult24x8(void);
void B31_113d(void);
void B31_11a4(void);
void B31_0f7c(void);
void B31_0f4b(void);
void B31_0f3f(void);
void PRINT_CURR_CHOICER(void);
void B31_10b0(uint8_t a);
uint8_t WAIT_CLOSE_MENU(void);
/* A tap at x, y on the game's screen (the 256-wide picture's pixels) while
 * a menu waits for a choice (g_menu_waiting): on a choice, the cursor goes
 * there and A is pressed; outside every window, B. 0 when no menu waits. */
int menu_tap(int x, int y);
/* Per frame (tap_walk_pad): a tap carried on to the next menu. */
void menu_tap_frame(void);
/* The waiting menu's rows, in screen tiles (first, last); 0 if none. */
int menu_rows(int *y0, int *y1);

/* The original Setup screen's rows (commands.c), for the port's Settings:
 * row 0 B, 1 START, 2 SELECT button function (State, Map, Run), 3 fight
 * message speed (1-5). Values are indexes of the row's choices; get
 * returns -1 when the saved preference matches none. */
int setup_choice_count(int row);
/* Unequip (commands.c): take off slot 0-3 (weapon, coin, ring, pendant)
 * of member id. 0 done, 1 no room in Goods, 2 nothing worn there. */
int UnequipSlot(uint8_t id, int slot);
int setup_choice_get(int row);
void setup_choice_set(int row, int i);
/* The Message speed setting (g_config.message_speed) outside a game: its
 * choice, or a new game's when it is unset; and putting it into the game
 * just loaded or started. Not MOTHER (Japan), whose file select sets
 * each save's speed. */
int message_speed_setting(void);
void message_speed_apply(void);
