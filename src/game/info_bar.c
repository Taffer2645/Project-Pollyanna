/* The info bar (port feature): a line of extra information under the
 * game's menus, worked out from the game's own data while a menu waits
 * for a choice (menu.c sets g_menu_waiting). It only reads; the game's
 * windows are left as they are.
 * - Goods and its Use/Eat/Give menu: what equipping the item would do
 *   (the slot is the top two bits of the item's power byte, the value the
 *   low six, as EquipItemRoutine reads them).
 * - Shops: the same for everyone in the party.
 * - PSI: its PP cost (PSI_Data + 7) and the PP the character has.
 * - State: EXP to the next level (B30_1b40's sum, without its side
 *   effects) and that Start opens Unequip. */
#include "game/info_bar.h"
#include "game/port.h"
#include "game/overworld.h"
#include "rom/rom.h"
#include "platform/config.h"
#include "gfx/lang.h"
#include <stdio.h>
#include <string.h>

int g_menu_waiting;
uint8_t g_state_member;

#define WRAMB(a) g_wram[(a) - 0x6000]

static uint16_t member_data(uint8_t id) { return (uint16_t)(CPU_party_data - 0x40 + id * 0x40); }
static uint8_t member(uint8_t id, uint8_t off) { return WRAMB(member_data(id) + off); }
static uint16_t member16(uint8_t id, uint8_t off) {
    return (uint16_t)(member(id, off) | (member(id, (uint8_t)(off + 1)) << 8));
}
static uint8_t item_byte(uint8_t item, int k) { return prg8(BANK_ItemTable, CPU_ItemTable + item * 8u + (unsigned)k); }

/* The highlighted entry of the waiting menu (as B19_17f6 reads it). */
static uint8_t highlighted(void) { return ind_rd(RAM_UNK_84, g_ram[RAM_menucursor_pos]); }

/* Up to six letters of a member's name, in ASCII. */
static void name_of(uint8_t id, char *out) {
    int n = 0;
    for (int i = 0; i < 6; i++) {
        const uint8_t c = member(id, (uint8_t)(0x38 + i));
        if (c >= 0xc1 && c <= 0xda) out[n++] = (char)('A' + c - 0xc1);
        else if (c >= 0xe1 && c <= 0xfa) out[n++] = (char)('a' + c - 0xe1);
        else if (c >= 0xb0 && c <= 0xb9) out[n++] = (char)('0' + c - 0xb0);
        else break;
    }
    out[n] = 0;
}

/* The bytes of the first `cells` characters of s (UTF-8: a translation's
 * may be longer), or of all of it. */
static int first_cells(const char *s, int cells) {
    int k = 0;
    for (; s[k]; k++)
        if ((s[k] & 0xc0) != 0x80 && !cells--) break;
    return k;
}

static int can_equip(uint8_t id, uint8_t item) {
    const uint8_t users = item_byte(item, 2) & 0x3f;
    return (users & prg8(BANK_PlayerUsableBitfieldLUT, CPU_PlayerUsableBitfieldLUT + id)) != 0;
}

/* Equipment: 0 not equipment or a pendant; else the stat it changes
 * ("Offense"/"Defense") and the value after equipping it. */
static const char *equip_effect(uint8_t id, uint8_t item, unsigned *now, unsigned *after) {
    const uint8_t power = item_byte(item, 3);
    if (!power) return NULL;
    const int slot = power >> 6; /* weapon, coin, ring, pendant */
    if (slot == 3) return NULL;
    const uint8_t stat = slot == 0 ? 7 : 9; /* equipment_slot_stat_table */
    const uint8_t worn = member(id, (uint8_t)(0x28 + slot));
    const unsigned old = worn ? (item_byte(worn, 3) & 0x3f) : 0;
    *now = member16(id, stat);
    *after = *now - old + (power & 0x3f);
    return slot == 0 ? "Offense" : "Defense";
}

static int goods_text(uint8_t id, uint8_t item, char *out, size_t n) {
    if (!item || !id) return 0;
    const uint8_t power = item_byte(item, 3);
    if (!power) return 0;
    if (!can_equip(id, item)) { snprintf(out, n, "%s", lang_tr("Cannot be equipped")); return 1; }
    unsigned now, after;
    const char *stat = equip_effect(id, item, &now, &after);
    if (!stat) { snprintf(out, n, "%s", lang_tr("Pendant: worn for protection")); return 1; }
    snprintf(out, n, lang_tr("Equip: %s %u to %u"), lang_tr(stat), now, after);
    return 1;
}

static int shop_text(uint8_t item, char *out, size_t n) {
    if (!item || !item_byte(item, 3)) return 0;
    const char *stat = NULL;
    size_t len = 0;
    out[0] = 0;
    for (int x = 0; x < 4; x++) {
        const uint8_t id = WRAMB(CPU_party_members + x);
        if (!id || !can_equip(id, item)) continue;
        unsigned now, after;
        const char *s = equip_effect(id, item, &now, &after);
        if (!s) continue;
        if (!stat) { stat = s; len = (size_t)snprintf(out, n, "%.*s", first_cells(lang_tr(s), 3), lang_tr(s)); } /* Off, Def */
        char name[8];
        name_of(id, name);
        /* Better, worse or the same as what they wear now, and by how
         * much (EarthBound's shops only light up the members it would
         * suit better, SET_HPPP_WINDOW_MODE_ITEM; glyphs the options
         * screen draws: up, down, equal). */
        const int d = (int)after - (int)now;
        if (len < n) {
            if (d > 0) len += (size_t)snprintf(out + len, n - len, " %s" INFO_UP "%d", name, d);
            else if (d < 0) len += (size_t)snprintf(out + len, n - len, " %s" INFO_DOWN "%d", name, -d);
            else len += (size_t)snprintf(out + len, n - len, " %s" INFO_SAME, name);
        }
    }
    if (!stat) {
        if (item_byte(item, 3) >> 6 == 3) return 0;
        snprintf(out, n, "%s", lang_tr("No one here can equip it"));
    }
    return 1;
}

static int psi_text(uint8_t id, uint8_t entry, char *out, size_t n) {
    if (entry < 0xc0 || !id) return 0;
    const uint8_t cost = prg8(BANK_PSI_Data, CPU_PSI_Data + (entry - 0xc0) * 8u + 7);
    snprintf(out, n, lang_tr("PP cost: %u"), (unsigned)cost);
    return 1;
}

/* B30_1b40 without touching the game: ((L+2)(L+1)(L+1) x rate) / 256, in
 * 24 bits as Mult24x8 keeps them. */
static uint32_t exp_for_next(uint8_t id, uint8_t level) {
    uint32_t v = (uint32_t)(level + 2) * (uint32_t)(level + 1) & 0xffffff;
    v = v * (uint32_t)(level + 1) & 0xffffff;
    const uint8_t rate = prg8(BANK_CharacterRates, CPU_CharacterRates + id * 8u);
    return (uint32_t)(((uint64_t)v * rate) >> 8) & 0xffffff;
}

static int state_text(uint8_t id, char *out, size_t n) {
    if (!id || id > 7) return 0;
    const uint8_t level = member(id, 0x10);
    const char *gap = g_config.unequip ? "  " : "", *start = g_config.unequip ? lang_tr("Start: Unequip") : "";
    if (level >= 99) { snprintf(out, n, "%s%s%s", lang_tr("Top level"), gap, start); return 1; }
    const uint32_t exp = member(id, 0x11) | (uint32_t)member(id, 0x12) << 8 | (uint32_t)member(id, 0x13) << 16;
    const uint32_t need = exp_for_next(id, level);
    const int k = snprintf(out, n, lang_tr("Next lv %u"), (unsigned)(need > exp ? need - exp : 0));
    if (k > 0 && (size_t)k < n) snprintf(out + k, n - (size_t)k, "%s%s", gap, start);
    return 1;
}

static int info_text(char *out, size_t n);
extern int g_shop_list_open; /* commands.c B19_1814 */

/* At most 31 characters: the width of the bar. */
int info_bar_text(char *out, size_t n) {
    if (!info_text(out, n)) return 0;
    out[first_cells(out, 31)] = 0;
    return 1;
}

static int info_text(char *out, size_t n) {
    if (!g_config.info_bar || VER_JP || !g_menu_waiting) return 0; /* English names only */
    const uint16_t choicer = rd16(RAM_UNK_80);
    const uint8_t id = g_ram[ZP_curr_player_id];
    if (choicer == CPU_PartyContentTrue_Choicer) {
        const uint8_t e = highlighted();
        if (rd16(RAM_UNK_84) == RAM_UNK_580) return psi_text(id, e, out, n); /* the PSI list */
        if (rd16(RAM_UNK_84) == member_data(id) + 0x20) return goods_text(id, e, out, n); /* Goods */
        return 0;
    }
    if (choicer == CPU_ItemUse_Choicer && g_ram[RAM_menucursor_pos] == 0)
        return goods_text(id, g_ram[ZP_curr_item_id], out, n); /* on Use */
    if (choicer == CPU_ShopChoicer && g_shop_list_open) return shop_text(highlighted(), out, n);
    if (choicer == CPU_State_Choicer) return state_text(g_state_member, out, n);
    return 0;
}
