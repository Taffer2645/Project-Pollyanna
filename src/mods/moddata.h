#pragma once
#include <stddef.h>
#include <stdint.h>

/* Mods as readable files: the game's enemies, items, dialogue, graphics
 * and map as text files and PNGs in a mod's folder (docs/MODDING.md),
 * written from the player's ROM by --export-data and read back over it
 * when the mod is on. Lua scripts change the same data (scripting.c).
 * US ROM only. Every layout here is the disassembly's:
 *  - enemies: enemy_stats.asm's enemy_struct (STATS_START, 32 bytes each);
 *  - items: items.asm's ItemEntry (ItemTable, 8 bytes each);
 *  - names: the strings the tables point at (PRG0, $8000-$9FFF);
 *  - dialogue: MSG_pointerList's far addresses into CHR $20000-$3FFFF,
 *    in fontmap.asm's characters and text commands;
 *  - graphics: CHR, 8KB banks of 512 2bpp tiles;
 *  - map: map.h's chunk grid, sectors, chunks and metatiles. */

typedef struct TextCommand {
    const char *name;
    int n;
    uint8_t b[5];
} TextCommand;

/* src/generated/mod_text_us.c (tools/gen_modtext.py). */
extern const int g_msg_count, g_enemy_count, g_item_count, g_battle_count, g_psi_count;
extern const char *const g_msg_name[];
extern const char *const g_song_name[64]; /* by the number a song plays as */
extern const unsigned char g_text_code[128];
extern const TextCommand g_text_cmd[];
extern const int g_text_cmd_count;

/* While mods load: the ROM before any mod, which data files compare
 * with; the ROM as the patches so far leave it, without what data files
 * and scripts changed: a name may be as long as it is in that; and the
 * ROM with every patch that is on, those still to come too: new text
 * stays out of what they use. */
void moddata_begin(const uint8_t *orig, const uint8_t *bare, const uint8_t *patched);
void moddata_end(void);
/* A folder holds data files (the tables' files, text.txt, graphics/,
 * map/). */
int moddata_present(const char *dir);
/* Applies a folder's data files to g_rom: each entry that differs from
 * orig (the ROM before any mod) is written. Returns NULL, or a short
 * reason for Settings (until the next call) with the details on stderr. */
const char *moddata_apply(const char *dir, const uint8_t *orig);
/* --export-data: writes every data file from g_rom into dir. */
int moddata_export(const char *dir, char *msg, size_t msg_len);

/* For scripts (game.enemy and the rest). The tables (enemies.txt,
 * items.txt, battles.txt, psi.txt, growth.txt, characters.txt): */
enum { MD_ENEMY, MD_ITEM, MD_BATTLE, MD_PSI, MD_GROWTH, MD_CHAR, MD_TABLES };
/* Numbers md_first .. md_first + md_count - 1; the heading word. */
int md_count(int table);
int md_first(int table);
const char *md_table_head(int table);
int md_field_count(int table);
const char *md_field_name(int table, int f);
int md_field_find(int table, const char *name);
/* A field from the live image; md_set returns NULL or why not. */
long md_get(int table, int id, int f);
const char *md_set(int table, int id, int f, long v);
/* The name string (at most as long as the game's, or a patch's). */
void md_name(int table, int id, char *out, size_t n);
const char *md_set_name(int table, int id, const char *s);
/* Dialogue: a message by number or name (-1: none), written as text.txt
 * has it: the last line's break may be left out, and {end} says there is
 * none. */
int md_msg_find(const char *s);
void md_message(int id, char *out, size_t n);
const char *md_set_message(int id, const char *s);
/* One 8x8 tile of an 8KB CHR bank (0-31), 64 pixels of 0-3. */
void md_tile(int bank, int tile, uint8_t px[64]);
void md_set_tile(int bank, int tile, const uint8_t px[64]);
/* The map's chunk at chunk column cx, row cy (32-255); -1 outside. */
int md_chunk(int cx, int cy);
const char *md_set_chunk(int cx, int cy, int sel);
