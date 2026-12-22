#pragma once
#include <stddef.h>
#include <stdint.h>

/* Mods: patches and scripts the user puts in a `mods` folder (next to the
 * program or the working directory), applied to the ROM in memory at
 * startup.
 *
 * MOTHER Restored v2.0 (pancakes; Tomato's translation) is recognised by
 * its patch and listed with the other mods: when it is on, the whole patch
 * is used. Its parts are ROM data from the patched image plus behaviour in
 * the port's C code, checked with mod_on(). */

enum {
    MOD_RESTORED_GRAPHICS,   /* original MOTHER sprites, title and intro */
    MOD_RESTORED_FONT,       /* the fan translation's font */
    MOD_RESTORED_TRANSLATION,/* Tomato's script, names, larger windows */
    MOD_RESTORED_EASYRING,   /* the Easy Ring in Ninten's room */
    MOD_RESTORED_FIXES,      /* bug fixes */
    MOD_COUNT
};

/* Applies the mods that are on to g_rom. Call once, after rom_load.
 * Returns a message for the log (NULL when there are no mods). */
const char *mods_apply(void);
/* 1 when at least one mod was applied this session. */
int mods_active(void);

/* That part of MOTHER Restored is active this session. */
int mod_on(int id);
/* A byte of the patched image (any feature, enabled or not), PRG bank and
 * CPU address; 0 when no patch was applied. For feature code that needs
 * the patch's own tables. */
uint8_t mod_patch_prg(int bank, uint16_t cpu);

/* The player's own mods: .bps / .ips patches in the mods folder, or
 * folders there holding one, data files (moddata.h) and/or a Lua script
 * (with an optional mod.ini: name, author, description, patch, script).
 * Each is applied to the clean ROM on its own and
 * its changed bytes laid over the image in load order, so they stack and
 * later ones win where they overlap. A patch only changes data (graphics,
 * text, maps, stats, music): the game's code is the port's C code, so
 * code a patch changes does not run. Off until turned on. */
typedef struct UserMod {
    char id[128];        /* file or folder name: the [user_mods] key */
    char name[40], author[40], desc[120];
    char patch[2048];    /* path of the patch file, or empty */
    char script[2048];   /* path of the Lua script (scripting.h), or empty */
    char dir[1024];      /* the mod's folder (for a folder mod) */
    int data;            /* the folder has data files (moddata.h) */
    int music;           /* the folder has a music folder (music_files.h) */
    int on;
    int started_on;      /* on when the game started (mods_apply): a change needs a restart */
    int restored;        /* MOTHER Restored's patch */
    char problem[128];   /* why it was not applied, or empty */
    int no_main;         /* mod.ini names main.lua, but there is none */
} UserMod;
int mods_user_count(void);
const UserMod *mods_user(int i);
void mods_user_toggle(int i);
/* Swaps mod i with the one before it (the first goes to the end). */
void mods_user_move_up(int i);
/* Writes a mod (mods/<name>/patch.bps, or patch.ips when ips is set, and
 * mod.ini) from a ROM edited in any ROM editor, against the clean ROM in
 * g_rom. Returns 1 on success; msg says what happened either way. */
int mods_make(const char *edited_rom, const char *name, int ips, char *msg, size_t msg_len);

/* MOTHER Restored behaviour (src/mods/restored.c). */
int restored_easyring_equipped(void);
uint8_t restored_encounter_threshold(uint8_t freq, uint8_t original);
void restored_easyring_rewards(void);
int restored_easyring_safe_steps(void);

/* The fan translation (src/mods/restored_text.c). */
#define RT_ON() mod_on(MOD_RESTORED_TRANSLATION)
/* Zero-page bytes the patch uses for its own state ($04, $F8-$FB; unused
 * by the original game). */
#define RT_ZP(a) g_ram[(a)]
void rt_save_line(void);
void rt_restore_line(void);
uint16_t rt_window(uint16_t addr);
uint16_t rt_message_window(void);
void rt_prompt_width(void);
uint8_t rt_message_lut(uint8_t x, uint8_t v);
void rt_item_article(void);
void rt_battle_wrap(void);
