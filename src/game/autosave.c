/* Autosave (an option, off by default). It makes the save Dad's phone
 * makes (Game_Begin: the live save block at $7400, position included,
 * copied into the current slot), but only while the player is walking
 * freely in the field: no text, script, vehicle, autowalk, fade or battle.
 *
 * When: shortly after arriving in a new area or winning a battle, and
 * every few minutes of play otherwise; never more than once per
 * AUTOSAVE_MIN_GAP. All in real frames, so fast-forward does not save
 * four times as often. */
#include "game/autosave.h"
#include "game/port.h"
#include "game/overworld.h"
#include "platform/config.h"
#include "engine/sched.h"
#include "engine/nmi.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SETTLE_FRAMES   120          /* safe for this long before saving */
#define AUTOSAVE_PERIOD (5 * 60 * 60) /* real frames between timed saves */
#define AUTOSAVE_MIN_GAP (30 * 60)

volatile uint32_t g_autosave_frame; /* real frame of the last autosave (0: none) */

static int s_pending;
/* s_timer: where the timed period counts from (first play, then each
 * save); s_last_save: the last autosave, for the minimum gap. */
static uint32_t s_safe_since, s_timer, s_last_save;

void autosave_note_event(void) { s_pending = 1; }

/* The objects that call Dad (overworld.asm OINST_GetCharaNextLv): the
 * home phone, the payphones and the healers' phones. */
int autosave_is_phone(uint8_t bank, uint16_t p) {
    const uint16_t cpu[] = {
        CPU_OBJ_MYHOME_PHONE, CPU_OBJ_YOUNGTOWN_PAYPHONE, CPU_OBJ_ELLAY_PAYPHONE,
        CPU_OBJ_MERRYSVILLE_PAYPHONE, CPU_OBJ_REINDEER_PAYPHONE, CPU_OBJ_PODUNK_PAYPHONE,
        CPU_OBJ_PODUNK_HEALERPHONE, CPU_OBJ_REINDEER_HEALERPHONE, CPU_OBJ_SNOWMAN_HEALERPHONE,
        CPU_OBJ_MTITOI_PHONE,
    };
    const uint8_t banks[] = {
        BANK_OBJ_MYHOME_PHONE, BANK_OBJ_YOUNGTOWN_PAYPHONE, BANK_OBJ_ELLAY_PAYPHONE,
        BANK_OBJ_MERRYSVILLE_PAYPHONE, BANK_OBJ_REINDEER_PAYPHONE, BANK_OBJ_PODUNK_PAYPHONE,
        BANK_OBJ_PODUNK_HEALERPHONE, BANK_OBJ_REINDEER_HEALERPHONE, BANK_OBJ_SNOWMAN_HEALERPHONE,
        BANK_OBJ_MTITOI_PHONE,
    };
    for (unsigned i = 0; i < sizeof(cpu) / sizeof(cpu[0]); i++)
        if (cpu[i] == p && banks[i] == bank) return 1;
    return 0;
}

/* Dad's call keeps where it was made (save_coordinates); a party wiped
 * out wakes up there (GAME_OVER, OINST_WarpToSaveSpot). With autosave
 * the player may never call, so being where a phone is on screen keeps
 * the spot (where the player stands) as if they had. */
static void note_phone(void) {
    /* The object list's bank for this area (SetObjectBank). */
    const uint8_t area = Z(map_area);
    const uint8_t bank = area >= 0x2b ? 0x12 : area >= 0x1a ? 0x11 : 0x10;
    for (int i = 4; i < 44; i++) {
        const uint8_t *o = &g_wram[RAM_object_memory - 0x6000 + i * OBJM_SIZEOF];
        /* None, or away from the screen (IsObjectNearPlayer). */
        if (!o[OBJM_TYPE] || (o[OBJM_TYPE] & 0x80)) continue;
        if (!autosave_is_phone(bank, (uint16_t)(o[OBJM_DATA_PTR] | (o[OBJM_DATA_PTR + 1] << 8)))) continue;
        if (memcmp(&W(save_coordinates), &W(xpos_music), 2) || memcmp(&W(save_coordinates_y), &W(ypos_direction), 2)) {
            for (int x = 3; x >= 0; x--) W(save_coordinates + x) = W(xpos_music + x);
            if (getenv("M1_DEBUG")) fprintf(stderr, "[autosave] phone spot area %02X\n", area);
        }
        return;
    }
}

/* The game frame the party last walked freely (saving from Settings is
 * allowed when Settings opened right then). */
static uint32_t s_safe_game_frame;

int autosave_can_save_now(void) { return s_safe_game_frame && g_game_frames - s_safe_game_frame <= 16; } /* a walking step takes several frames */

/* Dad's save (Game_Begin), keeping the zero-page words it uses as scratch. */
static void save_now(void) {
    uint8_t keep[6];
    keep[0] = Z(UNK_64); keep[1] = Z1(UNK_64);
    keep[2] = Z(UNK_68); keep[3] = Z1(UNK_68);
    keep[4] = Z(temp_word); keep[5] = Z1(temp_word);
    Game_Begin();
    Z(UNK_64) = keep[0]; Z1(UNK_64) = keep[1];
    Z(UNK_68) = keep[2]; Z1(UNK_68) = keep[3];
    Z(temp_word) = keep[4]; Z1(temp_word) = keep[5];
}

int autosave_save_now(int checked) {
    if (!checked && !autosave_can_save_now()) return 0;
    note_phone();
    save_now();
    if (getenv("M1_DEBUG")) fprintf(stderr, "[save] slot %d area %02X from Settings\n", W(save_slot) & 7, Z(map_area));
    return 1;
}

void autosave_field_tick(int safe) {
    const uint32_t now = REAL_FRAMES();
    s_safe_game_frame = safe ? (g_game_frames ? g_game_frames : 1) : 0;
    if (!g_config.autosave || !safe) { s_safe_since = 0; return; }
    note_phone();
    if (!s_timer) s_timer = now;
    if (!s_safe_since) s_safe_since = now;
    if (now - s_safe_since < SETTLE_FRAMES) return;
    if (s_last_save && now - s_last_save < AUTOSAVE_MIN_GAP) return;
    if (!s_pending && now - s_timer < AUTOSAVE_PERIOD) return;
    /* Game_Begin uses zero-page words as scratch; the field code around
     * this point may still hold values there (save_now keeps them). */
    save_now();
    if (getenv("M1_DEBUG"))
        fprintf(stderr, "[autosave] slot %d area %02X frame %u\n", W(save_slot) & 7, Z(map_area), (unsigned)now);
    s_pending = 0;
    s_timer = s_last_save = now;
    g_autosave_frame = now ? now : 1;
}
