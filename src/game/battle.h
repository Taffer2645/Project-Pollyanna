#pragma once
#include <stdint.h>
#include "game/port.h"

/* Battles: the engine in bank $17 (battle.asm) and the fixed-bank code
 * around it (constant.asm ENTERBATTLE .. B31_1772, the rewards routines,
 * title.asm B20_1630). */

/* Zero page (battle.asm defines). */
#define BZ_ENDTYPE   0x47 /* battle_endtype */
#define BZ_REWARD    0x49 /* battle_reward_vars: exp (3), money (2) */
#define BZ_INNUM     0x4e /* battle_input_num (word) */
#define BZ_BV50      0x50
#define BZ_BV51      0x51
#define BZ_BV52      0x52 /* message row counter */
#define BZ_ATK       0x53 /* attacker_offset */
#define BZ_TGT       0x54 /* target_offset */
#define BZ_BV55      0x55
#define BZ_SCRIPT    0x56 /* battle_script */
#define BZ_BV57      0x57
#define BZ_BV58      0x58
#define BZ_AUTO      0x59 /* is_auto */
#define BZ_V5A       0x5a
#define BZ_TURN      0x5b /* turn_counter */
#define BZ_CHARA     0x5c /* ptr_chara */
#define BZ_V5E       0x5e /* battle script pointer */

#define ENDTYPE_RUN 1
#define ENDTYPE_DIMENSION_SLIP 2
#define ENDTYPE_BLUEROBO_SLIP 3

enum {
    BSCRIPT_NONE, BSCRIPT_TEDDY, BSCRIPT_GREYROBO, BSCRIPT_REDROBO,
    BSCRIPT_BLUEROBO, BSCRIPT_GIEGUE_YAPPING, BSCRIPT_GIEGUE_FIGHTING,
};

/* battler_struct fields ($600 + offset + n*$20). */
enum {
    BF_ID = 0x00, BF_STATUS = 0x01, BF_RES = 0x02, BF_HP = 0x03, BF_PP = 0x05,
    BF_OFF = 0x07, BF_DEF = 0x09, BF_FIT = 0x0b, BF_SPD = 0x0c, BF_WIS = 0x0d,
    BF_STR = 0x0e, BF_FCE = 0x0f, BF_MOVES = 0x10, BF_TEMP = 0x10, BF_PID = 0x11,
    BF_FULL = 0x18, BF_LETTER = 0x1a, BF_TARGET = 0x1c, BF_ACTION = 0x1d,
    BF_MSTATUS = 0x1e,
};
/* BATTLER_<field>, y */
#define BTL(f, y) g_ram[(uint16_t)(RAM_BATTLER + (f) + (uint8_t)(y))]
static inline uint16_t btl16(uint8_t f, uint8_t y) {
    return (uint16_t)(BTL(f, y) | (BTL(f + 1, y) << 8));
}
static inline void btl16_set(uint8_t f, uint8_t y, uint16_t v) {
    BTL(f, y) = (uint8_t)v;
    BTL(f + 1, y) = (uint8_t)(v >> 8);
}

/* Status bits */
#define ST_UNCON  0x80
#define ST_PETRI  0x40
#define ST_PARA   0x20
#define ST_SLEEP  0x10
#define ST_CONFUSE 0x08
#define ST_PUZZLE 0x04
#define ST_POISON 0x02
#define ST_COLD   0x01
/* Minor status */
#define MS_BLIND   0x80
#define MS_BLOCK   0x40
#define MS_BIND    0x20
#define MS_SHIELD  0x10
#define MS_GUARD   0x08
#define MS_BARRIER 0x04
#define MS_ASTHMA  0x02
#define MS_CALLABLE 0x01
/* Resistances */
#define RS_IMMUNITY 0x80
#define RS_FIRE     0x40
#define RS_ICE      0x20
#define RS_ELECTRIC 0x10
#define RS_MENTAL   0x04
#define RS_LIGHT    0x02
#define RS_INSECT   0x01

enum {
    SFX_Nothing, SFX_PlayerAttack, SFX_Hit, SFX_Crit, SFX_Thunder, SFX_Fire,
    SFX_Beam, SFX_Freeze, SFX_Bomb, SFX_StatBoost, SFX_Recovery, SFX_Dodge,
    SFX_DimensionSlip, SFX_StatusDelay, SFX_MenuBloop, SFX_EnemyAttack,
    SFX_TakeDamage, SFX_Run, SFX_Status, SFX_BlindMiss, SFX_GiegueAttack, SFX_Unconned,
};

/* battle.c (bank $17) */
void BattleMain(void);
/* Visible enemies: the group's pairs (bit k: pair k) that joined the next
 * battle; 0 for the whole group. Read and cleared by BattleMain. */
extern uint8_t g_battle_member_mask;
/* Rolling HP: the meters stop while a message waits for a button. */
/* What one bash surely does (MOTHER's has no spread). */
unsigned battle_bash_damage(unsigned off, unsigned def);
void battle_roll_pause(int on);
/* Remove Battle Delay (port option) in this battle: it does not wait on its
 * sounds, shakes, flashes and blinks (EarthBound's go on under them); the
 * messages keep their pause, the message speed. */
int battle_quick(void);

void DisplayText_battle(uint8_t a);

/* battle_fixed.c (fixed bank) */
int ENTERBATTLE(void);
/* Instant win without the battle screen (battle.c); its win box, shown
 * on the field once it is back (battle_fixed.c). */
int battle_instant_field(void);
void battle_instant_show(void);
/* Won, its rewards not given yet (battle_instant_show does). */
int battle_instant_pending(void);
/* game_reset: the port's own state of a battle left half-way. */
void battle_reset(void);
void battle_fixed_reset(void);
/* DisplayText_battle into the map's dialogue box (1) or the battle log. */
void battle_field_text(int on);
/* The battle about to start is a random encounter (for instant win). */
extern int g_battle_random;
void BANKSWAP_L00(void);
void BANKSWAP_L16(void);
void BANKSET_H17(void);
void GetEnemyGroupPointer(void);
void LoadPaletteFrom(void);
void QueuePaletteUpdate(void);
void SetBGColorA(uint8_t a);
void SetBGColorBlack(void);
void B31_14ce(uint8_t a);
void B31_15c2(void);
void B31_15e5(void);
void SavePlayerBattlers(uint8_t a);
void B30_043f(void);
void GetPsiDataPointer(uint8_t a);
int B31_1673(uint8_t y);
void B31_174c(void);
void B31_1759(void);
void B31_1760(void);
void B31_1765(void);
void B31_0cfc(void);
void B31_0cff(void);
void B31_0d1a(void);
uint8_t RNGifySpeed(uint8_t a);
void PlayBattleSFX(uint8_t a);
void WaitABPressed(void);
void B31_126b(uint8_t x);
void ClearTilemaps(void);

/* Raster IRQs and the post-NMI hook (reached through RAM pointers). */
void B31_0d22(void);
void B31_0d62(void);
void B31_0d9b(void);
void B31_176a(void);

/* commands.c / party.c helpers used here */
void RNG_WORD(void);
int RECONFIGURE_PARTY(void);
void B30_1977(void);
void B30_18ba(uint8_t index);
void B30_1b40(uint8_t level);
