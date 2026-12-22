#pragma once
#include <stdint.h>

/* An enemy's battle picture, decoded from the ROM as the battle draws it
 * (battle.c B23_028a, BattleMain), for showing it outside a battle (the
 * port's visible enemies, mod scripts). Reads only the ROM. */
enum { ENEMY_ART_MAX = 64 };

/* The first enemy of battle group `group` (BATTLE_* entry): its picture in
 * px (ARGB, ENEMY_ART_MAX x ENEMY_ART_MAX, transparent where the backdrop
 * shows), cropped to w x h. Returns 0 when the group shows no enemy. */
int enemy_art_for_group(uint8_t group, uint32_t *px, int *w, int *h);
/* The same for the group's n-th enemy shown at the start (0-3, in the
 * group's order, skipping called-in ones). */
int enemy_art_member(uint8_t group, int n, uint32_t *px, int *w, int *h);
/* How many enemies the group shows at the start, and the n-th one's id
 * (-1 if none). */
int enemy_group_count(uint8_t group);
int enemy_group_member(uint8_t group, int n);
