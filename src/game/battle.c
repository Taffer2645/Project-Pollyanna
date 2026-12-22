/* The battle engine (battle.asm, bank $17): setup, the turn loop, player
 * menus and AI, and the battle-action script interpreter with its
 * effects. Bank $16 (battle data) is mapped at $8000 except where the
 * original swaps in bank $00 for item/PSI tables and text. */
#include "game/battle.h"
#include "mods/scripting.h"
#include "game/visible_enemies.h"
#include "engine/sched.h"
#include "engine/nmi.h"
#include "platform/config.h"
#include "platform/input.h"
#include "mods/mods.h"
#include "game/field.h"
#include "game/text.h"
#include "game/menu.h"
#include "game/overworld.h"
#include "game/sounds.h"
#include "game/alu.h"
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>

#define ENDTYPE g_ram[BZ_ENDTYPE]
#define REWARD(i) g_ram[BZ_REWARD + (i)]
#define INNUM   g_ram[BZ_INNUM]
#define INNUM1  g_ram[BZ_INNUM + 1]
#define BV50    g_ram[BZ_BV50]
#define BV51    g_ram[BZ_BV51]
#define BV52    g_ram[BZ_BV52]
#define ATK     g_ram[BZ_ATK]
#define TGT     g_ram[BZ_TGT]
#define BV55    g_ram[BZ_BV55]
#define BSCRIPT g_ram[BZ_SCRIPT]
#define BV57    g_ram[BZ_BV57]
#define BV58    g_ram[BZ_BV58]
#define IS_AUTO g_ram[BZ_AUTO]
#define V5A     g_ram[BZ_V5A]
#define TURN    g_ram[BZ_TURN]
#define V5E     g_ram[BZ_V5E]
#define V5F     g_ram[BZ_V5E + 1]
#define WV(n)   g_ram[0x60 + (n)]      /* battle_wordvar60.. bytes */
#define M590(i) g_ram[0x590 + (i)]     /* bytevar_0590.. */
#define B1(i)   g_ram[RAM_BATTLER_1BASED + (uint8_t)(i)]
#define Q(i)    g_ram[RAM_nmi_queue + (uint8_t)(i)]
#define MC      Z(menucursor_pos)
#define MC1     Z1(menucursor_pos)
#define WRAMB(a) g_wram[(a) - 0x6000]

#define NINTEN 1
#define ANA 2
#define TEDDY 4
#define EVE 6
#define FLYING_MAN 7

#define BA_BASH 0x01
#define BA_SING 0x1c
#define BA_FLAMES 0x19
#define BA_EXPLODE 0x1a
#define BA_ENEMY_GUARD 0x53
#define BA_PLAYER_GUARD 0x59
#define BA_ASTHMA_SPRAY 0x76
#define BA_EVEEXPLOSION 0x88
#define BA_COMPLETE 0xff

static uint16_t w16(uint8_t n) { return (uint16_t)(WV(n) | (WV(n + 1) << 8)); }
static void w16_set(uint8_t n, uint16_t v) { WV(n) = (uint8_t)v; WV(n + 1) = (uint8_t)(v >> 8); }
static uint8_t chara(uint8_t y) { return ind_rd(BZ_CHARA, y); }
static uint8_t S(uint8_t y) { return ind_rd(BZ_V5E, y); }

/* JSRTable/JMPTable leave UNK_60 pointing at the table (and JSRTable puts
 * the handler in UNK_62); some effects read them before writing. */
static uint16_t table_ret(uint16_t routine, uint16_t table_fn) {
    for (uint16_t a = routine; a < routine + 48; a++)
        if (cpu_read(a) == 0x20 && cpu_read16((uint16_t)(a + 1)) == table_fn) return (uint16_t)(a + 2);
    return 0;
}
static void jsrtable_regs(uint16_t routine, uint8_t a) {
    const uint16_t ret = table_ret(routine, CPU_JSRTable);
    if (!ret) return;
    w16_set(0, ret);
    w16_set(2, cpu_read16((uint16_t)(ret + 3 + a * 2)));
}
static void jmptable_regs(uint16_t routine) {
    const uint16_t ret = table_ret(routine, CPU_JMPTable);
    if (ret) w16_set(0, ret);
}

static void DisplayText_battle2(uint8_t a) { DisplayText_battle(a); }

/* Forward declarations */
static void B23_04bb(void);
static void InitializePlayerBattler(uint8_t id);
static void CopyEnemy(void);
static void B23_028a(uint8_t x);
static void ClearNametableAttribute(uint8_t hi, uint8_t lo);
static void SubroutinePlayerTurnInput(void);
static int BattleTurnEngine(void);
static int PromptPlayerTurnInput(void);
static void roll_begin(void);
static void roll_end(void);
static void roll_check_dead(void);
static void roll_settle(void);
enum { ROLL_HP, ROLL_PP };
static uint16_t roll_goal_of(uint8_t y, int st);
static int roll_set_pp(uint8_t y, int v);
static void roll_heal_stat(uint8_t y, int st, void (*heal)(void));
static void roll_reset(void);
static int roll_slot(uint8_t y);
static int roll_row(uint8_t y);
static int roll_shown(uint8_t y, int col);
static uint16_t roll_max(uint8_t y, int st);
static int s_roll_menu;
static uint8_t message_pause(void);
/* Remove Battle Delay (port option), set for the battle by roll_begin. */
static int s_fast;
/* An enemy's final attack is under way (DoDeathActionInX), and the
 * members whose HP it took (s_roll_blast: it rolls down in full). */
static int s_roll_final;
static int s_roll_blast[4];
static void PerformBattleAction2(uint8_t a);
static void BattleScriptInterpreter(void);
static void GetItemPointer(uint8_t a);
static void StoreItemName(void);
static int CLC_FindFoodInInventory(uint8_t y, uint8_t *ba, uint8_t *slot);
static void DeathActionInterpreter(uint8_t y);
static void KillTargetInY(uint8_t y);
static void PrintDeathMsg(uint8_t y);
static void OrganizeAttackerInv(void);
static void OrganizeInv(uint8_t y);
static void EnemyLongFlashing(uint8_t y);
static void DoEnemyDeadAnimation(uint8_t y);
static void LoadEnemyLetterExtrabits(uint8_t y);
static void DoAnimateEnemyHit(uint8_t a, uint8_t x);
static void DoAnimatePlayerHit(uint8_t a, uint16_t anim);
static int ConcludeBattle(void);
static void BINST_FullRestore(void);
static int SEC_IsInvinciblityOn(void);
static int SEC_IsBattleScriptOn(void);
static int SEC_IsTargetEVE(void);
static void LoadPlayerBattlerLearnedPSIs(void);
static int SubtractPP(void);
static int SetCarryAttackerNotBlocked(void);
static uint8_t TargetingFromActionID(uint8_t a);
static void PrintNoEffect(void);
static int is_npc(uint8_t y);

/* ------------------------------------------------------------------ */
/* Setup                                                               */

int g_battle_random;

/* Instant win (an option, EarthBound's INSTANT_WIN_CHECK): a random
 * encounter is won at once when the party is sure to win the first round.
 * Members down, stoned, paralysed, poisoned, with a cold or confused
 * (EarthBound: unconscious, diamondized, paralyzed, nauseous, poisoned,
 * sunstroke, cold, mushroomized, possessed) don't count; there must be at
 * least as many members who do as enemies. When the enemies strike first,
 * never. When the party does (a green swirl), the members, strongest
 * first, each hit the enemies in turn, most HP first: a hit of 2 x Offense
 * beats an enemy whose HP + Defense it reaches, or else takes off what
 * gets past the Defense; all must fall. Otherwise the slowest member must
 * be at least as fast as the fastest enemy, and the weakest member's hit
 * must beat every enemy's HP + Defense (the lowest Speed and Offense are
 * of all members). */
/* MOTHER's bash (BINST60_SETNUMBASH): Offense less half the Defense, or
 * (3 Offense - Defense) / 4 against a Defense above the Offense; at least
 * 1. It has no random spread, so this is what one blow surely does. */
unsigned battle_bash_damage(unsigned off, unsigned def) {
    unsigned d;
    if (off >= def) d = off - (def >> 1);
    else d = 3 * off >= def ? (3 * off - def) >> 2 : 0;
    return d ? d : 1;
}

static int instant_win_check(void) {
    if (g_battle_initiative == INITIATIVE_ENEMIES) return 0;
    if (!g_config.instant_win || !g_battle_random || BSCRIPT != BSCRIPT_NONE || Z(is_tank)) return 0;
    unsigned members = 0, min_spd = 0xffff, min_off = 0xffff, offs[4];
    for (uint8_t y = 0; y < 0x80; y = (uint8_t)(y + 0x20)) {
        if (!BTL(BF_ID, y) || is_npc(y)) continue;
        const unsigned off = btl16(BF_OFF, y) & 0x3ff;
        if (BTL(BF_SPD, y) < min_spd) min_spd = BTL(BF_SPD, y);
        if (off < min_off) min_off = off;
        if (BTL(BF_STATUS, y) & (ST_UNCON | ST_PETRI | ST_PARA | ST_POISON | ST_COLD | ST_CONFUSE)) continue;
        offs[members++] = off;
    }
    unsigned enemies = 0, hp[4], def[4], max_spd = 0;
    for (unsigned y = 0x80; y < 0x100; y += 0x20) {
        if (!BTL(BF_ID, y)) continue;
        hp[enemies] = btl16(BF_HP, y) & 0x3ff;
        def[enemies] = btl16(BF_DEF, y) & 0x3ff;
        if (BTL(BF_SPD, y) > max_spd) max_spd = BTL(BF_SPD, y);
        enemies++;
    }
    if (!members || !enemies || enemies > members) return 0;
    if (g_battle_initiative == INITIATIVE_PARTY) {
        /* sorted: members by Offense, enemies by HP, highest first */
        for (unsigned i = 1; i < members; i++)
            for (unsigned j = i; j && offs[j] > offs[j - 1]; j--) { const unsigned t = offs[j]; offs[j] = offs[j - 1]; offs[j - 1] = t; }
        for (unsigned i = 1; i < enemies; i++)
            for (unsigned j = i; j && hp[j] > hp[j - 1]; j--) {
                unsigned t = hp[j]; hp[j] = hp[j - 1]; hp[j - 1] = t;
                t = def[j]; def[j] = def[j - 1]; def[j - 1] = t;
            }
        unsigned e = 0;
        for (unsigned m = 0; m < members && e < enemies; m++) {
            const unsigned hit = battle_bash_damage(offs[m], def[e]);
            if (hit >= hp[e]) e++;
            else hp[e] -= hit;
        }
        return e == enemies;
    }
    if (max_spd > min_spd) return 0;
    for (unsigned i = 0; i < enemies; i++)
        if (battle_bash_damage(min_off, def[i]) < hp[i]) return 0;
    return 1;
}

/* Each enemy is defeated as if by the party's first blows (the usual
 * defeat with rewards and item drop, then its message). The messages go
 * in the battle log window (ui_list 0, ui_battlelog), opened first as a
 * turn does. The first turn then finds no enemies left and the battle is
 * won as usual. */
static int s_instant; /* KillTargetInY: an instant win's EXP and money are not scaled */

static void instant_win(void) {
    if (getenv("M1_DEBUG")) fprintf(stderr, "[battle] instant win\n");
    s_instant = 1;
    B31_14ce(0);
    ATK = 0;
    for (unsigned y = 0x80; y < 0x100; y += 0x20) {
        if (!BTL(BF_ID, y)) continue;
        TGT = (uint8_t)y;
        KillTargetInY((uint8_t)y);
        PrintDeathMsg((uint8_t)y);
    }
    s_instant = 0;
}

uint8_t g_battle_member_mask;

/* Instant win on the field (EarthBound's: no battle screen). After the
 * swirl, the battlers are set up as BattleMain does (the members that
 * came, the called-in ones left out as B23_028a leaves them) and the
 * check made; when it passes, every enemy is defeated as instant_win does
 * (the rewards counted, nothing printed) and 1 is returned: the battle
 * isn't fought. Otherwise BattleMain sets everything up again. */
int battle_instant_field(void) {
    if (!g_config.instant_win || !g_battle_random ) return 0;
    for (int i = 0; i < 5; i++) REWARD(i) = 0;
    for (int x = 0; x < 0x100; x++) g_ram[RAM_BATTLER + x] = 0;
    ATK = 0;
    for (uint8_t x = 0; x < 4; x++) {
        const uint8_t id = WRAMB(CPU_party_members + x);
        if (!id) continue;
        InitializePlayerBattler(id);
        ATK = (uint8_t)(ATK + 0x20);
    }
    GetEnemyGroupPointer();
    ATK = 0x80;
    uint8_t y = 0;
    const uint8_t joined = g_battle_member_mask;
    do {
        WV(0) = chara(y++);
        WV(1) = chara(y++);
        if (WV(0) != 0xff && joined && !(WV(1) & 0x80) && !(joined & (1u << ((y - 2) >> 1)))) continue;
        if (WV(0) != 0xff) CopyEnemy();
        ATK = (uint8_t)(ATK + 0x20);
    } while (y != 8);
    BSCRIPT = (uint8_t)((chara(y) & 0xe0) >> 5);
    for (unsigned x = 0x80; x < 0x100; x += 0x20) {
        if (BTL(BF_MSTATUS, x) & MS_CALLABLE) BTL(BF_ID, x) = 0;
        for (unsigned k = 0; k < 4; k++) BTL(BF_HP + 1 + k * 2, x) &= 0x03;
    }
    if (!instant_win_check()) return 0;
    if (getenv("M1_DEBUG")) fprintf(stderr, "[battle] instant win (field)\n");
    g_battle_member_mask = 0;
    g_battle_random = 0;
    Z(enemy_group) = 0;
    s_instant = 1;
    ATK = 0;
    for (unsigned x = 0x80; x < 0x100; x += 0x20) {
        if (!BTL(BF_ID, x)) continue;
        TGT = (uint8_t)x;
        KillTargetInY((uint8_t)x);
    }
    s_instant = 0;
    return 1;
}

void BattleMain(void) {
    if (getenv("M1_DEBUG")) fprintf(stderr, "[battle] start group %02X\n", Z(enemy_group));
    Z(pad1_forced) = 0;
    Z(pad2_forced) = 0;
    BV52 = 0;
    IS_AUTO = 0;
    for (int i = 0; i < 5; i++) REWARD(i) = 0;
    for (int x = 0; x < 0x100; x++) g_ram[RAM_BATTLER + x] = 0;
    for (int x = 0x1f; x >= 0; x--) B1(x) = 0;

    ATK = 0;
    for (uint8_t x = 0; x < 4; x++) {
        const uint8_t id = WRAMB(CPU_party_members + x);
        if (!id) continue;
        InitializePlayerBattler(id);
        ATK = (uint8_t)(ATK + 0x20);
    }

    GetEnemyGroupPointer();
    ATK = 0x80;
    uint8_t y = 0;
    /* Visible enemies: only the group's members that came to the fight
     * (g_battle_member_mask, by pair; called-in ones always), in order
     * from the first slot. */
    const uint8_t joined = g_battle_member_mask;
    g_battle_member_mask = 0;
    do {
        WV(0) = chara(y++);
        WV(1) = chara(y++);
        if (WV(0) != 0xff && joined && !(WV(1) & 0x80) && !(joined & (1u << ((y - 2) >> 1)))) continue;
        if (WV(0) != 0xff) CopyEnemy();
        ATK = (uint8_t)(ATK + 0x20);
    } while (y != 8);

    BSCRIPT = (uint8_t)((chara(y) & 0xe0) >> 5);
    V5A = chara(y) & 0x1f;
    y++;
    /* Palette index (0-15) * 32 into Battle_Palettes. */
    const uint16_t pal = (uint16_t)((chara(y) & 0x0f) << 5);
    w16_set(0, (uint16_t)(CPU_Battle_Palettes + pal));
    BANKSWAP_L00();
    LoadPaletteFrom();

    BANKSWAP_L16();
    ClearNametableAttribute(0x23, 0xc0);
    ClearNametableAttribute(0x2b, 0xc0);
    B31_15e5();
    TURN = 0;
    ATK = 0x80;
    for (;;) {
        if (BTL(BF_ID, ATK)) B23_028a(ATK);
        TURN++;
        const unsigned n = (unsigned)ATK + 0x20;
        ATK = (uint8_t)n;
        if (n > 0xff) break;
    }

    /* Pack the enemy attribute columns into attribute bytes. */
    y = 0;
    for (uint8_t x = 0; x < 8; x++) {
        const uint8_t v0 = (uint8_t)(B1(y) | B1(y + 1));
        const uint8_t v1 = (uint8_t)(B1(y + 2) | B1(y + 3));
        y = (uint8_t)(y + 4);
        const uint8_t t = (uint8_t)((uint8_t)(v1 << 2) | v0);
        B1(x) = (uint8_t)((uint8_t)(t << 4) | t);
    }

    PpuSync();
    Q(0) = 5; /* PPU_WRITE */
    Q(1) = 0x10;
    for (uint8_t i = 0; i < 8; i++) {
        Q(4 + i) = B1(i);
        Q(12 + i) = B1(i);
    }
    Q(20) = 0;
    Z(new_animation_timer) = 0x80;
    Q(2) = 0x23;
    Q(3) = 0xd8;
    Z(nmi_data_offset) = 0;
    ENDTYPE = 0;
    Z(enemy_group) = 0;
    for (unsigned x = 0x80; x < 0x100; x += 0x20)
        for (unsigned k = 0; k < 4; k++) BTL(BF_HP + 1 + k * 2, x) &= 0x03;

    uint8_t turns = 0;
    if (BSCRIPT == BSCRIPT_TEDDY) {
        turns = 4;
        g_ram[RAM_BATTLER_ENEMY1 + BF_HP] = 0xff;
        g_ram[RAM_BATTLER_ENEMY1 + BF_HP + 1] = 0xff;
        g_ram[RAM_BATTLER_PLAYER2] = 0;
        g_ram[RAM_BATTLER_PLAYER3] = 0;
        g_ram[RAM_BATTLER_PLAYER4] = 0;
    }
    TURN = turns;
    if (Z(is_tank)) {
        BSCRIPT = 0;
        for (uint8_t p = 0; p < 0x80; p = (uint8_t)(p + 0x20)) BTL(BF_MSTATUS, p) |= MS_BARRIER;
    }
    if (BSCRIPT == BSCRIPT_GIEGUE_YAPPING) {
        BV55 = 0x96;
        g_ram[RAM_BATTLER_ENEMY1 + BF_SPD] = g_ram[RAM_BATTLER + BF_SPD];
    }
    WaitXFrames(20);
    B31_174c();
    roll_begin();
    if (instant_win_check()) instant_win();
    g_battle_random = 0;

    /* Visible enemies (EarthBound's swirls): the first round belongs to
     * the side that struck first; the other's actions are not taken. */
    int first_round = g_battle_initiative;
    g_battle_initiative = INITIATIVE_NORMAL;

    /* BattleTurnInput */
    for (;;) {
        B31_14ce(0);
        if (BattleTurnEngine()) break;
        if (!battle_quick()) WaitXFrames(20);
        B31_14ce(7);
        BV52 = 0;
        B31_0cff();
        B31_1765();
        if (first_round == INITIATIVE_ENEMIES) {
            for (ATK = 0x80; ATK; ATK = (uint8_t)(ATK + 0x20)) {
                BTL(BF_ACTION, ATK) = 0;
                if (BTL(BF_ID, ATK) && !(BTL(BF_STATUS, ATK) & (ST_UNCON | ST_PETRI | ST_PARA | ST_SLEEP | ST_PUZZLE)))
                    PromptPlayerTurnInput();
            }
            for (uint8_t p = 0; p < 0x80; p = (uint8_t)(p + 0x20)) BTL(BF_ACTION, p) = BA_COMPLETE;
        } else {
            SubroutinePlayerTurnInput();
        }
        if (first_round == INITIATIVE_PARTY)
            for (unsigned e = 0x80; e < 0x100; e += 0x20) BTL(BF_ACTION, e) = BA_COMPLETE;
        first_round = INITIATIVE_NORMAL;
        B31_1760();
        B31_14ce(3);
        B31_0cfc();
    }
    roll_end();
    s_fast = 0;
    B31_1759();
    Z(pad1_forced) = 0;
    Z(pad2_forced) = 0;
}

static void InitializePlayerBattler(uint8_t id) {
    WV(2) = id;
    uint16_t p = (uint16_t)(CPU_party_data - 0x40);
    uint8_t x = id;
    do { p = (uint16_t)(p + 0x40); } while (--x);
    w16_set(0, p);
    for (uint8_t y = 1; y < 0x10; y++) BTL(y, ATK) = cpu_read((uint16_t)(p + y));
    for (uint8_t y = 0x14; y < 0x18; y++) BTL(BF_HP + (y - 0x14), ATK) = cpu_read((uint16_t)(p + y));
    BTL(BF_ID, ATK) = 0xff;
    BTL(BF_PID, ATK) = WV(2);
    btl16_set(BF_FULL, ATK, p);
}

static void CopyEnemy(void) {
    const uint8_t x = ATK;
    BTL(BF_LETTER, x) = (uint8_t)(WV(1) << 2);
    const uint16_t p = (uint16_t)(0x8000 + ((uint16_t)WV(0) << 5));
    w16_set(2, p);
    for (uint8_t y = 1; y < 0x18; y++) BTL(y, x) = cpu_read((uint16_t)(p + y));
    BTL(BF_ID, x) = (uint8_t)(Z(enemy_group) + 1);
    btl16_set(BF_FULL, x, p);
    uint8_t a = 0x5e;
    if (WV(1) & 0x80) {
        BTL(BF_MSTATUS, x) |= MS_CALLABLE;
        a = 0;
    }
    BTL(BF_ACTION, x) = a;
}

/* B23_028a: draw an enemy's picture into the nametable, set its
 * attribute columns and its extra sprite. */
static void B23_028a(uint8_t x) {
    if (BTL(BF_MSTATUS, x) & MS_CALLABLE) BTL(BF_ID, x) = 0;
    BTL(BF_LETTER, x) |= TURN;
    uint8_t y = (uint8_t)((BTL(BF_HP + 1, x) & 0xf0) >> 3);
    w16_set(0, cpu_read16((uint16_t)(CPU_ENEMY_TILE_POINTERS + y)));
    WV(6) = (uint8_t)((BTL(BF_OFF + 1, x) & 0xe0) >> 5);
    WV(2) = ind_rd(0x60, 0);
    WV(3) = ind_rd(0x60, 1);
    uint8_t count = (uint8_t)(ind_rd(0x60, 2) - WV(6) + 1);
    uint8_t a = 0xe0;
    do { a = (uint8_t)(a + 0x20); } while (--count);
    WV(4) = a;
    y = (uint8_t)((uint8_t)(V5A << 2) + TURN);
    WV(5) = cpu_read((uint16_t)(CPU_battle_positionings + y));
    a = (uint8_t)((BTL(BF_HP + 1, x) & 0x0c) >> 2);
    y = WV(5);
    uint8_t n = 0;
    do { B1(y) = a; y++; n++; } while (n != WV(3));

    int c = 0;
    uint8_t s = adc8(WV(5), WV(4), &c);
    s = adc8(s, 0x80, &c);
    WV(4) = s;
    WV(5) = adc8(0, 0x21, &c);
    WV(8) = WV(4) & 0xe0;
    a = WV(5) & 0x03;
    a = lsr8(a, &c);
    WV(8) = ror8(WV(8), &c);
    a = lsr8(a, &c);
    WV(8) = ror8(WV(8), &c);
    WV(8) = (uint8_t)(WV(8) - 0x19);
    WV(9) = (uint8_t)((uint8_t)(WV(4) << 3) - 0x10);
    uint8_t xx = (uint8_t)(TURN + 1);
    a = 0xc0;
    do { a = (uint8_t)(a + 0x40); } while (--xx);
    WV(6) = a;

    y = 2;
    do {
        PpuSync();
        uint8_t qx = 0;
        Q(qx++) = 5; /* PPU_WRITE */
        Q(qx) = WV(3);
        WV(7) = WV(3);
        qx++;
        Q(qx++) = WV(5);
        Q(qx) = WV(4);
        do {
            y++;
            const uint8_t t = (uint8_t)(ind_rd(0x60, y) + WV(6));
            qx++;
            Q(qx) = t;
        } while (--WV(7));
        qx++;
        Q(qx) = 0;
        w16_set(4, (uint16_t)(w16(4) + 0x20));
        Z(nmi_data_offset) = 0;
        Z(new_animation_timer) = 0x80;
    } while (--WV(2));

    x = ATK;
    a = BTL(BF_PP + 1, x) & 0xfc;
    if (!a) return;
    a = (uint8_t)(a >> 2);
    WV(0) = a;
    const uint16_t ex = (uint16_t)(CPU_battle_extra_tiles + (uint8_t)(a * 3));
    w16_set(0, ex);
    BTL(BF_TARGET, x) = cpu_read(ex);
    const uint8_t so = (uint8_t)(TURN << 3);
    SPR_OBJ(so, 0) = 0;
    SPR_OBJ(so, 1) = 0;
    SPR_OBJ(so, 4) = 0;
    SPR_OBJ(so, 5) = 0;
    SPR_OBJ(so, 2) = WV(9);
    SPR_OBJ(so, 3) = WV(8);
    SPR_OBJ(so, 6) = cpu_read((uint16_t)(ex + 1));
    SPR_OBJ(so, 7) = cpu_read((uint16_t)(ex + 2));
}

/* Fill 64 bytes at PPU address hi:lo with $FF. */
static void ClearNametableAttribute(uint8_t hi, uint8_t lo) {
    PpuSync();
    Q(2) = hi;
    Q(3) = lo;
    Q(0) = 8; /* PPU_WRITE_BYTE */
    Q(1) = 0x40;
    Q(4) = 0xff;
    Q(5) = 0;
    Z(new_animation_timer) = 0x80;
    Z(nmi_data_offset) = 0;
}

/* ------------------------------------------------------------------ */
/* Messages                                                            */

static uint8_t B23_0479(void) {
    Z(ntbl_y) = (uint8_t)((uint8_t)(BV52 << 1) + 3);
    if (ind_rd(BZ_BV50, 0) == 3) {
        Z(ntbl_x) = 0x0f;
        B31_15c2();
        if (!++BV50) BV51++;
        if (ind_rd(BZ_BV50, 0) == 2) return 2;
    }
    if (VER_JP) {
        /* MOTHER: the message is still a text id here (GetTextData). */
        Z(UNK_70) = 0x13;
        Z(ntbl_x) = 7;
        PpuSync();
        Z(tilepack_ptr) = BV50;
        Z(text_id) = BV51;
        GetTextData();
        PRINT_STRING();
        B30_07af(1);
        return Z(UNK_72);
    }
    Z(UNK_70) = RT_ON() ? 0 : 0x16;
    Z(ntbl_x) = RT_ON() ? 3 : 5;
    PpuSync();
    Z(tilepack_ptr) = BV50;
    Z1(tilepack_ptr) = BV51;
    PRINT_STRING();
    B30_07af(1);
    return Z(UNK_72);
}

/* B23_04e0 (VER_JP): move the queued row at x up one tile row; x steps to
 * the next queue entry. */
static uint8_t B23_04e0(uint8_t x) {
    int c = 1;
    Q(x + 3) = sbc8(Q(x + 3), 0x20, &c);
    Q(x + 2) = sbc8(Q(x + 2), 0, &c);
    WV(0) = (uint8_t)(Q(x + 1) + 4); /* UNK_60 */
    return (uint8_t)(x + WV(0));
}

/* B23_04d6: replay the queue from x. */
static void B23_04d6(uint8_t x) {
    PpuSync();
    Z(nmi_data_offset) = x;
    Z(new_animation_timer) = 0x80;
}

/* B23_04bf: move two queued rows up, replay from the first. */
static void B23_04bf(uint8_t x) {
    B23_04e0(B23_04e0(x));
    B23_04d6(x);
}

/* B23_04cc: move two queued rows up, replay from the second. */
static void B23_04cc(uint8_t x) {
    x = B23_04e0(x);
    B23_04e0(x);
    B23_04d6(x);
}

/* DisplayText_battle (VER_JP): MOTHER scrolls the message window by moving
 * the rows read back into the NMI queue, and has no check descriptions. */
static void DisplayText_battle_jp(uint8_t a) {
    B23_04bb();
    BANKSWAP_L00();
    const uint16_t p = (uint16_t)(CPU_Battle_Text + a * 2);
    w16_set(0, p);
    BV50 = cpu_read(p);
    BV51 = cpu_read((uint16_t)(p + 1));
    for (;;) {
        /* PrintChar */
        if (BV52 == 3) {
            B23_04cc(0xca);
            B23_04bf(0x94);
            B23_04bf(0x5e);
            PpuSync();
            B31_14ce(6);
            BANKSWAP_L00();
            B23_04bf(0x94);
            B23_04bf(0x5e);
            PpuSync();
            B31_14ce(5);
            BANKSWAP_L00();
            BV52--;
        }
        const uint8_t r = B23_0479();
        if (r == 2) break;
        BV52++;
        if (r == 0) break;
        BV50 = Z(tilepack_ptr);
        BV51 = Z1(tilepack_ptr);
    }
    BANKSWAP_L16();
    WaitXFrames(message_pause());
}

/* DisplayText_battle: print battle message a ($FF: the target's check
 * description) in the message window, scrolling as rows fill. */
static void DisplayText_battle_body(uint8_t a);
static int s_roll_text_busy, s_roll_dirty;
/* The pause after each battle message: the message speed's (the game's
 * battle_message_speed). With Remove Battle Delay (port option), a shorter
 * one for the same Message speed: Slowest to Fastest 33, 25, 17, 5 or 0
 * frames (the original's 65 to 1, MOTHER Restored's 50 to 10). */
static uint8_t message_pause(void) {
    static const uint8_t k_quick[5] = { 33, 25, 17, 5, 0 };
    const int s = battle_quick() ? setup_choice_get(3) : -1;
    return s >= 0 && s < 5 ? k_quick[s] : cpu_read(CPU_battle_message_speed);
}
static void message_wait(void) {
    WaitXFrames(message_pause());
}
static void roll_digits(uint8_t y, int col, uint16_t to);
static void roll_redraw(void);
static int roll_can_redraw(void);

/* The battle's messages; the rolling HP meter redraws only between them
 * (the status window's drawing shares the text cursor). */
/* Instant win on the field (battle_fixed.c battle_instant_show): the
 * battle's messages go into the map's dialogue box, read from the same
 * Battle_Text table, with the [attacker] / [target] names set up as for
 * the battle log. */
static int s_field_text;
void battle_field_text(int on) { s_field_text = on; }

/* The numbers a battle message prints ($23: level-up gains at $58-$5D and
 * the like) wait in zero page while the map's dialogue shows its "more"
 * arrow, which the map's frames reuse: they are kept and put back. */
static uint8_t s_field_zp[0x30];
static void field_text_numbers(void) { memcpy(&g_ram[0x40], s_field_zp, sizeof(s_field_zp)); }

void DisplayText_battle(uint8_t a) {
    if (s_field_text) {
        if (!a || a == 0xff) return;
        B23_04bb();
        BANKSWAP_L00();
        const uint16_t p = (uint16_t)(CPU_Battle_Text + a * 2);
        Z(tilepack_ptr) = cpu_read(p);
        Z(text_id) = cpu_read((uint16_t)(p + 1));
        const uint8_t keep = g_ram[RAM_current_banks + BANK_PRGA000];
        BANK_SWAP(0x13, BANK_PRGA000); /* the text engine's choicers */
        memcpy(s_field_zp, &g_ram[0x40], sizeof(s_field_zp));
        g_text_after_break = field_text_numbers;
        g_text_battle = 1;
        O_PrintText();
        g_text_battle = 0;
        g_text_after_break = NULL;
        BANK_SWAP(keep, BANK_PRGA000);
        BANKSWAP_L16();
        return;
    }
    s_roll_text_busy++;
    DisplayText_battle_body(a);
    s_roll_text_busy--;
    if (s_roll_dirty && roll_can_redraw()) roll_redraw();
}

static void DisplayText_battle_body(uint8_t a) {
    if (!a) return;
    if (VER_JP) { DisplayText_battle_jp(a); return; }
    B23_04bb();
    BANKSWAP_L00();
    if (a == 0xff) {
        /* Description text follows from the enemy's data address. */
        const uint8_t y = TGT;
        int c = 1;
        Z(tilepack_ptr) = sbc8(BTL(BF_FULL, y), 0x00, &c);
        uint8_t hi = sbc8(BTL(BF_FULL + 1, y), 0x80, &c);
        for (int i = 0; i < 3; i++) {
            Z(tilepack_ptr) = asl8(Z(tilepack_ptr), &c);
            hi = rol8(hi, &c);
        }
        c = 0;
        Z(tilepack_ptr) = adc8(hi, 20, &c);
        Z(text_id) = adc8(0, 5, &c);
    } else {
        const uint16_t p = (uint16_t)(CPU_Battle_Text + a * 2);
        w16_set(0, p);
        Z(tilepack_ptr) = cpu_read(p);
        Z(text_id) = cpu_read((uint16_t)(p + 1));
    }
    for (;;) {
        /* PrintChar */
        GetTextData();
        BV50 = Z(tilepack_ptr);
        BV51 = Z1(tilepack_ptr);
        if (BV52 == 3) {
            DELAY_PRINT_SCROLL(3);
            BV52--;
        }
        if (RT_ON()) rt_battle_wrap(); /* $8AD0 */
        const uint8_t r = B23_0479();
        if (r == 2) break;
        BV52++;
        if (r == 0) break;
    }
    BANKSWAP_L16();
    message_wait();
}

/* B23_04bb: the [attacker] and [target] name slots at $580 / $588. */
static void name_slot(uint16_t dst, uint8_t x) {
    const uint16_t p = btl16(BF_FULL, x);
    w16_set(0, p);
    const uint8_t lo = cpu_read((uint16_t)(p + 0x18));
    const uint8_t hi = cpu_read((uint16_t)(p + 0x19));
    cpu_write((uint16_t)(dst + 2), hi);
    cpu_write((uint16_t)(dst + 1), lo);
    uint8_t y = 3;
    const uint8_t l = BTL(BF_LETTER, x) & 0x1c;
    if (l && RT_ON()) {
        /* $FEDD: "Name A" with a space and the translation's letter. */
        cpu_write((uint16_t)(dst + 3), 0xa0);
        cpu_write((uint16_t)(dst + 4), (uint8_t)((l >> 2) + 0xc0));
        y = 5;
    } else if (l) {
        cpu_write((uint16_t)(dst + 3), (uint8_t)((l >> 2) + 0x40));
        y = 4;
    }
    cpu_write((uint16_t)(dst + y), 0);
}

static void B23_04bb(void) {
    g_ram[0x580] = 0x21;
    g_ram[0x588] = 0x21;
    w16_set(2, 0x0580);
    name_slot(0x0580, ATK);
    w16_set(2, 0x0588);
    name_slot(0x0588, TGT);
}

/* ------------------------------------------------------------------ */
/* Turn input                                                          */

static int OpenPlayerInputMainMenu(void);
static void EnemyAIRoutine(void);
static void AutoFightRoutine(void);

static void BattleAIDeterminer(void) {
    if (ATK & 0x80) EnemyAIRoutine();
    else AutoFightRoutine();
}

static int is_npc(uint8_t y) { return (BTL(BF_PID, y) & EVE) == EVE; }

/* Returns carry: set to prompt this slot again (B pressed). */
static int PromptPlayerTurnInput(void) {
    if (IS_AUTO || (ATK & 0x80) || is_npc(ATK)) {
        BattleAIDeterminer();
    } else {
        /* EarthBound's half-speed meter while this member chooses
         * (BATTLE_SELECTION_MENU), full again once a command is given. */
        s_roll_menu = 1;
        const int back = OpenPlayerInputMainMenu();
        s_roll_menu = 0;
        if (back) return 1;
        if (IS_AUTO) BattleAIDeterminer();
    }
    const uint8_t a = BTL(BF_ACTION, ATK);
    if (a == BA_ENEMY_GUARD || a == BA_PLAYER_GUARD) BTL(BF_MSTATUS, ATK) |= MS_GUARD;
    return 0;
}

static void SubroutinePlayerTurnInput(void) {
    ATK = 0;
    for (;;) {
        const uint8_t y = ATK;
        BTL(BF_ACTION, y) = 0;
        BTL(BF_MSTATUS, y) &= (uint8_t)~MS_GUARD;
        if (BTL(BF_ID, y) &&
            !(BTL(BF_STATUS, y) & (ST_UNCON | ST_PETRI | ST_PARA | ST_SLEEP | ST_PUZZLE)) &&
            !(BTL(BF_MSTATUS, y) & MS_BIND)) {
            if (PromptPlayerTurnInput()) continue;
        }
        ATK = (uint8_t)(ATK + 0x20);
        if (!ATK) return;
    }
}

/* LoadPlayerBattlerLearnedPSIs: ptr_chara = the attacker's PSI bits. */
static void LoadPlayerBattlerLearnedPSIs(void) {
    const uint16_t p = (uint16_t)(btl16(BF_FULL, ATK) + 0x30);
    Z(UNK_50 + 0xc) = (uint8_t)p;
    g_ram[BZ_CHARA + 1] = (uint8_t)(p >> 8);
}

static int SubtractPP(void) {
    return roll_goal_of(ATK, ROLL_PP) >= (uint16_t)(INNUM | (INNUM1 << 8));
}

static int SetCarryAttackerNotBlocked(void) {
    return !(BTL(BF_MSTATUS, ATK) & MS_BLOCK);
}

/* Carry clear when the attacker knows the PSI, can pay for it and is
 * not blocked; the action is set either way once it is known. */
static int TryAddingPSIBattleAction(uint8_t psi) {
    WV(0) = psi;
    LoadPlayerBattlerLearnedPSIs();
    const uint8_t y = (uint8_t)(psi >> 3);
    const uint8_t bit = (uint8_t)(0x80 >> (psi & 7));
    WV(1) = bit;
    if (!(chara(y) & bit)) return 1;
    const uint16_t p = (uint16_t)(CPU_PSI_Data + (uint16_t)psi * 8);
    w16_set(0, p);
    BANKSWAP_L00();
    BTL(BF_ACTION, ATK) = cpu_read((uint16_t)(p + 5));
    INNUM = cpu_read((uint16_t)(p + 7));
    INNUM1 = 0;
    BANKSWAP_L16();
    if (!SubtractPP()) return 1;
    if (!SetCarryAttackerNotBlocked()) return 1;
    return 0;
}

static void AutoBash(void) {
    BTL(BF_ACTION, ATK) = BA_BASH;
    uint8_t y;
    do {
        y = (uint8_t)((RNG_BYTE() & 0xe0) | 0x80);
    } while (!BTL(BF_ID, y) || (BTL(BF_STATUS, y) & 0x80));
    BTL(BF_TARGET, ATK) = y;
}

static void store_target(void) { BTL(BF_TARGET, ATK) = TGT; }

static void B23_05e9(void);

static void AutoLifeup(void) {
    if (!TryAddingPSIBattleAction(0x0a) || !TryAddingPSIBattleAction(0x09) ||
        !TryAddingPSIBattleAction(0x08)) {
        store_target();
        return;
    }
    uint8_t ba, slot;
    if (CLC_FindFoodInInventory(ATK, &ba, &slot)) { B23_05e9(); return; }
    if ((ba == 0x7c && !VER_JP) || ba == 0x84) { B23_05e9(); return; }
    BTL(BF_TEMP, ATK) = slot;
    BTL(BF_ACTION, ATK) = ba;
    store_target();
}

static void AutoHealing(void) {
    const uint8_t s = BTL(BF_STATUS, TGT);
    int stage;
    if (s & ST_PARA) stage = 0;
    else if (s & ST_SLEEP) stage = 1;
    else if (s & ST_PETRI) stage = 2;
    else { AutoBash(); return; }
    static const uint8_t k_psi[3] = { 0x11, 0x13, 0x12 }; /* Beta, Pi, Gamma */
    for (; stage < 3; stage++) {
        if (!TryAddingPSIBattleAction(k_psi[stage])) { store_target(); return; }
    }
    AutoBash();
}

static void B23_05e9(void) {
    for (uint8_t y = 0; y < 0x80; y = (uint8_t)(y + 0x20)) {
        TGT = y;
        if (!BTL(BF_ID, y) || is_npc(y)) continue;
        const uint8_t s = BTL(BF_STATUS, y);
        if (s & 0x80) continue;
        if (s & 0x70) { AutoHealing(); return; }
    }
    AutoBash();
}

static void B23_0611(void) {
    if (!TryAddingPSIBattleAction(0x0c)) return;
    if (!TryAddingPSIBattleAction(0x0b)) return;
    AutoLifeup();
}

static void B23_05a0(void) {
    uint8_t y;
    for (y = 0; y < 0x80; y = (uint8_t)(y + 0x20)) {
        TGT = y;
        if (!BTL(BF_ID, y) || (BTL(BF_STATUS, y) & 0x80) || is_npc(y)) continue;
        if (!B31_1673(y)) break;
    }
    if (y >= 0x80) { B23_05e9(); return; }
    uint8_t x = 0;
    for (y = 0; y < 0x80; y = (uint8_t)(y + 0x20)) {
        if (!BTL(BF_ID, y) || (BTL(BF_STATUS, y) & 0x80)) continue;
        if (B31_1673(y)) continue;
        x++;
        TGT = y;
    }
    if (x < 1) B23_0611();
    else AutoLifeup();
}

static void AutoSuperHealing(void) {
    if (TryAddingPSIBattleAction(0x14)) { B23_05a0(); return; }
    store_target();
}

static void AutoFightRoutine(void) {
    for (uint8_t y = 0; y < 0x80; y = (uint8_t)(y + 0x20)) {
        TGT = y;
        if (!BTL(BF_ID, y) || is_npc(y)) continue;
        if (BTL(BF_STATUS, y) & 0x80) { AutoSuperHealing(); return; }
    }
    B23_05a0();
}

static void B23_07ab(void) {
    uint8_t y;
    do { y = RNG_BYTE() & 0xe0; } while (!BTL(BF_ID, y) || (BTL(BF_STATUS, y) & 0x80));
    TGT = y;
}

static int TargetSpecificPlayer(uint8_t x, uint8_t id) {
    if (WRAMB(CPU_party_members + x) != id) return 0;
    const uint8_t y = (uint8_t)(x << 5);
    if (!BTL(BF_ID, y) || (BTL(BF_STATUS, y) & 0x80)) return 0;
    TGT = y;
    return 1;
}

static int find_player(uint8_t id) {
    for (int x = 3; x >= 0; x--) if (TargetSpecificPlayer((uint8_t)x, id)) return 1;
    return 0;
}

static void EnemyAIRoutine(void) {
    const uint8_t r = RNG_BYTE() & 7;
    const uint8_t a = BTL(BF_MOVES + r, ATK);
    BTL(BF_ACTION, ATK) = a;
    const uint8_t t = TargetingFromActionID(a);
    jmptable_regs(CPU_EnemyAIRoutine);
    switch (t) {
    case 0: break;
    case 1: /* AITargetsPlayerRoutine */
        do { B23_07ab(); } while (!(TGT & 0x80));
        break;
    case 2: /* AISelectTargetRoutine */
        if (ATK & 0x80) {
            if (BSCRIPT == BSCRIPT_REDROBO && find_player(EVE)) break;
            if (BSCRIPT == BSCRIPT_BLUEROBO) {
                if (find_player(NINTEN) || find_player(ANA) || find_player(TEDDY)) break;
            }
            if (find_player(FLYING_MAN)) break;
        }
        do { B23_07ab(); } while (TGT & 0x80);
        break;
    default:
        fprintf(stderr, "[battle] action %02X has targeting 3 (enemy AI)\n", a);
        break;
    }
    store_target(); /* AITargetRoutine_RTS */
}

/* TargetingFromActionID: 0 none, 1/3 our side, 2 the other side. */
static uint8_t TargetingFromActionID(uint8_t a) {
    const uint8_t mask = (uint8_t)(0xc0 >> ((a & 3) * 2));
    WV(0) = mask;
    WV(1) = cpu_read((uint16_t)(CPU_BATargetingTable + (a >> 2))) & mask;
    for (;;) {
        int c;
        WV(0) = lsr8(WV(0), &c);
        if (c) break;
        WV(1) = (uint8_t)(WV(1) >> 1);
    }
    return WV(1);
}

static void DrawSelectionMenu(void) {
    B31_14ce(0x0a);
    B23_04bb();
    BANKSWAP_L00();
    Z(UNK_70) = 0;
    ZW_SET(tilepack_ptr, CPU_ui_thing_tiles11);
    if (VER_JP) { /* MOTHER: through the text id */
        Z(text_id) = (uint8_t)(CPU_ui_thing_tiles11 >> 8);
        GetTextData();
    }
    DrawTilepackClear();
    BANKSWAP_L16();
}

static void B23_0945(uint8_t a) {
    WV(0) = a;
    Z(ntbl_y) = (uint8_t)((MC & 0xfe) + Z(ntbl_y));
    if (MC & 1) Z(ntbl_x) = (uint8_t)(Z(ntbl_x) + WV(0));
    B31_14ce(0x0d);
}

static uint8_t SelectionMenuCheckScenario(void) {
    uint16_t p = CPU_battle_commands_normal;
    if (VER_JP) {
        /* MOTHER checks the battle script, not the event flag. */
        if (BSCRIPT == BSCRIPT_GIEGUE_FIGHTING) p = CPU_battle_commands_giegue;
        else if (BSCRIPT == BSCRIPT_TEDDY) p = CPU_battle_commands_teddyfight;
    } else if (BSCRIPT == BSCRIPT_TEDDY) p = CPU_battle_commands_teddyfight;
    else if (g_wram[RAM_event_flags - 0x6000 + 28] & 0x80) p = CPU_battle_commands_giegue;
    ZW_SET(UNK_84, p);
    ZW_SET(UNK_80, CPU_battle_commands_choicer);
    B31_0f3f();
    if (MC1 & 0x40) return 8;
    B23_0945(9);
    return MC;
}

/* B23_09b3: list the living targets on one side ($590 holds their
 * offsets + 1). */
static void B23_09b3(void) {
    Z(ntbl_y) = 0x12;
    M590(1) = M590(2) = M590(3) = M590(4) = 0;
    uint8_t x = 1;
    M590(0) = x;
    const uint8_t save = TGT;
    for (uint8_t k = 4; k; k--) {
        const uint8_t y = TGT;
        if (BTL(BF_ID, y) && ((y & 0x80) || (BTL(BF_PID, y) & 6) != 6)) {
            M590(x) = (uint8_t)(y + 1);
            x++;
            B23_04bb();
            B31_14ce(0x0c);
            Z(ntbl_y)++;
        }
        TGT = (uint8_t)(TGT + 0x20);
    }
    TGT = save;
}

/* Carry set when cancelled. */
static int B23_0991(void) {
    for (;;) {
        B31_14ce(0x0b);
        B23_09b3();
        ZW_SET(UNK_80, CPU_battle_whichenemy_choicer);
        PRINT_CURR_CHOICER();
        if (MC1 & 0x40) return 1;
        if (MC1 & 0x80) return 0;
    }
}

/* Choose a target for action a if it needs one. Carry set: cancelled. */
static int B23_0962(uint8_t a) {
    const uint8_t t = TargetingFromActionID(a);
    if (!t) return 0;
    WV(0) = (t == 2) ? 0x80 : 0;
    TGT = (uint8_t)((ATK & 0x80) ^ WV(0));
    if (B23_0991()) return 1;
    const uint8_t v = (uint8_t)(M590(1 + MC) - 1);
    TGT = v;
    BTL(BF_TARGET, ATK) = v;
    return 0;
}

static void GetItemPointer(uint8_t a) {
    w16_set(2, (uint16_t)(CPU_ItemTable + (uint16_t)a * 8));
}

static void GetInventoryPointer_battle(uint8_t y) {
    w16_set(0, (uint16_t)(btl16(BF_FULL, y) + 0x20));
}

static void StoreItemName(void) {
    BANKSWAP_L00();
    if (RT_ON()) rt_item_article(); /* $FEF2 */
    M590(0) = 0x21;
    M590(1) = ind_rd(0x62, 0);
    M590(2) = ind_rd(0x62, 1);
    M590(3) = 0;
    BANKSWAP_L16();
}

/* B23_0c49: carry set if the attacker can't use the item (W62). */
static int B23_0c49(uint8_t y) {
    BANKSWAP_L00();
    WV(4) = BTL(BF_PID, y);
    uint8_t x = WV(4), a = 0;
    int c = 1;
    do { a = rol8(a, &c); } while (--x);
    WV(7) = a;
    const uint8_t f = ind_rd(0x62, 2);
    BANKSWAP_L16();
    return !(f & WV(7));
}

static void list_cell(uint8_t y) {
    Z(ntbl_x) = cpu_read((uint16_t)(CPU_B22_1fb1 + 1 + (y & 1)));
    Z(ntbl_y) = cpu_read((uint16_t)(CPU_B22_1fb1 + 3 + (y >> 1)));
}

static void B23_0a67(void) {
    for (uint8_t y = 0; y < 8; y++) {
        list_cell(y);
        const uint8_t a = chara(y);
        if (!a) continue;
        GetItemPointer(a);
        BANKSWAP_L00();
        g_ram[0x588] = 4;
        g_ram[0x589] = ind_rd(0x62, 0);
        g_ram[0x58a] = ind_rd(0x62, 1);
        B31_14ce(0x0f);
    }
}

static int B23_0ae9(void) {
    for (;;) {
        ZW_SET(UNK_80, CPU_battle_goods_choicer);
        Z(UNK_84) = g_ram[BZ_CHARA];
        Z1(UNK_84) = g_ram[BZ_CHARA + 1];
        B31_0f3f();
        if (MC1 & 0x40) return 1;
        if (MC1 & 0x80) {
            B23_0945(0x0c);
            return 0;
        }
    }
}

/* Goods: pick an item and its target. Carry set: back to the menu. */
static int B23_0a08(void) {
    B31_14ce(0x0e);
    B23_0a67();
    if (B23_0ae9()) return 1;
    BTL(BF_TEMP, ATK) = MC;
    GetItemPointer(chara(MC));
    uint8_t msg;
    if (B23_0c49(ATK)) {
        B23_04bb();
        msg = 0x14;
    } else {
        BANKSWAP_L00();
        const uint8_t ba = ind_rd(0x62, 5);
        BANKSWAP_L16();
        if (ba) {
            BTL(BF_ACTION, ATK) = ba;
            return B23_0962(ba);
        }
        msg = 0x10;
        BANKSWAP_L00();
        const uint8_t pw = ind_rd(0x62, 3);
        BANKSWAP_L16();
        if (pw) msg = 0x11;
    }
    B31_14ce(msg);
    WaitABPressed();
    return 1;
}

static void LoadandDoPSIMenu(uint8_t y) {
    WV(0) = (uint8_t)(y << 3);
    WV(1) = 0x80;
    uint8_t x = 0;
    for (;;) {
        B1(x) = 0;
        if (chara(y) & WV(1)) B1(x) = WV(0);
        WV(0)++;
        x++;
        int c;
        WV(1) = lsr8(WV(1), &c);
        if (c) break;
    }
    for (uint8_t i = 0; i < 8; i++) {
        list_cell(i);
        const uint8_t a = B1(i);
        if (!a) continue;
        GetPsiDataPointer(a);
        BANKSWAP_L00();
        g_ram[0x588] = 4;
        g_ram[0x589] = ind_rd(0x62, 0);
        g_ram[0x58a] = ind_rd(0x62, 1);
        B31_14ce(0x0f);
    }
}

/* 0: next page, 1: chose a PSI, 2: back. */
static uint8_t BtlDoPSIPageChoicer(void) {
    for (;;) {
        ZW_SET(UNK_80, CPU_battle_psipage_choicer);
        PRINT_CURR_CHOICER();
        uint8_t m = MC1;
        if (m & 6) {
            ZW_SET(UNK_80, CPU_battle_psi_choicer);
            PRINT_CURR_CHOICER();
            m = MC1;
            if (m & 8) continue;
            if (m & 0x40) return 2;
            if (m & 0x80) return 1;
            continue;
        }
        if (m & 0x81) return 0;
        if (m & 0x40) return 2;
    }
}

static int BtlOpenPSIMenu(void) {
    uint8_t y = 1;
    for (;;) {
        if (chara(y)) {
            B31_14ce(0x0e);
            B31_14ce(0x12);
            LoadandDoPSIMenu(y);
            const uint8_t x = BtlDoPSIPageChoicer();
            if (x == 1) {
                GetPsiDataPointer(B1(MC));
                BANKSWAP_L00();
                const uint8_t ba = ind_rd(0x62, 5);
                if (!ba) {
                    B31_14ce(0x10);
                    WaitABPressed();
                    return 1;
                }
                BTL(BF_ACTION, ATK) = ba;
                BANKSWAP_L16();
                return B23_0962(ba);
            }
            if (x == 2) return 1;
        }
        y++;
        if (y == 8) y = 1;
    }
}

static int SelectBack(void) {
    for (;;) {
        if (!ATK) return 1;
        ATK = (uint8_t)(ATK - 0x20);
        const uint8_t y = ATK;
        if (!BTL(BF_ID, y)) continue;
        if (BTL(BF_STATUS, y) & 0x80) continue;
        if (BTL(BF_STATUS, y) & (ST_UNCON | ST_PETRI | ST_PARA | ST_SLEEP | ST_PUZZLE)) continue;
        if (BTL(BF_MSTATUS, y) & MS_BIND) continue;
        return 1;
    }
}

/* The command menu. Carry set: go back a character. */
static int OpenPlayerInputMainMenu(void) {
    DrawSelectionMenu();
    for (;;) {
        /* UpdatePlayerinputMainMenu */
        B31_14ce((VER_JP ? BSCRIPT == BSCRIPT_GIEGUE_FIGHTING : (g_wram[RAM_event_flags - 0x6000 + 28] & 0x80) != 0) ? 0x13 : 2);
        const uint8_t sel = SelectionMenuCheckScenario();
        jmptable_regs(CPU_UpdatePlayerinputMainMenu);
        switch (sel) {
        case 0: /* Fight */
            BTL(BF_ACTION, ATK) = BA_BASH;
            if (!B23_0962(BA_BASH)) return 0;
            continue;
        case 1: { /* Auto */
            PpuSync();
            IS_AUTO = 1;
            const uint8_t so = 0x1c * 8;
            SPR_OBJ(so, 6) = (uint8_t)CPU_SPRITEDEF_AUTOBATTLER;
            SPR_OBJ(so, 7) = (uint8_t)(CPU_SPRITEDEF_AUTOBATTLER >> 8);
            SPR_OBJ(so, 0) = 4;
            SPR_OBJ(so, 1) = 0;
            SPR_OBJ(so, 4) = 0;
            SPR_OBJ(so, 5) = 0;
            SPR_OBJ(so, 2) = 0xd0;
            SPR_OBJ(so, 3) = 0x47;
            Z(new_animation_timer) = 1;
            return 0;
        }
        case 2: { /* PSI */
            LoadPlayerBattlerLearnedPSIs();
            WV(0) = 0;
            for (uint8_t y = 7; y; y--) WV(0) |= chara(y);
            if (!WV(0)) continue;
            if (BtlOpenPSIMenu()) { DrawSelectionMenu(); continue; }
            return 0;
        }
        case 3: /* Guard */
            BTL(BF_ACTION, ATK) = BA_PLAYER_GUARD;
            return 0;
        case 4: { /* Goods */
            const uint16_t p = (uint16_t)(btl16(BF_FULL, ATK) + 0x20);
            g_ram[BZ_CHARA] = (uint8_t)p;
            g_ram[BZ_CHARA + 1] = (uint8_t)(p >> 8);
            WV(0) = 0;
            for (int y = 7; y >= 0; y--) WV(0) |= chara((uint8_t)y);
            if (!WV(0)) continue;
            if (B23_0a08()) { DrawSelectionMenu(); continue; }
            return 0;
        }
        case 5: /* Run */
            BTL(BF_ACTION, ATK) = 0x48;
            return 0;
        case 6: { /* Check */
            TGT = 0x80;
            if (B23_0991()) continue;
            const uint8_t v = (uint8_t)(M590(1 + MC) - 1);
            TGT = v;
            BTL(BF_TARGET, ATK) = v;
            BTL(BF_ACTION, ATK) = 0x6f;
            return 0;
        }
        case 7: /* Sing */
            BTL(BF_ACTION, ATK) = BA_SING;
            return 0;
        default: /* B: back */
            return SelectBack();
        }
    }
}

/* ------------------------------------------------------------------ */
/* Turns                                                               */

static int BattleDrawEffect(void) {
    if (BSCRIPT != BSCRIPT_TEDDY) {
        WaitXFrames(100);
        DisplayText_battle(0x92);
    }
    return 1;
}

static void SortTurnOrder(void) {
    WV(0) = 0;
    WV(1) = 0;
    do {
        const uint8_t y = WV(0);
        const uint8_t a = BTL(BF_ACTION, y);
        if (a != BA_COMPLETE) {
            if (a == 0x5e) { ATK = y; return; }
            const uint8_t s = RNGifySpeed(BTL(BF_SPD, y));
            if (s >= WV(1)) {
                WV(1) = s;
                WV(2) = WV(0);
            }
        }
        WV(0) = (uint8_t)(WV(0) + 0x20);
    } while (WV(0));
    ATK = WV(2);
}

static void DoBattlerTurn(void) {
    const uint8_t y = ATK;
    if (!BTL(BF_ID, y)) { DisplayText_battle2(0); return; }
    if (BTL(BF_STATUS, y) & ST_UNCON) { DisplayText_battle2(0); return; }
    if (BTL(BF_STATUS, y) & ST_PETRI) { DisplayText_battle2(0x47); return; }
    if (BTL(BF_STATUS, y) & ST_PARA) { DisplayText_battle2(0x46); return; }
    if (BTL(BF_STATUS, y) & ST_SLEEP) {
        if (!(RNG_BYTE() & 0xe0)) {
            BTL(BF_STATUS, y) &= (uint8_t)~ST_SLEEP;
            TGT = y;
            B31_15e5();
            DisplayText_battle2(0x8e);
        } else {
            DisplayText_battle2(0x3c);
        }
        return;
    }
    if (BTL(BF_STATUS, y) & ST_PUZZLE) { DisplayText_battle2(0x68); return; }
    if ((BTL(BF_MSTATUS, y) & MS_ASTHMA) && BTL(BF_ACTION, y) != BA_ASTHMA_SPRAY) {
        DisplayText_battle2(0x56);
        return;
    }
    if (BTL(BF_MSTATUS, y) & MS_BIND) {
        if (!(RNG_BYTE() & 0xc0)) {
            BTL(BF_MSTATUS, y) &= (uint8_t)~MS_BIND;
            DisplayText_battle2(0x8b);
        } else {
            DisplayText_battle2(0x1c);
        }
        return;
    }
    if (BTL(BF_STATUS, y) & ST_CONFUSE) DisplayText_battle(0x3a);
    PerformBattleAction2(BTL(BF_ACTION, ATK));
}

/* Carry set when the battle is over. */
static int BattleTurnEngine(void) {
    roll_check_dead();
    if (ConcludeBattle()) return 1;
    for (uint8_t x = 8; x; x--) {
        SortTurnOrder();
        roll_check_dead(); /* between actions, as EarthBound */
        DoBattlerTurn();
        BTL(BF_ACTION, ATK) = BA_COMPLETE;
        /* The enemies down: a final attack's damage rolls down first. */
        if (!(g_ram[RAM_BATTLER_ENEMY1] | g_ram[RAM_BATTLER_ENEMY2] | g_ram[RAM_BATTLER_ENEMY3] | g_ram[RAM_BATTLER_ENEMY4]))
            roll_settle();
        roll_check_dead();
        if (ConcludeBattle()) return 1;
    }
    if (!--TURN) return BattleDrawEffect();
    return 0;
}

/* ------------------------------------------------------------------ */
/* Battle-action scripts                                               */

static void PerformBattleAction2(uint8_t a) {
    const uint16_t p = (uint16_t)(CPU_BATTLE_ACTION_POINTERS + (uint16_t)a * 2);
    w16_set(0, p);
    V5E = cpu_read(p);
    V5F = cpu_read((uint16_t)(p + 1));
    BattleScriptInterpreter();
}

static void AdvanceScriptPtr(uint8_t a) {
    const uint16_t p = (uint16_t)((V5E | (V5F << 8)) + a);
    V5E = (uint8_t)p;
    V5F = (uint8_t)(p >> 8);
}

static void ScriptJump(void) {
    const uint8_t lo = S(1);
    V5F = S(2);
    V5E = lo;
}

static void MOV_input_output(void) {
    WV(0) = INNUM;
    WV(1) = INNUM1;
    RNG_WORD();
}

static void PlaySFX_X_PrintText_A(uint8_t x, uint8_t a) {
    if (x) PlayBattleSFX(x);
    B31_15e5();
    DisplayText_battle(a);
}

static void PrintNoEffect(void) { DisplayText_battle(0x55); }

/* --- Animations --- */

static void LoadEnemyLetterExtrabits(uint8_t y) {
    g_ram[BZ_CHARA] = BTL(BF_FULL, y);
    g_ram[BZ_CHARA + 1] = BTL(BF_FULL + 1, y);
    WV(4) = BTL(BF_LETTER, y) & 0x03;
    WV(5) = (uint8_t)(WV(4) << 3);
}

static void AnimateEnemyHitRoutine(uint8_t y) {
    const uint8_t x = BTL(BF_LETTER, y) & 3;
    g_ram[0x40 + x] = (uint8_t)(chara(0x1f) | 0x80);
    g_ram[0x45] = 0x80;
    do {
        g_ram[0x44] = WV(0);
        /* Reduce flashing (port option): every 16 frames, not every 2. */
        if (!(WV(0) & (g_config.reduce_flashing ? 15 : 1))) g_ram[0x45] ^= 0x40;
        WaitNMI();
        WV(0) = (uint8_t)(WV(0) + WV(2));
    } while (WV(0) != WV(1));
}

static void EnemyLongFlashing(uint8_t y) {
    LoadEnemyLetterExtrabits(y);
    BTL(BF_STATUS, y) &= (uint8_t)~ST_UNCON;
    WV(0) = 0x22;
    WV(1) = 0xff;
    WV(2) = 0xff;
    AnimateEnemyHitRoutine(y);
    g_ram[0x45] = 0;
    const uint8_t x = BTL(BF_LETTER, y) & 0x03;
    g_ram[RAM_UNK_40 + x] = chara(0x1f);
    SPR_OBJ(WV(5), 0) = BTL(BF_TARGET, y);
    Z(new_animation_timer) = 1;
    WaitNMI();
    Z(new_animation_timer) = 0x80;
}

static void DoEnemyDeadAnimation(uint8_t y) {
    LoadEnemyLetterExtrabits(y);
    SPR_OBJ(WV(5), 0) = 0;
    Z(new_animation_timer) = 1;
    WaitNMI();
    Z(new_animation_timer) = 0x80;
    BTL(BF_ID, y) = 0;
    WV(0) = 0;
    WV(1) = 0x23;
    WV(2) = 1;
    AnimateEnemyHitRoutine(y);
    g_ram[0x40 + (BTL(BF_LETTER, y) & 3)] = 0x7c;
}

static void DoAnimateEnemyHit_body(uint8_t a, uint8_t x);
static void DoAnimateEnemyHit(uint8_t a, uint8_t x) {
    s_roll_text_busy++;
    DoAnimateEnemyHit_body(a, x);
    s_roll_text_busy--;
}

static void DoAnimateEnemyHit_body(uint8_t a, uint8_t x) {
    WV(1) = a;
    WV(0) = x;
    PlayBattleSFX(SFX_Hit);
    LoadEnemyLetterExtrabits(TGT);
    PpuSync();
    /* Remove Battle Delay: one flash, not the attack's count. */
    for (uint8_t n = battle_quick() ? 1 : WV(0); n; n--) {
        /* Reduce flashing (port option): the enemy stays shown and the
         * backdrop black. */
        const uint8_t t = SPR_OBJ(WV(5), 0);
        if (!g_config.reduce_flashing) SPR_OBJ(WV(5), 0) = 0;
        Z(new_animation_timer) = 1;
        WaitNMI();
        g_ram[RAM_UNK_40 + WV(4)] = 0x7c;
        SetBGColorA(g_config.reduce_flashing ? 0x0f : WV(1));
        WaitNMI();
        SPR_OBJ(WV(5), 0) = t;
        Z(new_animation_timer) = 1;
        WaitNMI();
        g_ram[0x40 + WV(4)] = chara(0x1f);
        SetBGColorBlack();
        WaitNMI();
    }
}

static void ANIMATE_LONG_ENEMY(void) {
    PlayBattleSFX(SFX_Hit);
    LoadEnemyLetterExtrabits(TGT);
    const uint8_t save = BTL(BF_TARGET, TGT);
    BTL(BF_TARGET, TGT) = SPR_OBJ(WV(5), 0);
    SPR_OBJ(WV(5), 0) = 0;
    Z(new_animation_timer) = 1;
    WaitNMI();
    Z(new_animation_timer) = 0x80;
    EnemyLongFlashing(TGT);
    BTL(BF_TARGET, TGT) = save;
}

static void AnimateGiegueDefeat(void) {
    for (uint8_t x = 3; x; x--) {
        g_ram[RAM_soundqueue_noise] = Noise_Crit;
        for (uint8_t k = (uint8_t)((RNG_BYTE() & 3) + 1); k; k--) {
            g_ram[RAM_soundqueue_noise] = Noise_Hit;
            DoAnimateEnemyHit(k, 3);
        }
    }
}

static void DoAnimatePlayerHit_body(uint8_t a, uint16_t anim);
/* The rolling HP meter waits for a hit's shake to end before redrawing. */
static void DoAnimatePlayerHit(uint8_t a, uint16_t anim) {
    s_roll_text_busy++;
    DoAnimatePlayerHit_body(a, anim);
    s_roll_text_busy--;
}

static void DoAnimatePlayerHit_body(uint8_t a, uint16_t anim) {
    WV(4) = a;
    w16_set(0, anim);
    PlayBattleSFX(SFX_TakeDamage);
    PpuSync();
    WV(2) = ind_rd(0x60, 0);
    WV(3) = ind_rd(0x60, 1);
    w16_set(0, (uint16_t)(w16(0) + 2));
    if (battle_quick()) WV(2) = 1; /* Remove Battle Delay: one round of the shake */
    do {
        uint8_t y = 0;
        do {
            /* Reduce flashing (port option): the backdrop stays black;
             * Screen shake off: the screen stays put. */
            if ((y & 2) && !g_config.reduce_flashing) SetBGColorA(WV(4));
            else SetBGColorBlack();
            Z(shift_y) = g_config.screen_shake ? ind_rd(0x60, y) : 0; y++;
            Z(shift_x) = g_config.screen_shake ? ind_rd(0x60, y) : 0; y++;
            Z(new_animation_timer) = 1;
            WaitNMI();
        } while (y != WV(3));
    } while (--WV(2));
    Z(shift_x) = 0;
    Z(shift_y) = 0;
    WaitNMI();
    SetBGColorBlack();
}

static void animate(uint8_t enemy_color, uint8_t player_color, uint16_t player_anim) {
    if (TGT & 0x80) DoAnimateEnemyHit(enemy_color, 3);
    else DoAnimatePlayerHit(player_color, player_anim);
}

static void ANIMATE_FAST_PLAYER(void) { DoAnimatePlayerHit(0x0f, CPU_battleanim_Generic_Shake2); }

/* --- Enemies calling for help --- */

static int EnemyJoins(uint8_t y) {
    TGT = y;
    EnemyLongFlashing(y);
    BTL(BF_MSTATUS, TGT) &= (uint8_t)~MS_CALLABLE;
    BTL(BF_ACTION, TGT) = 0;
    BTL(BF_ID, TGT) = BTL(BF_ID, ATK);
    DisplayText_battle(0x42);
    return 1;
}

static int TryEnemyCall(void) {
    for (unsigned y = 0x80; y < 0x100; y += 0x20) {
        if (y == ATK) continue;
        if (BTL(BF_MSTATUS, y) & MS_CALLABLE) return EnemyJoins((uint8_t)y);
    }
    return 0;
}

/* BINST1: effects without arguments. */
static void BINST1_VARIETY(uint8_t n) {
    jsrtable_regs(CPU_BINST1_VARIETY, n);
    switch (n) {
    case 0x0: EnemyLongFlashing(ATK); break; /* ENEMYSPAWN */
    case 0x1: /* RUN */
        if (TGT & 0x80) DoEnemyDeadAnimation(TGT);
        else ENDTYPE = ENDTYPE_RUN;
        break;
    case 0x2: animate(0x0f, 0x0f, CPU_battleanim_Generic_Shake); break;
    case 0x3:
        if (TGT & 0x80) ANIMATE_LONG_ENEMY();
        else DoAnimatePlayerHit(0x0f, CPU_battleanim_Wobble);
        break;
    case 0x4: /* CALLHELP */
        DisplayText_battle(0x2d);
        if (!TryEnemyCall()) DisplayText_battle(0x40);
        break;
    case 0x5: /* SPROUT */
        DisplayText_battle(0x2e);
        if (!TryEnemyCall()) DisplayText_battle(0x41);
        break;
    case 0x6: ENDTYPE = ENDTYPE_DIMENSION_SLIP; break;
    case 0x7: animate(0x16, 0x16, CPU_battleanim_Generic_Shake); break;
    case 0x8: animate(0x12, 0x12, CPU_battleanim_Generic_Shake); break;
    case 0x9: animate(0x31, 0x31, CPU_battleanim_Generic_Shake); break;
    case 0xa: animate(0x28, 0x28, CPU_battleanim_Generic_Shake); break;
    case 0xb: animate(0x2a, 0x2a, CPU_battleanim_Generic_Shake2); break;
    default: fprintf(stderr, "[battle] BINST1 %X\n", n); break;
    }
}

/* --- Targeting (BINST5) --- */

static void TARGET_OPPOSING_LEADER(void) { TGT = (ATK & 0x80) ? 0x00 : 0x80; }
static void TARGET_OUR_LEADER(void) { TGT = (ATK & 0x80) ? 0x80 : 0x00; }

static void BINST5_TARGETING(uint8_t n) {
    jsrtable_regs(CPU_BINST5_TARGETING, n);
    switch (n) {
    case 0: break; /* NOP */
    case 1: /* TARGET_SELECTED */
        if (BTL(BF_STATUS, ATK) & ST_CONFUSE) {
            uint8_t y;
            do { y = RNG_BYTE() & 0xe0; } while (!BTL(BF_ID, y) || (BTL(BF_STATUS, y) & 0x80));
            TGT = y;
        } else {
            TGT = BTL(BF_TARGET, ATK);
        }
        break;
    case 2: /* TARGET_OPPOSING_LEADER */
        if ((BTL(BF_STATUS, ATK) & ST_CONFUSE) && (RNG_BYTE() & 0x80)) TARGET_OUR_LEADER();
        else TARGET_OPPOSING_LEADER();
        break;
    case 3: /* TARGET_OUR_LEADER */
        if ((BTL(BF_STATUS, ATK) & ST_CONFUSE) && (RNG_BYTE() & 0x80)) TARGET_OPPOSING_LEADER();
        else TARGET_OUR_LEADER();
        break;
    case 4: TGT = ATK; break;
    case 5: TARGET_OUR_LEADER(); break;
    case 6: TGT = (uint8_t)(TGT + 0x20); break;
    default: fprintf(stderr, "[battle] BINST5 %X\n", n); break;
    }
}

/* --- Numbers and checks (BINST6) --- */

static void BINST60_SETNUMBASH(void) {
    w16_set(4, btl16(BF_DEF, TGT));
    const uint16_t off = btl16(BF_OFF, ATK);
    w16_set(6, off);
    w16_set(8, off);
    if (off >= w16(4)) {
        w16_set(4, (uint16_t)(w16(4) >> 1));
        w16_set(0, (uint16_t)(w16(6) - w16(4)));
    } else {
        /* SETNUM_WeakBash: (3 * offense - defense) / 4 */
        w16_set(6, (uint16_t)(w16(6) << 1));
        w16_set(6, (uint16_t)(w16(6) + w16(8)));
        const unsigned d = (unsigned)w16(6) - w16(4);
        w16_set(0, (w16(6) >= w16(4)) ? (uint16_t)d : 0);
        w16_set(0, (uint16_t)(w16(0) >> 2));
    }
    if (BSCRIPT == BSCRIPT_TEDDY) {
        WV(0) = (uint8_t)((RNG_BYTE() & 7) | 4);
        WV(1) = 0;
    }
    if (!(WV(0) | WV(1))) WV(0)++;
    INNUM = WV(0);
    INNUM1 = WV(1);
}

static void BINST61_SETNUMCRIT(void) {
    INNUM = BTL(BF_OFF, ATK);
    INNUM1 = BTL(BF_OFF + 1, ATK);
    if (BSCRIPT == BSCRIPT_TEDDY) {
        INNUM = (uint8_t)((RNG_BYTE() & 0x0f) | 0x08);
        INNUM1 = 0;
    }
}

static void BINST63_GIEGUE_SPEECH(void) {
    if (BSCRIPT != BSCRIPT_GIEGUE_YAPPING) return;
    DisplayText_battle(BV55);
    const uint8_t x = (uint8_t)(BV55 + 1);
    if (x == 0x9e) BSCRIPT++;
    BV55 = x;
}

static void BINST65_CHECK(void) {
    DisplayText_battle(0x6a);
    if (VER_JP) {
        /* MOTHER: no check of the battle script; invincible targets fail
         * (BINST_ILLEGAL_MOVE_EFFECT) and anyone else is checked. */
        if (SEC_IsInvinciblityOn()) { DisplayText_battle(0x90); return; }
        goto do_check;
    }
    switch (BSCRIPT) {
    case BSCRIPT_GREYROBO: DisplayText_battle(0x95); return;
    case BSCRIPT_REDROBO: DisplayText_battle(0x94); return;
    case BSCRIPT_BLUEROBO: DisplayText_battle(0x93); return;
    case BSCRIPT_GIEGUE_YAPPING:
    case BSCRIPT_GIEGUE_FIGHTING: DisplayText_battle(0x01); return;
    default: break;
    }
    if (!(TGT & 0x80)) { DisplayText_battle(0x90); return; }
do_check:;
    const uint8_t y = TGT;
    M590(0) = BTL(BF_OFF, y);
    M590(1) = BTL(BF_OFF + 1, y);
    M590(2) = BTL(BF_DEF, y);
    M590(3) = BTL(BF_DEF + 1, y);
    DisplayText_battle(0x24);
    DisplayText_battle(0x25);
    const uint8_t r = BTL(BF_RES, TGT);
    if (r & RS_FIRE) DisplayText_battle(0x6b);
    if (r & RS_ICE) DisplayText_battle(0x6c);
    if (r & RS_ELECTRIC) DisplayText_battle(0x6d);
    if (!(r & RS_IMMUNITY) && (r & RS_INSECT)) DisplayText_battle(0x6f);
    if (!VER_JP) DisplayText_battle(0xff); /* the description; none in MOTHER */
}

static void BINST6_BYTEARG(uint8_t n) {
    jsrtable_regs(CPU_BINST6_BYTEARG, n);
    switch (n) {
    case 0: BINST60_SETNUMBASH(); break;
    case 1: BINST61_SETNUMCRIT(); break;
    case 2: INNUM = WV(4); INNUM1 = 0; break; /* SETNUM */
    case 3: BINST63_GIEGUE_SPEECH(); break;
    case 4: BV57 |= WV(4); break; /* DO_RESISTANCE */
    case 5: BINST65_CHECK(); break;
    case 6: PlayBattleSFX((ATK & 0x80) ? SFX_EnemyAttack : SFX_PlayerAttack); break;
    case 7: BV58 = WV(4); break; /* LOADSOUND */
    case 8: DisplayText_battle(WV(4)); break;
    case 9: PlayBattleSFX(WV(4)); break;
    default: fprintf(stderr, "[battle] BINST6 %X\n", n); break;
    }
}

/* --- Conditionals (BINST7/8): carry = "true" --- */

static void DoFightEquation(void) {
    WV(1) = 1;
    int c = 1;
    WV(0) = sbc8(WV(0), WV(2), &c);
    uint8_t a = sbc8(WV(1), 0, &c);
    a = lsr8(a, &c);
    WV(0) = ror8(WV(0), &c);
    c = 1;
    a = sbc8(WV(0), 0x66, &c);
    if (!c) a = 0;
    WV(0) = a;
    WV(2) = RNG_BYTE();
}

static int LUT_Conditionals(uint8_t n) {
    jsrtable_regs(CPU_LUT_Conditionals, n);
    switch (n) {
    case 0x0: /* NOT_ATTACKER_TARGET_ALIVE */
        if (!BTL(BF_ID, ATK) || (BTL(BF_STATUS, ATK) & 0x80)) return 1;
        /* fallthrough */
    case 0x6: /* NOT_TARGET_ALIVE */
        if (!BTL(BF_ID, TGT) || (BTL(BF_STATUS, TGT) & 0x80)) return 1;
        return 0;
    case 0x1: /* DODGED */
        if (Z(is_tank)) return 0;
        if (BTL(BF_STATUS, TGT) & (ST_PETRI | ST_PARA | ST_SLEEP)) return 0;
        if (BTL(BF_MSTATUS, TGT) & 0x80) return 0;
        WV(0) = BTL(BF_FIT, TGT);
        WV(2) = BTL(BF_FIT, ATK);
        DoFightEquation();
        return WV(0) >= WV(2);
    case 0x2: /* CRIT */
        if (SEC_IsInvinciblityOn()) return 1;
        WV(0) = BTL(BF_FIT, ATK);
        WV(2) = BTL(BF_FIT, TGT);
        DoFightEquation();
        return WV(2) >= WV(0);
    case 0x3: /* BLIND_MISS */
        if (!(BTL(BF_MSTATUS, ATK) & MS_BLIND)) return 1;
        return (RNG_BYTE() & 0x80) != 0;
    case 0x4: /* NOT_USING_TANK */
        if (ATK & 0x80) return 1;
        return Z(is_tank) == 0;
    case 0x5: { /* NO_BADGE */
        const uint8_t y = TGT;
        if (y & 0x80) return 1;
        w16_set(0, btl16(BF_FULL, y));
        for (uint8_t i = 0x20; i < 0x28; i++)
            if (ind_rd(0x60, i) == 0x68) return 0; /* ITEM_BADGE */
        return 1;
    }
    case 0x7: { /* NOT_INSECT */
        const uint8_t r = BTL(BF_RES, TGT);
        if (r & RS_IMMUNITY) return 1;
        return !(r & RS_INSECT);
    }
    case 0x8: return (RNG_BYTE() & 0x80) != 0; /* 50_50 */
    case 0x9: return !(BTL(BF_RES, TGT) & RS_IMMUNITY);
    case 0xa: return !(BTL(BF_RES, TGT) & RS_MENTAL);
    case 0xb: return Z(is_scripted) == 0;
    case 0xc: return !is_npc(TGT);
    case 0xd: return !(BSCRIPT == BSCRIPT_GIEGUE_YAPPING || BSCRIPT == BSCRIPT_GIEGUE_FIGHTING);
    default:
        fprintf(stderr, "[battle] conditional %X\n", n);
        return 0;
    }
}

/* --- Effects (BINST4) --- */

static uint8_t GetValueFromBattlerFulldata(uint8_t x, uint8_t y) {
    w16_set(6, btl16(BF_FULL, x));
    WV(2) = ind_rd(0x66, y);
    int c;
    WV(4) = asl8(WV(2), &c);
    WV(3) = ind_rd(0x66, (uint8_t)(y + 1)) & 0x03;
    WV(5) = rol8(WV(3), &c);
    if (c) { WV(4) = 0xff; WV(5) = 0xff; }
    WV(8) = x;
    return (uint8_t)(y + WV(8));
}

static void CLR_wordvar_0590(void) {
    M590(0) = 0;
    M590(1) = 0;
}

/* Battler stat word at BATTLER+x. */
static uint16_t stat16(uint8_t x) { return (uint16_t)(BTL(0, x) | (BTL(1, x) << 8)); }
static void stat16_set(uint8_t x, uint16_t v) { BTL(0, x) = (uint8_t)v; BTL(1, x) = (uint8_t)(v >> 8); }

static void RaiseBigStatAlreadyLoaded(uint8_t x) {
    unsigned s = (unsigned)stat16(x) + w16(0);
    w16_set(6, (uint16_t)s);
    if (s > 0xffff) w16_set(6, 0xffff);
    if (w16(4) < w16(6)) w16_set(6, w16(4));
    const unsigned d = (unsigned)w16(6) - stat16(x);
    M590(0) = (uint8_t)d;
    M590(1) = (uint8_t)(d >> 8);
    if (w16(6) >= stat16(x) && (d & 0xffff)) {
        stat16_set(x, w16(6));
        return;
    }
    CLR_wordvar_0590();
}

static void RaiseBigStat(uint8_t x, uint8_t y) {
    RaiseBigStatAlreadyLoaded(GetValueFromBattlerFulldata(x, y));
}

static void RaiseSmallStat(uint8_t x, uint8_t y) {
    x = GetValueFromBattlerFulldata(x, y);
    int c = 0;
    WV(6) = adc8(BTL(0, x), WV(0), &c);
    if (c) WV(6) = 0xff;
    if (WV(4) < WV(6)) WV(6) = WV(4);
    M590(1) = 0;
    c = 1;
    M590(0) = sbc8(WV(6), BTL(0, x), &c);
    if (c && M590(0)) { BTL(0, x) = WV(6); return; }
    CLR_wordvar_0590();
}

static void LowerBigStat(uint8_t x, uint8_t y) {
    x = GetValueFromBattlerFulldata(x, y);
    const uint16_t cur = stat16(x);
    uint16_t v = (cur >= w16(0)) ? (uint16_t)(cur - w16(0)) : 0;
    if (y != 0x03 && y != 0x05 && v == 0) v = 1;
    w16_set(6, v);
    const unsigned d = (unsigned)cur - v;
    M590(0) = (uint8_t)d;
    M590(1) = (uint8_t)(d >> 8);
    if (cur >= v && (d & 0xffff)) { stat16_set(x, v); return; }
    CLR_wordvar_0590();
}

static void LowerSmallStat(uint8_t x, uint8_t y) {
    x = GetValueFromBattlerFulldata(x, y);
    int c = 1;
    WV(6) = sbc8(BTL(0, x), WV(0), &c);
    if (!WV(6) || !c) WV(6) = 1;
    M590(1) = 0;
    c = 1;
    M590(0) = sbc8(BTL(0, x), WV(6), &c);
    if (M590(0) && c) { BTL(0, x) = WV(6); return; }
    CLR_wordvar_0590();
}

static void RaiseBigStatByNum(uint8_t x, uint8_t y) {
    x = GetValueFromBattlerFulldata(x, y);
    WV(4) = WV(2);
    WV(5) = WV(3);
    RaiseBigStatAlreadyLoaded(x);
}

static void BolsterBigStat(uint8_t x, uint8_t y) {
    GetValueFromBattlerFulldata(x, y);
    WV(0) = WV(2);
    WV(1) = WV(3);
    RNG_WORD();
    RaiseBigStat(x, y);
}

static void CrippleBigStat(uint8_t x, uint8_t y) {
    GetValueFromBattlerFulldata(x, y);
    int c;
    WV(1) = lsr8(WV(3), &c);
    WV(0) = ror8(WV(2), &c);
    RNG_WORD();
    LowerBigStat(x, y);
}

static int StatResistingRoutine(uint8_t a, uint8_t x) {
    WV(0) = (uint8_t)(a >> 1);
    WV(4) = x;
    WV(1) = (x >= WV(0)) ? (uint8_t)(x - WV(0)) : 0;
    WV(0) = 0;
    WV(2) = 0;
    B31_113d();
    return RNG_BYTE() >= WV(0);
}

static int SEC_StrengthResisted(void) {
    return StatResistingRoutine(BTL(BF_STR, TGT), BTL(BF_WIS, ATK));
}
static int SEC_ForceResisted(void) {
    return StatResistingRoutine(BTL(BF_FCE, TGT), BTL(BF_WIS, ATK));
}

static void ApplyResistance(uint8_t y) {
    if (BTL(BF_RES, y) & BV57) {
        w16_set(0, (uint16_t)(w16(0) >> 1));
        if (!(WV(0) | WV(1))) WV(0)++;
    }
    BV57 = 0;
}

static int SEC_IsBattleScriptOn(void) { return (BSCRIPT >> 1) != 0; }
static int SEC_IsInvinciblityOn(void) {
    if (!(TGT & 0x80)) return 0;
    return SEC_IsBattleScriptOn();
}
static int SEC_IsTargetEVE(void) {
    const uint8_t y = TGT;
    if (y & 0x80) return 0;
    return BTL(BF_PID, y) == EVE;
}

static void ChangingStatusLoads(uint8_t x, uint8_t y) {
    WV(0) = x;
    WV(1) = (uint8_t)~x;
    BV58 = y;
}
static int ChangingStatusSuccess(uint8_t a) {
    PlaySFX_X_PrintText_A(BV58, a);
    return 0;
}
static int ChangingStatusFail(void) {
    PrintNoEffect();
    return 1;
}
static int GiveMajorStatus(uint8_t a, uint8_t sfx, uint8_t bit) {
    ChangingStatusLoads(bit, sfx);
    const uint8_t y = TGT;
    if (BTL(BF_STATUS, y) & WV(0)) return ChangingStatusFail();
    BTL(BF_STATUS, y) |= WV(0);
    return ChangingStatusSuccess(a);
}
static int GiveMinorStatus(uint8_t a, uint8_t sfx, uint8_t bit) {
    ChangingStatusLoads(bit, sfx);
    const uint8_t y = TGT;
    if (BTL(BF_MSTATUS, y) & WV(0)) return ChangingStatusFail();
    BTL(BF_MSTATUS, y) |= WV(0);
    return ChangingStatusSuccess(a);
}
static int CureMajorStatus(uint8_t a, uint8_t sfx, uint8_t bit) {
    ChangingStatusLoads(bit, sfx);
    const uint8_t y = TGT;
    if (!(BTL(BF_STATUS, y) & WV(0))) return ChangingStatusFail();
    BTL(BF_STATUS, y) &= WV(1);
    return ChangingStatusSuccess(a);
}
static int CureMinorStatus(uint8_t a, uint8_t sfx, uint8_t bit) {
    ChangingStatusLoads(bit, sfx);
    const uint8_t y = TGT;
    if (!(BTL(BF_MSTATUS, y) & WV(0))) return ChangingStatusFail();
    BTL(BF_MSTATUS, y) &= WV(1);
    return ChangingStatusSuccess(a);
}

/* ------------------------------------------------------------------ */
/* Rolling HP (port option, EarthBound's HP meter)                     */
/* As EarthBound (HP_PP_ROLLER, SET_HP, CHECK_DEAD_PLAYERS,
 * RESET_HPPP_ROLLING): damage, healing and PP spent or gained by a party
 * member set a target; the HP and PP shown, and kept in the battler, step
 * toward it, one member a frame (each every 4 frames). The value is 16.16
 * and starts a hair above the whole number (EarthBound's fraction flag;
 * falling, just below the next), shown rounded down. HP and PP move 0.375
 * a step (roll_step: slower than EarthBound's, as MOTHER's enemies hit
 * often and hard), whatever the message speed, at half speed while that
 * member chooses a command (in real time under fast-forward); it brings
 * Remove Battle Delay (battle_quick), so the menu comes back in time to
 * heal. Nothing rolls while a message
 * waits for a button (CC_13_14 halts it). A member falls only when the rolling HP
 * reaches 0, checked between actions, so there is time to heal. When the
 * last enemy falls (and before the win message) falling meters stop where
 * they are, a member at 0 not yet down rolls up to 1, rising ones speed up
 * to 6.25 a step, and the battle waits for them. EVE and enemies are as
 * before. */
static const uint8_t k_roll_bf[2] = { BF_HP, BF_PP };
/* The HP or PP field's first column in the status window: party_menu_entry
 * is the box's edge and a space (columns 1, 2), then print_number entries
 * ($23, field, $00, type, width) side by side from column 3. Read from the
 * ROM, as a mod may lay them out otherwise (MOTHER Restored puts HP and PP
 * before the level). */
static int roll_col(int st) {
    const uint8_t field = st == ROLL_HP ? 0x14 : 0x16; /* party_info curr_hp, curr_pp */
    int col = 3;
    for (uint16_t i = 2; i < 0x20 && fixed_rd((uint16_t)(CPU_party_menu_entry + i)) == 0x23; i += 5) {
        if (fixed_rd((uint16_t)(CPU_party_menu_entry + i + 1)) == field) return col;
        col += fixed_rd((uint16_t)(CPU_party_menu_entry + i + 4));
    }
    return st == ROLL_HP ? 13 : 17;
}
static int s_roll_on;              /* this battle */
static int s_roll_target[4][2];    /* per party slot and stat; -1 when not rolling */
static uint32_t s_roll_val[4][2];  /* 16.16 while rolling, 0 otherwise */
static int s_roll_menu, s_roll_fast, s_roll_paused;
static unsigned s_roll_frame;

/* Debug: M1_ROLL_TRACE=path writes the meters each frame and what moved
 * them (tools/roll_check.py checks the log). */
static FILE *s_roll_log;
static void roll_log(const char *fmt, ...) {
    static int opened;
    if (!opened) {
        opened = 1;
        const char *p = getenv("M1_ROLL_TRACE");
        if (p) s_roll_log = fopen(p, "w");
    }
    if (!s_roll_log) return;
    va_list ap;
    va_start(ap, fmt);
    fprintf(s_roll_log, "%u ", g_game_frames);
    vfprintf(s_roll_log, fmt, ap);
    fputc('\n', s_roll_log);
    va_end(ap);
    fflush(s_roll_log);
}
/* The number the status window shows for member slot y's HP or PP
 * column (as roll_digits finds it), -1 when the cells hold no number. */
static int roll_shown(uint8_t y, int col) {
    const int r = roll_row(y);
    if (r < 0) return -1;
    int v = 0, digits = 0;
    for (int i = 0; i < 4; i++) {
        const uint8_t t = g_hw.vram[nt_index((uint16_t)(0x2000 + r * 32 + col + i))];
        if (t >= 0xb0 && t <= 0xb9) { v = v * 10 + (t - 0xb0); digits++; }
        else if (t != 0xa0 || digits) return -1;
    }
    return digits ? v : -1;
}

static void roll_log_state(void) {
    if (!s_roll_log) return;
    char line[256];
    int n = snprintf(line, sizeof(line), "S p%d m%d t%d f%d", s_roll_paused, s_roll_menu, s_roll_text_busy, g_fast_forward);
    for (int k = 0; k < 4; k++) {
        const uint8_t y = (uint8_t)(k << 5);
        if (!BTL(BF_ID, y) || is_npc(y)) { n += snprintf(line + n, sizeof(line) - (size_t)n, " [%d id%02X pid%02X]", k, BTL(BF_ID, y), BTL(BF_PID, y)); continue; }
        n += snprintf(line + n, sizeof(line) - (size_t)n, " %d:%d>%d/%d=%d,%d>%d/%d=%d,%s", k, btl16(BF_HP, y), s_roll_target[k][0], roll_max(y, ROLL_HP),
                      roll_shown(y, roll_col(ROLL_HP)), btl16(BF_PP, y), s_roll_target[k][1], roll_max(y, ROLL_PP),
                      roll_shown(y, roll_col(ROLL_PP)), (BTL(BF_STATUS, y) & ST_UNCON) ? "D" : "a");
    }
    roll_log("%s", line);
}

int battle_quick(void) { return s_fast; }

static int roll_slot(uint8_t y) { return s_roll_on && y < 0x80 && BTL(BF_ID, y) && !is_npc(y) ? y >> 5 : -1; }

static uint16_t roll_max(uint8_t y, int st) {
    const uint16_t full = btl16(BF_FULL, y);
    const uint8_t o = st == ROLL_HP ? 3 : 5; /* party_info max_hp, max_pp */
    return (uint16_t)(cpu_read((uint16_t)(full + o)) | ((cpu_read((uint16_t)(full + o + 1)) & 3) << 8));
}

/* What the HP (or PP) is heading for. */
static uint16_t roll_goal_of(uint8_t y, int st) {
    const int k = roll_slot(y);
    return k >= 0 && s_roll_target[k][st] >= 0 ? (uint16_t)s_roll_target[k][st] : btl16(k_roll_bf[st], y);
}
static uint16_t roll_goal(uint8_t y) { return roll_goal_of(y, ROLL_HP); }

/* A step (16.16, every 4 frames): 0.375, about 6 HP a second, so a big
 * hit is still rolling when the menu comes back. Debug: M1_ROLL_STEP=hex. */
static uint32_t roll_step(void) {
    static uint32_t step;
    if (!step) step = getenv("M1_ROLL_STEP") ? (uint32_t)strtoul(getenv("M1_ROLL_STEP"), 0, 16) : 0x6000u;
    return step ? step : 0x6000u;
}

static void roll_stat(int k, int st) {
    const uint8_t y = (uint8_t)(k << 5);
    if (s_roll_target[k][st] < 0 || !BTL(BF_ID, y)) return;
    const int cur = btl16(k_roll_bf[st], y);
    /* Changed by the game itself since the last step (a heal or drain
     * not made through the meter): the target moves by as much, rather
     * than the value rolling back to where it was heading. */
    if (s_roll_val[k][st] && (int)(s_roll_val[k][st] >> 16) != cur) {
        int to = s_roll_target[k][st] + cur - (int)(s_roll_val[k][st] >> 16);
        const int max = roll_max(y, st);
        if (max && to > max) to = max;
        s_roll_target[k][st] = to < 0 ? 0 : to;
        roll_log("E outside %d %s %d -> %d", k, st == ROLL_HP ? "hp" : "pp", (int)(s_roll_val[k][st] >> 16), cur);
        s_roll_val[k][st] = 0;
    }
    const int goal = s_roll_target[k][st];
    /* A hair above the whole number when rising, just below the next when
     * falling, so the first step shows the next number either way. */
    if (!s_roll_val[k][st]) s_roll_val[k][st] = ((uint32_t)cur << 16) | (goal < cur ? 0xffffu : 1u);
    /* One speed whatever the message speed, so fast messages leave more
     * time to act; half while choosing. */
    uint32_t step = roll_step();
    if (s_roll_fast) step = 0x64000u;
    /* Fast-forward speeds the meters up with the battle: kept to real
     * time, a battle fast-forwarded to its end left a fatal hit behind.
     * Not while a member chooses: the player is no faster, so the meter
     * keeps to real time there (a game frame is a quarter of one). */
    else if (s_roll_menu) step >>= g_fast_forward ? 3 : 1;
    int now, done = 0;
    if (goal > cur) {
        s_roll_val[k][st] += step;
        now = (int)(s_roll_val[k][st] >> 16);
        if (now >= goal) { now = goal; done = 1; }
    } else if (goal < cur) {
        if (s_roll_val[k][st] <= step) { now = goal; done = 1; }
        else {
            s_roll_val[k][st] -= step;
            now = (int)(s_roll_val[k][st] >> 16);
            if (now <= goal) { now = goal; done = 1; }
        }
    } else {
        now = goal;
        done = 1;
    }
    if (done) {
        s_roll_target[k][st] = -1;
        s_roll_val[k][st] = 0;
    }
    if (now == cur) return;
    roll_digits(y, roll_col(st), (uint16_t)now);
    btl16_set(k_roll_bf[st], y, (uint16_t)now);
    s_roll_dirty = 1;
}

static void roll_frame(void) {
    roll_log_state();
    /* The window's numbers kept to the meters each frame, held still or
     * not: one a queued redraw put back, or a write refused while the
     * window was being drawn, is made good. */
    for (int m = 0; m < 4; m++) {
        const uint8_t y = (uint8_t)(m << 5);
        if (!BTL(BF_ID, y) || is_npc(y)) continue;
        for (int st = 0; st < 2; st++) {
            const int shown = roll_shown(y, roll_col(st)), v = btl16(k_roll_bf[st], y);
            if (shown >= 0 && shown != v) roll_digits(y, roll_col(st), (uint16_t)v);
        }
    }
    const int k = (int)(s_roll_frame++ & 3);
    if (s_roll_paused) return;
    roll_stat(k, ROLL_HP);
    roll_stat(k, ROLL_PP);
}

/* The meter itself: the HP or PP field of the status window
 * (party_menu_1char..3char: the top bar on row 25, 23 or 21 for 1-3
 * members, a member every second row below it; party_menu_entry: HP and PP
 * 4 wide from roll_col) written straight into the nametable each
 * step, as EarthBound's odometer, so it turns during messages without
 * redrawing the window. Only when the cells still hold a number (spaces
 * then digits), so a window over them is left alone. */
/* The status window's row for battler slot y: a row per slot of the party
 * window's members (pc_count, as B31_1614 places the state icons), the
 * lowest at 27; -1 for none. A member out of the battle keeps its row. */
static int roll_row(uint8_t y) {
    const int n = g_wram[RAM_pc_count - 0x6000], k = y >> 5;
    if (n < 1 || n > 3 || k >= n) return -1;
    return 25 - 2 * (n - 1) + 2 * (k + 1);
}

static void roll_number(uint16_t v, uint8_t t[4]) {
    for (int i = 3; i >= 0; i--) {
        t[i] = (i == 3 || v) ? (uint8_t)(0xb0 + v % 10) : 0xa0;
        v /= 10;
    }
}

static void roll_digits(uint8_t y, int col, uint16_t to) {
    const int r = roll_row(y);
    if (r < 0) return;
    uint8_t now[4];
    roll_number(to, now);
    unsigned at[4];
    int digits = 0;
    for (int i = 0; i < 4; i++) {
        at[i] = nt_index((uint16_t)(0x2000 + r * 32 + col + i));
        const uint8_t t = g_hw.vram[at[i]];
        if (t >= 0xb0 && t <= 0xb9) digits++;
        else if (t != 0xa0 || digits) return;
    }
    if (!digits) return;
    for (int i = 0; i < 4; i++) g_hw.vram[at[i]] = now[i];
}

/* A redraw only while nothing is being drawn: no message or hit shake,
 * and the NMI's drawing queue idle (every window and text routine waits
 * on it, PpuSync, while it draws), so the game is never caught halfway
 * through drawing a window of its own (the status window included). */
static int roll_can_redraw(void) {
    return !s_roll_text_busy && !(g_ram[RAM_new_animation_timer] | g_ram[RAM_current_animation_timer]);
}

/* The status window again (B31_15e5), keeping the text and menu state
 * of whatever the game was doing ($28-$7F, as RecruitCatchUp) and its
 * banks. */
static void roll_redraw(void) {
    s_roll_dirty = 0;
    uint8_t zp[0x58];
    memcpy(zp, &g_ram[0x28], sizeof(zp));
    const uint8_t b8 = g_ram[RAM_current_banks + BANK_PRG8000], ba = g_ram[RAM_current_banks + BANK_PRGA000];
    B31_15e5();
    BANK_SWAP(ba, BANK_PRGA000);
    BANK_SWAP(b8, BANK_PRG8000);
    /* Auto (is_auto, $59) may be cancelled by B while the window is drawn
     * (B31_1772 after each NMI): kept as it is now, or the cancel was
     * undone and the battle went on in Auto with its icon gone. */
    const uint8_t is_auto = g_ram[BZ_AUTO];
    memcpy(&g_ram[0x28], zp, sizeof(zp));
    g_ram[BZ_AUTO] = is_auto;
}

static void roll_begin(void) {
    s_fast = g_config.fast_battles || (g_config.rolling_hp && !VER_JP); /* Rolling HP brings it */
    s_roll_on = g_config.rolling_hp && !VER_JP;
    for (int k = 0; k < 4; k++)
        for (int st = 0; st < 2; st++) { s_roll_target[k][st] = -1; s_roll_val[k][st] = 0; }
    s_roll_menu = s_roll_fast = s_roll_paused = 0;
    memset(s_roll_blast, 0, sizeof(s_roll_blast));
    if (s_roll_on) g_frame_hook = roll_frame;
    roll_log("E begin %d step %X", s_roll_on, roll_step());
}

/* CC_13_14 (a message waiting for a button) stops the meters
 * (STOP_HP_PP_ROLLING); going on resumes them at full speed. */
void battle_roll_pause(int on) {
    s_roll_paused = on;
    if (!on) s_roll_menu = 0;
}

/* CHECK_DEAD_PLAYERS: a member whose rolling HP reached 0 falls. */
static void roll_check_dead(void) {
    if (!s_roll_on) return;
    /* A final attack's damage done rolling: whoever it took to 0 falls
     * now (below), and the meter is an ordinary one again. */
    for (int k = 0; k < 4; k++)
        if (s_roll_target[k][ROLL_HP] < 0) s_roll_blast[k] = 0;
    const uint8_t keep_atk = ATK, keep_tgt = TGT;
    for (int k = 0; k < 4; k++) {
        const uint8_t y = (uint8_t)(k << 5);
        if (!BTL(BF_ID, y) || is_npc(y) || (BTL(BF_STATUS, y) & ST_UNCON) || btl16(BF_HP, y)) continue;
        s_roll_target[k][ROLL_HP] = -1;
        s_roll_val[k][ROLL_HP] = 0;
        TGT = y;
        roll_log("E faint %d", k);
        DeathActionInterpreter(y);
    }
    ATK = keep_atk;
    TGT = keep_tgt;
}

/* RESET_HPPP_ROLLING (the last enemy down, the win): falling meters stop
 * where they are, a member at 0 HP not yet down rolls to 1, rising ones
 * go on at the fastest speed. */
static void roll_reset(void) {
    if (!s_roll_on) return;
    roll_log("E reset");
    s_roll_fast = 1;
    s_roll_menu = 0;
    for (int k = 0; k < 4; k++) {
        const uint8_t y = (uint8_t)(k << 5);
        if (s_roll_blast[k]) continue; /* a final attack's: in full, and down at 0 */
        for (int st = 0; st < 2; st++) {
            if (s_roll_target[k][st] < 0 || !BTL(BF_ID, y)) continue;
            const int cur = btl16(k_roll_bf[st], y);
            if (s_roll_target[k][st] < cur) { s_roll_target[k][st] = -1; s_roll_val[k][st] = 0; }
        }
        if (BTL(BF_ID, y) && !is_npc(y) && !btl16(BF_HP, y) && !(BTL(BF_STATUS, y) & ST_UNCON)) {
            s_roll_target[k][ROLL_HP] = 1;
            s_roll_val[k][ROLL_HP] = 0;
        }
    }
}

/* With the enemies down: final attacks' damage rolls down (at the
 * fastest speed, roll_reset's), the battle waiting, and whoever reaches 0
 * falls, as MOTHER's hit would have knocked them out. */
static int roll_blasting(void) {
    for (int k = 0; k < 4; k++)
        if (s_roll_blast[k] && s_roll_target[k][ROLL_HP] >= 0) return 1;
    return 0;
}
static void roll_settle(void) {
    if (!s_roll_on) return;
    for (int n = 0; n < 600 && roll_blasting(); n++) sched_wait_frame();
    roll_check_dead();
}

/* The end of the battle: the meters still rising finish (the battle waits
 * for them, as EarthBound's), then the window is drawn as it stands. */
static void roll_end(void) {
    if (!s_roll_on) return;
    roll_reset();
    for (int n = 0; n < 600; n++) {
        int busy = 0;
        for (int k = 0; k < 4; k++) busy |= s_roll_target[k][ROLL_HP] >= 0 || s_roll_target[k][ROLL_PP] >= 0;
        if (!busy) break;
        sched_wait_frame();
    }
    g_frame_hook = NULL;
    for (int k = 0; k < 4; k++) {
        const uint8_t y = (uint8_t)(k << 5);
        for (int st = 0; st < 2; st++) {
            if (s_roll_target[k][st] >= 0 && BTL(BF_ID, y)) btl16_set(k_roll_bf[st], y, (uint16_t)s_roll_target[k][st]);
            s_roll_target[k][st] = -1;
        }
    }
    roll_log_state();
    roll_log("E end");
    s_roll_on = 0;
    B31_15e5();
}

/* game_reset: the port's own state of a battle left half-way. */
void battle_reset(void) {
    battle_fixed_reset();
    g_frame_hook = NULL; /* (roll_frame) */
    s_roll_on = 0;
    s_roll_text_busy = s_roll_dirty = s_roll_final = 0;
    s_fast = 0;
    s_instant = 0;
    s_field_text = 0;
    g_text_battle = 0;
    g_text_after_break = NULL;
    g_battle_random = 0;
    g_battle_member_mask = 0;
}

/* Damage to a party member while rolling: only the target moves.
 * Returns 1 when it was taken that way. */
static int roll_damage(uint8_t y, uint16_t dmg) {
    const int k = roll_slot(y);
    if (k < 0) return 0;
    const int goal = roll_goal(y) - (int)dmg;
    s_roll_target[k][ROLL_HP] = goal < 0 ? 0 : goal;
    if (s_roll_final) s_roll_blast[k] = 1;
    roll_log("E damage %d %u -> %d%s", k, dmg, s_roll_target[k][ROLL_HP], s_roll_final ? " blast" : "");
    return 1;
}

/* PP set to v (spent, drained): the target moves and the PP shown rolls
 * there. Returns 1 when it was taken that way. */
static int roll_set_pp(uint8_t y, int v) {
    const int k = roll_slot(y);
    if (k < 0) return 0;
    s_roll_target[k][ROLL_PP] = v < 0 ? 0 : v;
    roll_log("E pp %d -> %d", k, s_roll_target[k][ROLL_PP]);
    return 1;
}

/* Healing (HP or PP) while rolling: worked out from where the value is
 * heading (so it is capped at the maximum from there), and becomes the
 * new target; the value shown rolls to it. */
static void roll_heal_stat(uint8_t y, int st, void (*heal)(void)) {
    const int k = roll_slot(y);
    if (k < 0) { heal(); return; }
    const uint8_t bf = k_roll_bf[st];
    const uint16_t cur = btl16(bf, y);
    btl16_set(bf, y, roll_goal_of(y, st));
    heal();
    uint16_t goal = btl16(bf, y);
    const uint16_t max = roll_max(y, st);
    if (max && goal > max) goal = max;
    s_roll_target[k][st] = goal;
    roll_log("E heal %d %s %u -> %d", k, st == ROLL_HP ? "hp" : "pp", cur, goal);
    btl16_set(bf, y, cur);
    B31_15e5();
}
static void roll_heal(uint8_t y, void (*heal)(void)) { roll_heal_stat(y, ROLL_HP, heal); }

static void RestoreHPEffect_inner(void) { RaiseBigStatByNum(TGT, 0x03); }
static void MagnetGain_inner(void) { RaiseBigStatByNum(ATK, 0x05); }
static void RestorePPEffect_inner(void) { RaiseBigStatByNum(TGT, 0x05); }

static void RestoreHPEffect(void) {
    roll_heal(TGT, RestoreHPEffect_inner);
    PlaySFX_X_PrintText_A(SFX_Recovery, 0x3e);
}

static void BINST_FullRestore(void) {
    INNUM = 0xff;
    INNUM1 = 0xff;
    BTL(BF_STATUS, TGT) = 0;
    roll_heal(TGT, RestoreHPEffect_inner);
    PlaySFX_X_PrintText_A(SFX_Recovery, 0);
    if (!battle_quick()) WaitXFrames(20);
}

static void DoDamage(void) {
    const uint8_t saved_tgt = TGT;
    MOV_input_output();
    uint8_t y = TGT;
    if (BTL(BF_MSTATUS, y) & MS_BARRIER) {
        const uint16_t dmg = w16(0);
        DisplayText_battle(0x53);
        w16_set(0, dmg);
        y = ATK;
        TGT = y;
    }
    if (BTL(BF_MSTATUS, y) & MS_SHIELD) w16_set(0, (uint16_t)(w16(0) >> 1));
    if (BTL(BF_MSTATUS, y) & MS_GUARD) w16_set(0, (uint16_t)(w16(0) >> 1));
    ApplyResistance(y);
    if (!(WV(0) | WV(1))) WV(0)++;
    M590(0) = WV(0);
    M590(1) = WV(1);
    const uint16_t dmg = w16(0);
    DisplayText_battle(0x0c);
    w16_set(0, dmg);

    int no_hp_damage;
    if (BSCRIPT != BSCRIPT_REDROBO && SEC_IsTargetEVE()) no_hp_damage = 1;
    else no_hp_damage = SEC_IsInvinciblityOn();
    /* The original's Y after the message is not the target on the
     * red robo path; the target is used here. */
    y = TGT;
    if (!no_hp_damage && roll_damage(y, w16(0))) {
        /* Rolling HP: the target falls; the member falls later, if the
         * rolling HP reaches 0. */
    } else if (!no_hp_damage) {
        const uint16_t hp = btl16(BF_HP, y);
        const uint16_t nhp = (uint16_t)(hp - w16(0));
        btl16_set(BF_HP, y, nhp);
        if (hp < w16(0) || !nhp) {
            DeathActionInterpreter(y);
            TGT = saved_tgt;
            return;
        }
    }
    /* StatusCureOnHitRoutines */
    if (BTL(BF_STATUS, y) & (ST_CONFUSE | ST_PUZZLE)) {
        if (!(RNG_BYTE() & 0xc0)) {
            BTL(BF_STATUS, y) &= (uint8_t)~(ST_CONFUSE | ST_PUZZLE);
            DisplayText_battle(0x8d);
        }
    }
    if (BTL(BF_STATUS, y) & ST_SLEEP) {
        if (!(RNG_BYTE() & 0xc0)) {
            BTL(BF_STATUS, y) &= (uint8_t)~ST_SLEEP;
            DisplayText_battle(0x61);
        }
    }
    TGT = saved_tgt;
    B31_15e5();
}

static void DoFakeDamage(void) {
    WV(0) = (BTL(BF_PID, ATK) == EVE) ? 0x3f : 0x03;
    INNUM = RNG_BYTE() & WV(0);
    INNUM1 = 0;
    DoDamage();
}

static void BINST_GIEGUELOSE(void) {
    AnimateGiegueDefeat();
    ChangeMusic(0xff);
    WaitXFrames(200);
    for (uint8_t x = 0xa9; x != 0xac; x++) {
        BV55 = x;
        DisplayText_battle(x);
    }
    DeathActionInterpreter(0x80);
}

static void BINST4_29_Sing(void) {
    if (!VER_JP && BSCRIPT != BSCRIPT_GIEGUE_FIGHTING) {
        /* Giegue is still talking (MOTHER has no such case): the song plays without effect. */
        ChangeMusic(0x19);
        const uint8_t music = g_ram[RAM_current_music];
        B31_126b(0);
        g_ram[RAM_soundqueue_noise] = Noise_Thunder;
        WaitXFrames(56);
        if (music != g_ram[RAM_current_music]) g_ram[RAM_soundqueue_track] = music;
        return;
    }
    ChangeMusic(0x19);
    B31_126b((uint8_t)(BV55 - 0x9e));
    g_ram[RAM_soundqueue_noise] = Noise_Thunder;
    ANIMATE_FAST_PLAYER();
    DisplayText_battle(BV55);
    ChangeMusic(0x2c);
    const uint8_t x = (uint8_t)(BV55 + 1);
    if (x == 0xa9) { BINST_GIEGUELOSE(); return; }
    BV55 = x;
}

static void BINST4_EFFECT(uint8_t n) {
    jsrtable_regs(CPU_BINST4_EFFECT, n);
    switch (n) {
    case 0x00: MOV_input_output(); RestoreHPEffect(); break;
    case 0x01:
        MOV_input_output();
        roll_heal_stat(TGT, ROLL_PP, RestorePPEffect_inner);
        PlaySFX_X_PrintText_A(SFX_Recovery, 0x3d);
        break;
    case 0x02:
        MOV_input_output();
        RaiseSmallStat(TGT, 0x0c);
        PlaySFX_X_PrintText_A(SFX_StatBoost, 0x23);
        break;
    case 0x03:
        BolsterBigStat(TGT, 0x07);
        PlaySFX_X_PrintText_A(SFX_StatBoost, 0x20);
        break;
    case 0x04:
        BolsterBigStat(TGT, 0x09);
        PlaySFX_X_PrintText_A(SFX_StatBoost, 0x22);
        break;
    case 0x05: INNUM = 0xff; INNUM1 = 0xff; RestoreHPEffect(); break;
    case 0x06: /* DoDamage */
        if (BSCRIPT == BSCRIPT_GIEGUE_YAPPING || BSCRIPT == BSCRIPT_GIEGUE_FIGHTING ||
            !SEC_IsInvinciblityOn())
            DoDamage();
        else
            DoFakeDamage();
        break;
    case 0x07:
        MOV_input_output();
        ApplyResistance(TGT);
        LowerBigStat(TGT, 0x09);
        DisplayText_battle(0x27);
        break;
    case 0x08:
        MOV_input_output();
        LowerSmallStat(TGT, 0x0b);
        DisplayText_battle(0x26);
        break;
    case 0x09: /* OHKO */
        if (!SEC_IsInvinciblityOn() && !SEC_IsTargetEVE()) DeathActionInterpreter(TGT);
        else DoFakeDamage();
        break;
    case 0x0a: { /* Cryo */
        if (SEC_IsInvinciblityOn() || SEC_IsTargetEVE()) { PrintNoEffect(); break; }
        const uint8_t y = TGT;
        const uint8_t v = (uint8_t)((RNG_BYTE() & 3) + 1);
        if (v >= roll_goal(y)) { PrintNoEffect(); break; }
        /* Rolling HP: at once, not rolled (a win would stop the fall
         * short, leaving the HP untouched), as the instant kill above. */
        const int k = roll_slot(y);
        if (k >= 0) { s_roll_target[k][ROLL_HP] = -1; s_roll_val[k][ROLL_HP] = 0; roll_log("E cryo %d -> %u", k, v); }
        btl16_set(BF_HP, y, v);
        if (k >= 0) B31_15e5();
        PlaySFX_X_PrintText_A(0, 0x38);
        break;
    }
    case 0x0b: CrippleBigStat(TGT, 0x07); DisplayText_battle(0x21); break;
    case 0x0c: CrippleBigStat(TGT, 0x09); DisplayText_battle(0x27); break;
    case 0x0d: { /* BonusEXP */
        MOV_input_output();
        const uint8_t y = TGT;
        if (!(y & 0x80)) {
            w16_set(2, btl16(BF_FULL, y));
            int c = 0;
            WV(4) = adc8(ind_rd(0x62, 0x11), WV(0), &c);
            WV(5) = adc8(ind_rd(0x62, 0x12), WV(1), &c);
            WV(6) = adc8(ind_rd(0x62, 0x13), 0, &c);
            if (c) WV(4) = WV(5) = WV(6) = 0xff;
            ind_wr(0x62, 0x11, WV(4));
            ind_wr(0x62, 0x12, WV(5));
            ind_wr(0x62, 0x13, WV(6));
        }
        PlaySFX_X_PrintText_A(0x0a, 0x2f);
        break;
    }
    case 0x0e: KillTargetInY(ATK); break; /* Suicide */
    case 0x0f: { /* Recoil */
        MOV_input_output();
        const uint8_t y = ATK;
        if (roll_damage(y, w16(0))) break;
        const uint16_t hp = btl16(BF_HP, y);
        const uint16_t nhp = (uint16_t)(hp - w16(0));
        btl16_set(BF_HP, y, nhp);
        if (hp >= w16(0) && nhp) B31_15e5();
        else {
            /* MOTHER Restored fix: the death message names the battler who
             * fell (Lloyd after a Super Bomb), not the last target. */
            if (mod_on(MOD_RESTORED_FIXES)) TGT = y;
            DeathActionInterpreter(y);
        }
        break;
    }
    case 0x10: /* Approach */
        MOV_input_output();
        RaiseBigStat(ATK, 0x07);
        DisplayText_battle(0x5c);
        break;
    case 0x11:
        MOV_input_output();
        RaiseBigStat(TGT, 0x07);
        DisplayText_battle(0x20);
        break;
    case 0x12: /* Blind */
        if (SEC_IsInvinciblityOn() || SEC_StrengthResisted()) { PrintNoEffect(); break; }
        GiveMinorStatus(0x1b, SFX_Nothing, MS_BLIND);
        break;
    case 0x13: /* Poison */
        if (SEC_IsInvinciblityOn() || SEC_StrengthResisted()) { PrintNoEffect(); break; }
        GiveMajorStatus(0x4b, SFX_Nothing, ST_POISON);
        break;
    case 0x14: /* Confuse */
        if (SEC_IsInvinciblityOn() || SEC_IsTargetEVE() || SEC_ForceResisted()) { PrintNoEffect(); break; }
        GiveMajorStatus(0x39, SFX_Nothing, ST_CONFUSE);
        break;
    case 0x15: /* Sleep */
        if (SEC_IsInvinciblityOn() || SEC_IsTargetEVE() || SEC_ForceResisted()) { PrintNoEffect(); break; }
        GiveMajorStatus(0x3b, SFX_Nothing, ST_SLEEP);
        break;
    case 0x16: /* Paralyze */
        if (SEC_IsInvinciblityOn() || SEC_IsTargetEVE() || SEC_StrengthResisted()) { PrintNoEffect(); break; }
        GiveMajorStatus(0x49, SFX_Nothing, ST_PARA);
        break;
    case 0x17: { /* Block */
        if (SEC_IsInvinciblityOn()) { PrintNoEffect(); break; }
        w16_set(0, btl16(BF_FULL, TGT));
        if (!(ind_rd(0x60, 0x05) | ind_rd(0x60, 0x06))) { PrintNoEffect(); break; }
        GiveMinorStatus(0x4d, SFX_Nothing, MS_BLOCK);
        break;
    }
    case 0x18: BTL(BF_MSTATUS, TGT) |= MS_GUARD; break;
    case 0x19: GiveMinorStatus(0x4f, SFX_Recovery, MS_SHIELD); break;
    case 0x1a: /* Barrier */
        if (SEC_IsBattleScriptOn()) { PrintNoEffect(); break; }
        GiveMinorStatus(0x17, SFX_Recovery, MS_BARRIER);
        break;
    case 0x1b: /* Bind */
        if (SEC_IsInvinciblityOn() || SEC_IsTargetEVE()) { PrintNoEffect(); break; }
        GiveMinorStatus(0x4e, SFX_Nothing, MS_BIND);
        break;
    case 0x1c: /* Petrify: doubles defense */
        if (SEC_IsInvinciblityOn() || SEC_IsTargetEVE()) { PrintNoEffect(); break; }
        if (!GiveMajorStatus(0x19, SFX_Nothing, ST_PETRI)) BolsterBigStat(TGT, 0x09);
        break;
    case 0x1d: { /* Asthma */
        const uint8_t y = TGT;
        if (BTL(BF_PID, y) == NINTEN && !(BTL(BF_MSTATUS, y) & MS_ASTHMA)) {
            BTL(BF_MSTATUS, y) |= MS_ASTHMA;
            DisplayText_battle(0x74);
        }
        break;
    }
    case 0x1e: /* Puzzle */
        if (SEC_ForceResisted()) { PrintNoEffect(); break; }
        GiveMajorStatus(0x67, SFX_Nothing, ST_PUZZLE);
        break;
    case 0x1f: CureMajorStatus(0x5d, SFX_Recovery, ST_POISON); break;
    case 0x20: CureMajorStatus(0x61, SFX_Recovery, ST_SLEEP); break;
    case 0x21: CureMajorStatus(0x60, SFX_Recovery, ST_PARA); break;
    case 0x22: CureMinorStatus(0x70, SFX_Recovery, MS_ASTHMA); break;
    case 0x23: CureMajorStatus(0x5e, SFX_Recovery, ST_CONFUSE | ST_PUZZLE); break;
    case 0x24: CureMinorStatus(0x69, SFX_Hit, MS_SHIELD); break;
    case 0x25: { /* CureUncon */
        const uint8_t y = TGT;
        if (!(BTL(BF_STATUS, y) & ST_UNCON)) { PrintNoEffect(); break; }
        BTL(BF_STATUS, y) = 0;
        INNUM = 0xff;
        INNUM1 = 0xff;
        RaiseBigStatByNum(TGT, 0x03);
        PlaySFX_X_PrintText_A(SFX_Recovery, 0x62);
        break;
    }
    case 0x26: CureMajorStatus(0x71, SFX_Recovery, ST_PETRI); break;
    case 0x27: { /* Magnet: take up to 10 PP */
        const uint8_t y = TGT;
        const uint16_t pp = roll_goal_of(y, ROLL_PP);
        if (!pp) { PrintNoEffect(); break; }
        const uint8_t x = (pp >= 10) ? 10 : (uint8_t)pp;
        M590(0) = x;
        M590(1) = 0;
        if (!roll_set_pp(y, pp - x)) btl16_set(BF_PP, y, (uint16_t)(pp - x));
        DisplayText_battle(0x48);
        WV(0) = M590(0);
        WV(1) = M590(1);
        roll_heal_stat(ATK, ROLL_PP, MagnetGain_inner);
        TGT = ATK;
        PlaySFX_X_PrintText_A(0x0a, 0x3d);
        break;
    }
    case 0x28: { /* Steal */
        const uint8_t y = TGT;
        uint8_t ba, slot;
        if (!(y & 0x80) && !CLC_FindFoodInInventory(y, &ba, &slot)) {
            OrganizeInv(slot);
            StoreItemName();
            DisplayText_battle(0x81);
        } else {
            DisplayText_battle(0x59);
        }
        break;
    }
    case 0x29: BINST4_29_Sing(); break;
    case 0x2a: /* ConfuseSelf */
        if (!(BTL(BF_STATUS, TGT) & ST_CONFUSE)) {
            BTL(BF_STATUS, TGT) |= ST_CONFUSE;
            DisplayText_battle(0x39);
        }
        break;
    default: fprintf(stderr, "[battle] effect %02X\n", n); break;
    }
}

/* --- Death --- */

static uint8_t GetDeathActionBits(uint8_t y) {
    w16_set(0, btl16(BF_FULL, y));
    WV(0) = (uint8_t)((ind_rd(0x60, 0x08) & 0x1c) >> 2);
    return WV(0);
}

static void PrintDeathMsg(uint8_t y) {
    if (!(y & 0x80)) {
        if (BTL(BF_PID, y) != EVE) DisplayText_battle(0x10);
        return;
    }
    if (BSCRIPT == BSCRIPT_GIEGUE_FIGHTING) return;
    w16_set(0, btl16(BF_FULL, y));
    DisplayText_battle((uint8_t)(((ind_rd(0x60, 0x0a) & 0x1c) >> 2) + 0x79));
}

/* An enemy's final attack (flames, an explosion): MOTHER hits with it,
 * then knocks the enemy out. With rolling HP its damage rolls down in
 * full, the last enemy's knockout (here or later) stopping only the
 * other falling meters; the last enemy's stops them first (EarthBound's
 * KO_TARGET: RESET_HPPP_ROLLING, then the final action), and the battle
 * waits for its damage before going on. */
static void DoDeathActionInX(uint8_t y, uint8_t x) {
    const uint8_t t = TGT, a = ATK, lo = V5E, hi = V5F;
    int last = (y & 0x80) != 0;
    for (unsigned e = 0x80; e < 0x100; e += 0x20) if (e != y && BTL(BF_ID, e)) last = 0;
    if (last) roll_reset();
    ATK = y;
    s_roll_final = 1;
    PerformBattleAction2(x);
    s_roll_final = 0;
    if (last) roll_settle();
    V5E = lo;
    V5F = hi;
    ATK = a;
    TGT = t;
    PrintDeathMsg(TGT);
}

/* An enemy's EXP or money at rate% (100: unchanged; halves round up). */
static unsigned scale_gain(unsigned v, int rate) {
    if (rate == 100) return v;
    return (v * (unsigned)rate + 99u) / 100u;
}

static void KillTargetInY(uint8_t y) {
    btl16_set(BF_HP, y, 0);
    BTL(BF_STATUS, y) = ST_UNCON;
    if (!(y & 0x80)) roll_log("E ko %d", y >> 5);
    if (roll_slot(y) >= 0) { /* down at once: nothing left to roll (KO_TARGET) */
        s_roll_target[y >> 5][ROLL_HP] = -1;
        s_roll_val[y >> 5][ROLL_HP] = 0;
    }
    if (!(y & 0x80)) {
        PlayBattleSFX(SFX_Unconned);
        B31_15e5();
        return;
    }
    /* Which enemy it is, for mods: BF_ID is only its group's number + 1,
     * but CopyEnemy keeps where its data is. */
    const uint8_t enemy = (uint8_t)((btl16(BF_FULL, y) - 0x8000) >> 5);
    BTL(BF_ID, y) = 0;
    { /* the last enemy down: KO_TARGET's RESET_HPPP_ROLLING */
        int left = 0;
        for (unsigned e = 0x80; e < 0x100; e += 0x20) left |= BTL(BF_ID, e);
        if (!left) roll_reset();
    }
    w16_set(0, btl16(BF_FULL, y));
    /* Settings > Gameplay > EXP and Money scale what this enemy gives
     * (the totals the win message reports). */
    unsigned exp = scale_gain((unsigned)(ind_rd(0x60, 0x1a) | ind_rd(0x60, 0x1b) << 8), s_instant ? 100 : g_config.exp_rate);
    unsigned money = scale_gain((unsigned)(ind_rd(0x60, 0x1c) | ind_rd(0x60, 0x1d) << 8), s_instant ? 100 : g_config.money_rate);
    scripting_enemy_defeated(enemy, &exp, &money); /* mod scripts */
    int c = 0;
    REWARD(0) = adc8((uint8_t)exp, REWARD(0), &c);
    REWARD(1) = adc8((uint8_t)(exp >> 8), REWARD(1), &c);
    REWARD(2) = adc8((uint8_t)(exp >> 16), REWARD(2), &c);
    c = 0;
    REWARD(3) = adc8((uint8_t)money, REWARD(3), &c);
    REWARD(4) = adc8((uint8_t)(money >> 8), REWARD(4), &c);
    if (c && g_config.money_rate != 100) { REWARD(3) = 0xff; REWARD(4) = 0xff; } /* stays 16-bit */
    const uint8_t item = ind_rd(0x60, 0x1e);
    if (item) Z(enemy_group) = item;
    if (s_instant) return; /* an instant win: no battle screen to show it on */
    g_ram[RAM_soundqueue_noise] = Noise_EnemyKilled;
    DoEnemyDeadAnimation(y);
    B31_15e5();
}

static void DeathActionInterpreter(uint8_t y) {
    if (!(y & 0x80) && BTL(BF_PID, y) == EVE) {
        BSCRIPT = BSCRIPT_NONE;
        DoDeathActionInX(y, BA_EVEEXPLOSION);
        return;
    }
    const uint8_t a = GetDeathActionBits(y);
    if (a == 1) { DoDeathActionInX(y, BA_FLAMES); return; }
    if (a == 2) { DoDeathActionInX(y, BA_EXPLODE); return; }
    KillTargetInY(y);
    PrintDeathMsg(y);
}

/* --- Inventory --- */

static void OrganizeInv(uint8_t y) {
    while (y != 7) {
        ind_wr(0x60, y, ind_rd(0x60, (uint8_t)(y + 1)));
        y++;
    }
    ind_wr(0x60, y, 0);
}

static void OrganizeAttackerInv(void) {
    w16_set(0, (uint16_t)(btl16(BF_FULL, ATK) + 0x20));
    OrganizeInv(BTL(BF_TEMP, ATK));
}

/* Carry clear when a food item is found (its battle action and slot). */
static int CLC_FindFoodInInventory(uint8_t y, uint8_t *ba, uint8_t *slot) {
    GetInventoryPointer_battle(y);
    for (uint8_t s = 0; s < 8; s++) {
        const uint8_t it = ind_rd(0x60, s);
        if (!it) continue;
        GetItemPointer(it);
        BANKSWAP_L00();
        const uint8_t x = ind_rd(0x62, 5);
        const uint8_t f = ind_rd(0x62, 2);
        BANKSWAP_L16();
        if (f & 0x40) {
            *ba = x;
            *slot = s;
            return 0;
        }
    }
    return 1;
}

/* --- PSI and items (BINST2/3/C) --- */

static void DepletePower(void) {
    /* TempUpperBankswitch to DepleteAttackerPP (antipiracy bank); MOTHER
     * does the subtraction in place. */
    const uint8_t save = g_ram[RAM_current_banks + BANK_PRGA000];
    if (!VER_JP) BANK_SWAP(BANK_DepleteAttackerPP, BANK_PRGA000);
    const uint16_t pp = roll_goal_of(ATK, ROLL_PP);
    const uint16_t cost = (uint16_t)(INNUM | (INNUM1 << 8));
    if (!roll_set_pp(ATK, pp >= cost ? pp - cost : 0)) btl16_set(BF_PP, ATK, pp >= cost ? (uint16_t)(pp - cost) : 0);
    if (!VER_JP) BANK_SWAP(save, BANK_PRGA000);
    B31_15e5();
}

/* Returns 1 to continue the script, 0 when it stops here. */
static int BINST2_LUTPSI(void) {
    const uint16_t p = (uint16_t)(CPU_PSI_Data + (uint16_t)S(1) * 8);
    w16_set(0, p);
    BANKSWAP_L00();
    INNUM = cpu_read((uint16_t)(p + 7));
    INNUM1 = 0;
    M590(0) = 0x21;
    M590(1) = cpu_read(p);
    M590(2) = cpu_read((uint16_t)(p + 1));
    M590(3) = 0;
    BANKSWAP_L16();
    DisplayText_battle(0x64);
    if (!SetCarryAttackerNotBlocked()) { DisplayText_battle(0x51); return 0; }
    if (!SubtractPP()) { DisplayText_battle(0x54); return 0; }
    DepletePower();
    PlayBattleSFX(BV58);
    BV58 = 0;
    return 1;
}

static void BINST3_LUTITEM(void) {
    if (RT_ON()) g_ram[0x29] = S(1); /* $FEE8: the item, for its article */
    GetItemPointer(S(1));
    StoreItemName();
    if (!(ATK & 0x80) && (S(0) & 0x0f) == 1) OrganizeAttackerInv();
    DisplayText_battle(0x63);
    PlayBattleSFX(BV58);
    BV58 = 0;
}

static void BINSTC_ITEMSCRIPT(void) {
    GetItemPointer(S(1));
    StoreItemName();
    if (ATK & 0x80) return;
    const uint8_t n = S(0) & 0x0f;
    jmptable_regs(CPU_BINSTC_ITEMSCRIPT);
    switch (n) {
    case 0: /* Breakable */
        if (RNG_BYTE() & 0xe0) break;
        OrganizeAttackerInv();
        DisplayText_battle(0x75);
        break;
    case 1: /* PSI Stone */
        if (RNG_BYTE() & 0xe0) break;
        OrganizeAttackerInv();
        DisplayText_battle(0x78);
        break;
    case 2: /* Big Bag */
        g_wram[CPU_big_bag_uses - 0x6000]--;
        if (g_wram[CPU_big_bag_uses - 0x6000]) break;
        OrganizeAttackerInv();
        DisplayText_battle(0x91);
        break;
    default: fprintf(stderr, "[battle] item script %X\n", n); break;
    }
}

/* --- The interpreter --- */

static void BattleScriptInterpreter(void) {
    for (;;) {
        const uint8_t op = S(0);
        jmptable_regs(CPU_BattleScriptInterpreter);
        switch (op >> 4) {
        case 0x0: /* END */
            AdvanceScriptPtr(1);
            return;
        case 0x1:
            BINST1_VARIETY(S(0) & 0x0f);
            AdvanceScriptPtr(1);
            continue;
        case 0x2:
            if (!BINST2_LUTPSI()) return;
            AdvanceScriptPtr(2);
            continue;
        case 0x3:
            BINST3_LUTITEM();
            AdvanceScriptPtr(2);
            continue;
        case 0x4:
            BINST4_EFFECT(S(1));
            AdvanceScriptPtr(2);
            continue;
        case 0x5:
            BINST5_TARGETING(S(0) & 0x0f);
            AdvanceScriptPtr(1);
            continue;
        case 0x6:
            WV(4) = S(1);
            BINST6_BYTEARG(S(0) & 0x0f);
            AdvanceScriptPtr(2);
            continue;
        case 0x7:
        case 0x8: {
            const int c = LUT_Conditionals(S(0) & 0x0f);
            const int run = ((op >> 4) == 0x7) ? !c : c;
            if (run) ScriptJump();
            else AdvanceScriptPtr(3);
            continue;
        }
        case 0x9: { /* JSR */
            const uint8_t lo = V5E, hi = V5F;
            ScriptJump();
            BattleScriptInterpreter();
            V5E = lo;
            V5F = hi;
            AdvanceScriptPtr(3);
            continue;
        }
        case 0xa:
            ScriptJump();
            continue;
        case 0xb: { /* REPEAT n: run the following script n times */
            uint8_t x = S(0) & 0x0f;
            AdvanceScriptPtr(1);
            do {
                const uint8_t hi = V5F, lo = V5E;
                BattleScriptInterpreter();
                WV(0) = V5E;
                WV(1) = V5F;
                V5E = lo;
                V5F = hi;
            } while (--x);
            V5E = WV(0);
            V5F = WV(1);
            continue;
        }
        case 0xc:
            BINSTC_ITEMSCRIPT();
            AdvanceScriptPtr(2);
            continue;
        default:
            fprintf(stderr, "[battle] bad battle instruction %02X at $%02X%02X\n", op, V5F, V5E);
            return;
        }
    }
}

/* ------------------------------------------------------------------ */
/* Ending                                                              */

static int SetCarryIsBSCRIPTTeddy(void) {
    if (BSCRIPT == BSCRIPT_TEDDY && !B31_1673(0)) return 1;
    return 0;
}

static int PlayersWinRoutine(void) {
    if (g_ram[RAM_BATTLER_ENEMY1] | g_ram[RAM_BATTLER_ENEMY2] | g_ram[RAM_BATTLER_ENEMY3] |
        g_ram[RAM_BATTLER_ENEMY4])
        return SetCarryIsBSCRIPTTeddy();
    roll_reset(); /* won: before the win message */
    if (Z(is_tank)) DisplayText_battle(0x31);
    if (BSCRIPT == BSCRIPT_GIEGUE_FIGHTING) {
        TGT = 0x00; BINST_FullRestore();
        TGT = 0x20; BINST_FullRestore();
        TGT = 0x40; BINST_FullRestore();
        return 1;
    }
    ChangeMusic(0x05); /* b_win */
    DisplayText_battle(0x0d);
    return 1;
}

static int ConcludeBattle(void) {
    if (ENDTYPE == ENDTYPE_RUN || ENDTYPE == ENDTYPE_DIMENSION_SLIP) return 1;
    for (uint8_t y = 0; y < 0x80; y = (uint8_t)(y + 0x20)) {
        if (!BTL(BF_ID, y) || is_npc(y)) continue;
        if (!(BTL(BF_STATUS, y) & (ST_UNCON | ST_PETRI | ST_PARA))) return PlayersWinRoutine();
    }
    for (uint8_t y = 0; y < 0x80; y = (uint8_t)(y + 0x20)) BTL(BF_STATUS, y) = 0x80;
    if (BSCRIPT == BSCRIPT_BLUEROBO) {
        ENDTYPE = ENDTYPE_BLUEROBO_SLIP;
        PlayBattleSFX(SFX_Thunder);
        DisplayText_battle(0x8f);
        return 1;
    }
    ATK = 0;
    DisplayText_battle(0x0e);
    return 1;
}
