/* MOTHER Restored v2.0 behaviour that lives in the patch's code, ported to
 * C. Each piece is only reached when its feature is on (mods.h). */
#include "mods/mods.h"
#include "game/port.h"
#include "game/battle.h"
#include "platform/config.h"

/* Easy Ring (item $37) in Ninten's, Ana's or Lloyd's ring slot
 * (party_info + $2A; bank $14 $9F73 / fixed $FEF8 in the patch). */
int restored_easyring_equipped(void) {
    if (!mod_on(MOD_RESTORED_EASYRING)) return 0;
    return W(Ninten_Data + 0x2a) == 0x37 || W(Ninten_Data + 0x6a) == 0x37 ||
           W(Ninten_Data + 0xaa) == 0x37;
}

/* The ring's values are in pollyanna.ini ([easy_ring]). The port's defaults
 * rebalance it (70% of the battles, EXP x2.5, money x2, Defense +8, 10
 * safe steps); "patch", 400, 200 and 0 give MOTHER Restored's own (its
 * encounter table, EXP x4, money x2, its Defense, no safe steps).
 * Defense is set in mods.c, the safe steps in field_loop.c. */

/* DoWalkingStep: with the ring, the encounter roll is compared with the
 * patch's own frequency table (bank $14 $9F8F + freq), about a quarter of
 * the original rates, or ring_encounters percent of the usual threshold. */
uint8_t restored_encounter_threshold(uint8_t freq, uint8_t original) {
    if (!restored_easyring_equipped()) return original;
    if (g_config.ring_encounters < 0) return mod_patch_prg(0x14, (uint16_t)(0x9f8f + freq));
    return (uint8_t)(original * g_config.ring_encounters / 100);
}

int restored_easyring_safe_steps(void) { return g_config.ring_safe_steps; }

/* After a won battle, as the patch does it: the low 16 bits of the EXP
 * and the money (16 bits) scaled by ring_exp / ring_money percent, what
 * overflows 16 bits dropped (the patch shifts them left: x4, x2). The
 * EXP's third byte is left alone. */
void restored_easyring_rewards(void) {
    if (!restored_easyring_equipped()) return;
    uint32_t e = (uint32_t)g_ram[BZ_REWARD] | (uint32_t)g_ram[BZ_REWARD + 1] << 8;
    e = e * (uint32_t)g_config.ring_exp / 100;
    g_ram[BZ_REWARD] = (uint8_t)e;
    g_ram[BZ_REWARD + 1] = (uint8_t)(e >> 8);
    uint32_t m = (uint32_t)g_ram[BZ_REWARD + 3] | (uint32_t)g_ram[BZ_REWARD + 4] << 8;
    m = m * (uint32_t)g_config.ring_money / 100;
    g_ram[BZ_REWARD + 3] = (uint8_t)m;
    g_ram[BZ_REWARD + 4] = (uint8_t)(m >> 8);
}
