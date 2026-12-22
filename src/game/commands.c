/* Field commands (A button) and what they open: Talk, Check, Goods,
 * State, PSI, Setup, item effects, the party/item/shop/name menus, and
 * party management (overworld.asm; constant.asm OBJECT_INTERACTION,
 * B30_1759 .. B30_1cdf; antipiracy.asm SetupMenu). */
#include "engine/nmi.h"
#include <stdlib.h>
#include "game/port.h"
#include "mods/mods.h"
#include "game/field.h"
#include "game/game.h"
#include "game/text.h"
#include "game/menu.h"
#include "game/overworld.h"
#include "game/sounds.h"
#include "game/alu.h"
#include "gfx/world_map.h"
#include "platform/config.h"
#include "game/ui_layer.h"
#include "game/title.h"
#include "gfx/options_menu.h"
#include "game/info_bar.h"
#include "engine/sched.h"
#include <stdio.h>
#include <string.h>

#define PS        g_ram[ZP_printing_state]
#define CURR_PLR  g_ram[ZP_curr_player_id]
#define CURR_ITEM g_ram[ZP_curr_item_id]
#define IW_LO     g_ram[ZP_input_word]
#define IW_HI     g_ram[ZP_input_word + 1]
#define TE        RAM_UNK_40           /* tableentry_var */
#define WRAMB(a)  g_wram[(a) - 0x6000]
#define OSO       g_ram[RAM_object_script_offset]

#define EVE 6
#define FLYING_MAN 7
#define UNCON 0x80
#define POISON 0x02
#define COLD 0x01
#define PETRIFICATION 0x40

static uint8_t xy(uint8_t i) { return fixed_rd((uint16_t)(CPU_xy_unknown + i)); }
static uint8_t all_bits(uint8_t x) { return fixed_rd((uint16_t)(CPU_All_Bits + (x & 7))); }
static uint8_t te(uint8_t y) { return ind_rd(TE, y); }
static void te_w(uint8_t y, uint8_t v) { ind_wr(TE, y, v); }
static uint8_t t60(uint8_t y) { return ind_rd(RAM_UNK_60, y); }

/* ------------------------------------------------------------------ */
/* Objects the player interacts with                                   */

/* OBJECT_INTERACTION: the object in the cell the leader faces (rounded
 * to a cardinal direction). Returns its bitfield1 (0 if none) and leaves
 * object_pointer on it. */
uint8_t OBJECT_INTERACTION(void) {
    BeginPartyObjectIteration();
    const uint8_t d = OBJ_RD(OBJM_DIRECTION);
    const uint8_t x = (uint8_t)(xy((uint8_t)(d << 3) + 4) << 1);
    Z1(movement_direction) = x;
    Z(UNK_A1) = (uint8_t)((uint8_t)(xy((uint8_t)(x + 7)) << 4) + OBJ_RD(OBJM_COL_OFFSET));
    Z(UNK_A6) = OBJ_RD(OBJM_COL_POINTER);
    Z1(UNK_A6) = OBJ_RD(OBJM_COL_POINTER + 1);
    uint8_t c = (uint8_t)(Z(UNK_A1) + xy((uint8_t)(x + 6)));
    if ((c ^ Z(UNK_A1)) & 0xf0) {
        Z(UNK_A1) &= 0xf0;
        c = (uint8_t)((c & 0x0f) | Z(UNK_A1));
        Z1(UNK_A6) ^= 1;
    }
    Z(UNK_A1) = c;
    const uint8_t bf = B31_0275(0);
    ZW_SET(object_pointer, ZW(object_data)); /* B31_025d */
    return bf;
}

/* B31_0266: object_pointer = the scripted object; carry = was signalled. */
int B31_0266(void) {
    B31_0286(Z(is_scripted) & 0x7f);
    const int c = (Z(is_scripted) & 0x80) != 0;
    Z(is_scripted) = 0;
    ZW_SET(object_pointer, ZW(object_data));
    return c;
}

/* B31_02c2: switch the object's frame now, rewriting its OAM entries. */
void B31_02c2(uint8_t a) {
    ZW_SET(UNK_60, OBJ_RD16(OBJM_SPRITE_BASE) + a);
    BANK_SWAP(BANK_SPRITES, BANK_PRG8000);
    const uint8_t so = OBJ_RD(OBJM_OAM2);
    uint8_t count = SPR_OBJ(so, 0) & 0x3f;
    Z1(movement_direction) = count;
    if (!count) return;
    SPR_OBJ(so, 6) = Z(UNK_60);
    SPR_OBJ(so, 7) = Z1(UNK_60);
    Z(UNK_68) = SPR_OBJ(so, 2);
    Z1(UNK_68) = SPR_OBJ(so, 3);
    uint8_t x = (uint8_t)(SPR_OBJ(so, 1) << 2);
    ZW_SET(UNK_64, cpu_read16(ZW(UNK_60)));
    Z(UNK_6A) = cpu_read((uint16_t)(ZW(UNK_60) + 2));
    Z1(UNK_6A) = cpu_read((uint16_t)(ZW(UNK_60) + 3));
    while (Z(oam_and_300_clear_flag) & 0x40) sched_wait_frame();
    Z(oam_and_300_clear_flag) = (uint8_t)((Z(oam_and_300_clear_flag) >> 1) | 0x80);
    uint8_t y = 0;
    for (;;) {
        uint8_t *o = &g_ram[RAM_shadow_oam + x];
        if (o[0] == 0xf0) {
            y = (uint8_t)(y + 4);
        } else {
            o[3] = (uint8_t)(ind_rd(RAM_UNK_64, y) + Z(UNK_68)); y++;
            o[0] = (uint8_t)(ind_rd(RAM_UNK_64, y) + Z1(UNK_68)); y++;
            const uint8_t at = ind_rd(RAM_UNK_64, y);
            uint8_t p = Z1(UNK_6A);
            if (at & 1) p >>= 2;
            if (at & 2) p >>= 4;
            const uint8_t attr = (uint8_t)((p & 3) | (at & 0xfc));
            o[2] = attr;
            y++;
            o[1] = (uint8_t)(((attr & 0x10) ? Z(UNK_6A) : 0) + ind_rd(RAM_UNK_64, y));
            y++;
        }
        x = (uint8_t)(x + 4);
        if (!x) break;
        if (--Z1(movement_direction) == 0) break;
    }
    Z(oam_and_300_clear_flag) = (uint8_t)(Z(oam_and_300_clear_flag) << 1);
}

void B31_02bf(uint8_t x) { B31_02c2(xy((uint8_t)(x + 4))); }

/* B31_02a2: turn a talk-facing object toward the player. */
void B31_02a2(void) {
    if (!(OBJ_RD(OBJM_BITFIELD1) & 0x20)) return;
    const uint8_t x = (uint8_t)((Z1(movement_direction) + 0x20) & 0x38);
    OBJ_WR(OBJM_DIRECTION, x >> 3);
    B31_02bf(x);
}

/* ------------------------------------------------------------------ */
/* Party management                                                    */

void B30_1840(void);           /* party.c */
int RECONFIGURE_PARTY(void);

void REMOVE_PARTY_MEMBER(uint8_t id, int *carry) {
    uint8_t x = 0;
    while (WRAMB(CPU_party_members + x) != id) {
        if (++x >= 4) { if (carry) *carry = 1; return; }
    }
    for (;;) {
        if (x >= 3) { WRAMB(CPU_party_members + x) = 0; break; }
        const uint8_t n = WRAMB(CPU_party_members + x + 1);
        WRAMB(CPU_party_members + x) = n;
        if (!n) break;
        x++;
    }
    B30_186c(x);
    B30_1fbf();
    BeginPartyObjectIteration();
    for (x = 0; x < 4; x++) {
        uint8_t a = WRAMB(CPU_party_members + x);
        if (a) {
            SetPartyObjectSprite(a);
            a = 0x0c;
            if (x == 0) a = ind_rd(RAM_UNK_38, PI_UNK_1C);
        }
        OBJ_WR(OBJM_TYPE, a);
        NextEntity();
    }
    if (carry) *carry = 0;
}

/* B30_1759: add a member to the first free slot. Carry set if full. */
int B30_1759(uint8_t id) {
    for (uint8_t x = 0; x < 3; x++) {
        if (WRAMB(CPU_party_members + x + 1)) continue;
        B30_186c(x);
        B30_1884();
        WRAMB(CPU_party_members + x + 1) = id;
        LoadPartyObjectDataAndSprite(id);
        OBJ_WR(OBJM_UNK3, Z(movement_direction));
        OBJ_WR(OBJM_TYPE, 0x0c);
        return 0;
    }
    return 1;
}

static void B30_19de(uint8_t a) {
    const uint8_t y = (uint8_t)(a + Z(UNK_37));
    uint8_t *om = &g_wram[RAM_object_memory - 0x6000];
    const uint8_t t = om[y];
    om[y] = om[y + 32];
    om[y + 32] = t;
}

static void B30_1998(void) {
    Z(UNK_37) = 0;
    for (uint8_t x = 0; x < Z(UNK_36); x++) {
        const uint8_t t = WRAMB(CPU_party_members + x);
        WRAMB(CPU_party_members + x) = WRAMB(CPU_party_members + x + 1);
        WRAMB(CPU_party_members + x + 1) = t;
        B30_19de(2);
        B30_19de(3);
        for (uint8_t a = 8; a < 0x11; a++) B30_19de(a);
        B30_19de(0x16);
        B30_19de(0x17);
        Z(UNK_37) = (uint8_t)(Z(UNK_37) + 0x20);
    }
}

/* B30_1977: put a conscious member in front. */
void B30_1977(void) {
    Z(UNK_36)--;
    if ((Z(UNK_36) & 0x80) || !Z(UNK_36)) return;
    /* Rotate until Ninten leads, then past unconscious leaders. */
    while (WRAMB(CPU_party_members) != 1) B30_1998();
    for (;;) {
        B30_18ba(0);
        if (!(ind_rd(RAM_UNK_38, 1) & 0x80)) return;
        B30_1998();
    }
}

/* GAME_OVER_looper (MOTHER's label inside GAME_OVER): copy the door at
 * B30_196f ending at offset y into xpos_music and start the warp fade. */
void GAME_OVER_looper(uint8_t y) {
    for (int x = 3; x >= 0; x--, y--) W(xpos_music + x) = fixed_rd((uint16_t)(CPU_B30_196f + y));
    Z(fade_flag) = (uint8_t)((W(ypos_direction) & 0x0f) | 0x20);
    Z(autowalk_direction) = Z(fade_flag) ^ 0x60;
}

static void GAME_OVER(void) {
    int c;
    REMOVE_PARTY_MEMBER(FLYING_MAN, &c);
    REMOVE_PARTY_MEMBER(EVE, &c);
    WRAMB(CPU_Ninten_Data + 1) = 0;
    WRAMB(CPU_Ninten_Data + 0x16) = 0;
    WRAMB(CPU_Ninten_Data + 0x17) = 0;
    WRAMB(CPU_Ninten_Data + 0x14) = WRAMB(CPU_Ninten_Data + 3);
    WRAMB(CPU_Ninten_Data + 0x15) = WRAMB(CPU_Ninten_Data + 4);
    uint16_t w = (uint16_t)(W(wallet_money) | (W(wallet_money + 1) << 8));
    w = (uint16_t)((w >> 1) + (w & 1));
    W(wallet_money) = (uint8_t)w;
    W(wallet_money + 1) = (uint8_t)(w >> 8);
    Z(UNK_37) = 1;
    Z(is_scripted) = 0;
    Z(is_tank) = 0;
    GAME_OVER_looper(fixed_rd((uint16_t)(CPU_B30_196b + Z(UNK_47))));
}

/* RECONFIGURE_PARTY: drop dead guests; carry set on game over. */
int RECONFIGURE_PARTY(void) {
    int c;
    if (WRAMB(CPU_EVE_Data + 1) & 0x80) REMOVE_PARTY_MEMBER(EVE, &c);
    if (WRAMB(CPU_FlyingMan_Data + 1) & 0x80) REMOVE_PARTY_MEMBER(FLYING_MAN, &c);
    uint8_t x = 0;
    Z(UNK_37) = 0;
    for (; x < 4; x++) {
        uint8_t id;
        if (GetXCharacter(x, &id)) break;
        B30_18ba(x);
        B30_1840();
        if (!(ind_rd(RAM_UNK_38, 1) & 0x80)) Z(UNK_37)++;
    }
    Z(UNK_36) = x;
    if (!Z(UNK_37)) { GAME_OVER(); return 1; }
    return 0;
}

void ReconfigurePartyRoutine(void) {
    const uint16_t op = ZW(object_pointer);
    RECONFIGURE_PARTY();
    uint8_t x = 0;
    for (; x < 4; x++) if (WRAMB(CPU_party_members + x) == CURR_PLR) break;
    if (x < 4) {
        B30_186c(x);
        const uint8_t bank = g_ram[RAM_current_banks + BANK_PRG8000];
        B31_02bf((uint8_t)(OBJ_RD(OBJM_DIRECTION) << 3));
        BANK_SWAP(bank, BANK_PRG8000);
        B30_0de4(0x1d);
        B30_1977();
    }
    ZW_SET(object_pointer, op);
}

/* B30_1cdf / B30_1ce6: UNK_68 = &ItemTable[a * 8] (character rates for
 * a = curr_player_id + CharacterRates offset). */
static void B30_1ce8(uint8_t a) {
    const uint16_t p = (uint16_t)(CPU_ItemTable + (uint16_t)a * 8);
    ZW_SET(UNK_68, p);
    BANK_SWAP(0, BANK_PRG8000);
}
static void B30_1cdf(void) {
    B30_1ce8((uint8_t)(CURR_PLR + (uint8_t)((CPU_CharacterRates - CPU_ItemTable) >> 3)));
}

/* B30_1b40: experience needed for the next level -> UNK_64..66. */
void B30_1b40(uint8_t level) {
    g_ram[0x64] = (uint8_t)(level + 1);
    g_ram[0x60] = (uint8_t)(level + 2);
    g_ram[0x61] = 0;
    g_ram[0x62] = 0;
    Mult24x8();
    Mult24x8();
    B30_1cdf();
    g_ram[0x64] = ind_rd(RAM_UNK_68, 0);
    Mult24x8();
    g_ram[0x64] = g_ram[0x61];
    g_ram[0x65] = g_ram[0x62];
    g_ram[0x66] = g_ram[0x63];
}

/* ------------------------------------------------------------------ */
/* Text slots and item data                                            */

/* OA_End's offsetter: WHERE_JP_STRINGS_ARE+$20 (US), pmb_pad3+$10 (VER_JP);
 * DUDE + 0x20 is it. */
#define DUDE (VER_JP ? RAM_pmb_pad3 - 0x10 : RAM_WHERE_JP_STRINGS_ARE)

static void MOV_word60_word40(void) {
    GetPartyMemberPtr(CURR_PLR);
    Z(UNK_40) = Z(UNK_60);
    Z1(UNK_40) = Z1(UNK_60);
}

static uint8_t PlayerStatusCheck(void) { return te(1) & 0xf0; }

/* OA_End: [Name] and [Item] text slots for the user and item. */
static void OA_End(void) {
    MOV_word60_word40();
    WRAMB(DUDE + 0x20) = 4;
    const uint16_t p = (uint16_t)(ZW(UNK_40) + 0x38);
    WRAMB(DUDE + 0x21) = (uint8_t)p;
    WRAMB(DUDE + 0x22) = (uint8_t)(p >> 8);
    GetItemDataPointer();
    ZW_SET(UNK_64, cpu_read16(ZW(UNK_60)));
    uint8_t y = 0;
    for (;;) {
        const uint8_t c = ind_rd(RAM_UNK_64, y);
        WRAMB(DUDE + 0x24 + y) = c;
        y++;
        if (!c) break;
    }
}

void RNG_WORD(void) {
    const uint8_t save[8] = { g_ram[0x63], g_ram[0x62], g_ram[0x65], g_ram[0x64], g_ram[0x69], g_ram[0x68] };
    const uint8_t hi_mask = g_ram[0x61] & 0xfc;
    uint16_t w = (uint16_t)(g_ram[0x60] | (g_ram[0x61] << 8));
    w = (uint16_t)(w << 6);
    const uint32_t orig = w;
    g_ram[0x60] = (uint8_t)w; g_ram[0x61] = (uint8_t)(w >> 8); g_ram[0x62] = 0;
    g_ram[0x64] = 100;
    B31_113d();
    const uint8_t r = RNG_BYTE();
    g_ram[0x64] = fixed_rd((uint16_t)(CPU_B31_137d + (r >> 1)));
    Mult16x8();
    const uint32_t prod = (uint32_t)g_ram[0x60] | ((uint32_t)g_ram[0x61] << 8) | ((uint32_t)g_ram[0x62] << 16);
    uint32_t res = (r & 1) ? (orig - prod) : (orig + prod);
    res &= 0xffffff;
    res >>= 6;
    g_ram[0x60] = (uint8_t)res;
    g_ram[0x61] = (uint8_t)((res >> 8) | hi_mask);
    g_ram[0x68] = save[5]; g_ram[0x69] = save[4];
    g_ram[0x64] = save[3]; g_ram[0x65] = save[2];
    g_ram[0x62] = save[1]; g_ram[0x63] = save[0];
}

static void STA_word60(uint8_t a) {
    g_ram[0x60] = a;
    g_ram[0x61] = 0;
    RNG_WORD();
    IW_LO = g_ram[0x60];
    IW_HI = g_ram[0x61];
}

static void SetInputVar1000(void) { IW_LO = 1000 & 0xff; IW_HI = 1000 >> 8; }

static void ReadOverworldMessageLUT(uint8_t x) {
    Z(tilepack_ptr) = fixed_rd((uint16_t)(CPU_OverworldMessageLUT + x));
    if (RT_ON()) Z(tilepack_ptr) = rt_message_lut(x, Z(tilepack_ptr));
    Z(text_id) = fixed_rd((uint16_t)(CPU_OverworldMessageLUT + x + 1));
}

static void OA_Print_ByNum(uint8_t x) {
    ReadOverworldMessageLUT(x);
    O_TextInterpretCurrent();
}

static void OA_NothingHappened(void) { DisplayText(0x15 * 2); }

/* ------------------------------------------------------------------ */
/* Inventory                                                           */


static void B19_107e(uint8_t y) {
    const uint8_t len = g_ram[0x64];
    for (y++; y < len; y++) ind_wr(RAM_UNK_60, (uint8_t)(y - 1), ind_rd(RAM_UNK_60, y));
    ind_wr(RAM_UNK_60, (uint8_t)(y - 1), 0);
}

static int IsKeyItem(void) {
    GetItemDataPointer();
    return (t60(2) & 0x80) != 0;
}

/* OA_DeleteItemSelf: carry set if the item is not there. */
static int OA_DeleteItemSelf(void) {
    uint8_t y;
    if (GetItemInventorySlot(CURR_ITEM, &y)) return 1;
    B19_107e(y);
    return 0;
}

static int TryDropItem(void) {
    if (IsKeyItem()) return 1;
    return OA_DeleteItemSelf();
}

static void RemoveItem(void) {
    const uint8_t p = CURR_PLR;
    CURR_PLR = Z(UNK_42);
    OA_DeleteItemSelf();
    CURR_PLR = p;
}

static void PromptWhoConfirm(void) {
    int c = 1;
    te_w(0x16, sbc8(te(0x16), Z(UNK_43), &c));
    te_w(0x17, sbc8(te(0x17), 0, &c));
}

int B19_1763_who(void); /* script.c's B19_1763 */

/* PromptWho: carry set if cancelled. */
static int PromptWho(void) {
    Z(UNK_42) = CURR_PLR;
    if (g_wram[RAM_pc_count - 0x6000] < 2) { B19_1b6f(); return 0; }
    const uint8_t lo = Z(tilepack_ptr), hi = Z(text_id);
    const int c = B19_1763_who();
    Z(text_id) = hi;
    Z(tilepack_ptr) = lo;
    if (c) { CURR_PLR = Z(UNK_42); return 1; }
    B19_1b6f();
    return 0;
}

/* ------------------------------------------------------------------ */
/* Stat helpers                                                        */

static void LoadBigStat(uint8_t y) {
    int c = 0;
    g_ram[0x64] = adc8(te(y), IW_LO, &c);
    g_ram[0x65] = adc8(te((uint8_t)(y + 1)), IW_HI, &c);
}

static void SetBigStatCap(uint8_t y) {
    int c = 1;
    g_ram[0x68] = sbc8(te(y), g_ram[0x64], &c);
    g_ram[0x69] = sbc8(te((uint8_t)(y + 1)), g_ram[0x65], &c);
    if (!c) {
        IW_LO = adc8(IW_LO, g_ram[0x68], &c);
        IW_HI = adc8(IW_HI, g_ram[0x69], &c);
    }
}

static void IncreaseBigStat(uint8_t y) {
    int c = 0;
    te_w(y, adc8(te(y), IW_LO, &c));
    te_w((uint8_t)(y + 1), adc8(te((uint8_t)(y + 1)), IW_HI, &c));
}

static void RestoreHP(void) {
    LoadBigStat(0x14);
    SetBigStatCap(0x03);
    IncreaseBigStat(0x14);
    g_ram[RAM_soundqueue_pulseg0] = PulseG0_Recovery;
    DisplayText(0x1a * 2);
    OA_Print_ByNum(0x30);
}

static void RevivePlayerEffect(void) {
    te_w(0x14, te(3));
    te_w(0x15, te(4));
    ReconfigurePartyRoutine();
}

/* ------------------------------------------------------------------ */
/* Item and PSI effects (OVERWORLD_ACTIONS_POINTERS)                    */

/* Effects can back out to a menu; the original pops its return address
 * and jumps there. They return what the caller does next. */
enum { OA_DONE = 0, OA_BACK_GOODS, OA_BACK_PSI };

static int OA_INTERACT(void) {
    uint8_t a = OBJECT_INTERACTION();
    if (!(a & 0x40) || !((uint8_t)(a << 1) & 0x1e)) { OA_NothingHappened(); return OA_DONE; }
    Z(UNK_34) = 0x0d;
    if (B19_0b0f()) OA_NothingHappened();
    return OA_DONE;
}

static int OA_ConsumeItemUseless(void) {
    RemoveItem();
    DisplayText(0x2c * 2);
    OA_NothingHappened();
    return OA_DONE;
}

static int OA_UseHPItem(uint8_t x) {
    ReadOverworldMessageLUT(x);
    if (PromptWho()) return OA_BACK_GOODS;
    MOV_word60_word40();
    if (PlayerStatusCheck() & 0x80) return OA_ConsumeItemUseless();
    OA_End();
    O_PrintText();
    RemoveItem();
    RestoreHP();
    EndText();
    return OA_DONE;
}

static int OA_EatDrink(uint8_t a, uint8_t msg) {
    STA_word60(a);
    return OA_UseHPItem(msg);
}

static int OA_CureStatusEffect(void) {
    if (!(te(1) & IW_LO)) { OA_NothingHappened(); return OA_DONE; }
    const uint8_t a = IW_LO;
    te_w(1, (uint8_t)(~a & te(1)));
    if (a & 0x80) RevivePlayerEffect();
    g_ram[RAM_soundqueue_pulseg0] = PulseG0_Recovery;
    DisplayText(IW_HI);
    EndText();
    return OA_DONE;
}

static int OA_UseStatusCureItem(uint8_t status, uint8_t x, uint8_t msg) {
    IW_LO = status;
    IW_HI = msg;
    ReadOverworldMessageLUT(x);
    if (PromptWho()) return OA_BACK_GOODS;
    if (!(IW_LO & 0x80)) {
        MOV_word60_word40();
        if (PlayerStatusCheck() & 0x80) return OA_ConsumeItemUseless();
    }
    OA_End();
    O_PrintText();
    RemoveItem();
    return OA_CureStatusEffect();
}

static int OA_StatBoosterEffect(uint8_t y) {
    STA_word60(5);
    int c = 0;
    g_ram[0x64] = adc8(te(y), IW_LO, &c);
    if (c) { c = 0; IW_LO = sbc8(IW_LO, g_ram[0x64], &c); }
    c = 0;
    te_w(y, adc8(te(y), IW_LO, &c));
    DisplayText((uint8_t)((uint8_t)(y + 0x11) << 1));
    OA_Print_ByNum(0x32);
    return OA_DONE;
}

static int OA_UseCapsule(uint8_t y) {
    IW_LO = y;
    ReadOverworldMessageLUT(0x2e);
    if (PromptWho()) return OA_BACK_GOODS;
    MOV_word60_word40();
    if (PlayerStatusCheck() & 0x80) return OA_ConsumeItemUseless();
    OA_End();
    O_PrintText();
    RemoveItem();
    return OA_StatBoosterEffect(IW_LO);
}

static int OA_TryLifeup(void) {
    if (PromptWho()) return OA_BACK_PSI;
    PromptWhoConfirm();
    DisplayText(7 * 2);
    OA_End();
    if (PlayerStatusCheck() & 0x80) { OA_NothingHappened(); return OA_DONE; }
    RestoreHP();
    EndText();
    return OA_DONE;
}

static int OA_TryHealingPSI(uint8_t status, uint8_t msg) {
    IW_LO = status;
    IW_HI = msg;
    if (PromptWho()) return OA_BACK_PSI;
    PromptWhoConfirm();
    DisplayText(7 * 2);
    OA_End();
    if (!(IW_LO & 0x80) && (PlayerStatusCheck() & 0x80)) { OA_NothingHappened(); return OA_DONE; }
    return OA_CureStatusEffect();
}

int OpenTeleportMenu(void);
void PSITELEPORT_START(void);
int OpenMapEffect(void);

static int TeleportParser(void) {
    if (WRAMB(RAM_event_flags + 31) & 2) { DisplayText(9 * 2); return 1; }
    return 0;
}

static int OA_DoAction(uint8_t oa) {
    switch (oa) {
    case 0x00: case 0x02: case 0x03: case 0x04: case 0x09: case 0x1C: case 0x1D:
        OA_NothingHappened(); return OA_DONE;
    case 0x01: case 0x07: return OA_INTERACT();
    case 0x05: { /* OA_BREAD */
        if (Z(menucursor_pos)) return OA_EatDrink(20, 0x16 * 2);
        uint8_t y;
        if (!GetItemInventorySlot(3, &y)) {
            DisplayText(0x23 * 2); /* already carrying crumbs */
        } else {
            GetItemInventorySlot(CURR_ITEM, &y);
            ind_wr(RAM_UNK_60, y, 3);
            for (uint8_t i = 0x2c; i < 0x30; i++) te_w(i, W(xpos_music + (i - 0x2c)));
            DisplayText(0x22 * 2);
        }
        return OA_DONE;
    }
    case 0x06: /* OA_TOFU */
        if (!Z(menucursor_pos)) return OA_INTERACT();
        return OA_EatDrink(15, 0x16 * 2);
    case 0x08: /* OA_REPEL_RING (US; nothing in MOTHER) */
        if (VER_JP) { OA_NothingHappened(); return OA_DONE; }
        OA_DeleteItemSelf();
        W(repel_counter) = 10;
        DisplayText(0x0b * 2);
        return OA_DONE;
    case 0x0A: return OA_EatDrink(10, 0x17 * 2);   /* juice */
    case 0x0B: return OA_EatDrink(20, 0x16 * 2);   /* fries */
    case 0x0C: return OA_EatDrink(30, 0x16 * 2);   /* herb */
    case 0x0D: return OA_EatDrink(60, 0x16 * 2);   /* burger */
    case 0x0E: return OA_EatDrink(100, 0x17 * 2);  /* sports drink */
    case 0x0F: SetInputVar1000(); return OA_UseHPItem(0x0b * 2); /* ointment */
    case 0x10: { /* OA_BIG_BAG */
        STA_word60(30);
        if (PromptWho()) return OA_BACK_GOODS;
        if (!VER_JP) { /* MOTHER doesn't check the one it is used on */
            MOV_word60_word40();
            if (PlayerStatusCheck() & 0x80) return OA_ConsumeItemUseless();
        }
        OA_End();
        DisplayText(0x21 * 2);
        if (--W(big_bag_uses) == 0) { RemoveItem(); DisplayText(0x2b * 2); }
        RestoreHP();
        EndText();
        return OA_DONE;
    }
    case 0x11: return OA_UseStatusCureItem(POISON, 0x17 * 2, 0x5a);  /* antidote */
    case 0x12: return OA_UseStatusCureItem(COLD, 0x0b * 2, 0x5c);    /* mouthwash */
    case 0x13: { /* OA_PSI_STONE */
        STA_word60(20);
        DisplayText(0x2f * 2);
        LoadBigStat(0x16);
        SetBigStatCap(0x05);
        IncreaseBigStat(0x16);
        DisplayText(0x1b * 2);
        OA_Print_ByNum(0x18 * 2);
        if (RNG_BYTE() < 0x19) { OA_DeleteItemSelf(); DisplayText(0x30 * 2); }
        EndText();
        return OA_DONE;
    }
    case 0x14: DisplayText(0x25 * 2); OA_DeleteItemSelf(); return OA_StatBoosterEffect(0x0f); /* ribbon */
    case 0x15: DisplayText(0x16 * 2); OA_DeleteItemSelf(); return OA_StatBoosterEffect(0x0b); /* candy */
    case 0x16: return OA_UseCapsule(0x0c);
    case 0x17: return OA_UseCapsule(0x0d);
    case 0x18: return OA_UseCapsule(0x0e);
    case 0x19: return OA_UseCapsule(0x0f);
    case 0x1A: return OA_UseCapsule(0x0b);
    case 0x1B: DisplayText(0x3a * 2); return OA_DONE; /* diary */
    case 0x1E: { /* OA_HOOK */
        if (TeleportParser()) return OA_DONE;
        if (WRAMB(RAM_event_flags + (VER_JP ? 0x1e : 0x1c)) & 0x80) { OA_NothingHappened(); return OA_DONE; }
        for (int x = 3; x >= 0; x--) W(xpos_music + x) = fixed_rd((uint16_t)(CPU_onyx_hook_warpdata + x));
        TeleportParty();
        int c; REMOVE_PARTY_MEMBER(EVE, &c);
        Z(fade_type) = 2;
        Z(fade_flag) = 0x40;
        DisplayText(0x0b * 2);
        return OA_DONE;
    }
    case 0x1F: /* OA_CRUMBS */
        OA_DeleteItemSelf();
        for (uint8_t i = 0x2c; i < 0x30; i++) W(xpos_music + (i - 0x2c)) = te(i);
        Z(fade_flag) = 0x40;
        Z(fade_type) = 1;
        DisplayText(0x24 * 2);
        return OA_DONE;
    case 0x20: DisplayText(0x31 * 2); return OA_DONE; /* final weapon */
    case 0x21: DisplayText(0x32 * 2); return OA_DONE; /* ruler */
    case 0x22: /* OA_MAP */
        if (VER_JP) {
            /* MOTHER: the map's own check first, its own text. */
            const uint8_t pal = Z(map_current_palette);
            if (pal != 1 && pal != 2) { DisplayText(0x3d * 2); return OA_DONE; }
        }
        DisplayText(0x3c * 2);
        OpenMapEffect();
        return 3; /* the caller's caller resumes */
    case 0x23: /* OA_OCARINA */
        DisplayText(0x38 * 2);
        B30_0de4(1);
        DisplayText(0x39 * 2);
        return OA_DONE;
    case 0x24: case 0x29: DisplayText(7 * 2); OA_NothingHappened(); return OA_DONE;
    case 0x25: { /* OA25_TELEPATHY */
        PromptWhoConfirm();
        uint8_t a = OBJECT_INTERACTION();
        if (!(a & 0x40) || !((uint8_t)(a << 1) & 0x1e)) { DisplayText(7 * 2); OA_NothingHappened(); return OA_DONE; }
        Z(UNK_34) = 0x0c;
        if (B19_0b0f()) { DisplayText(7 * 2); OA_NothingHappened(); }
        return OA_DONE;
    }
    case 0x26: /* OA26_TELEPORT */
        if (TeleportParser()) return OA_DONE;
        if (OpenTeleportMenu()) return OA_BACK_PSI;
        PromptWhoConfirm();
        DisplayText(7 * 2);
        OINST_END();
        PSITELEPORT_START();
        return 4; /* never returns in the original */
    case 0x27: STA_word60(30); return OA_TryLifeup();
    case 0x28: STA_word60(80); return OA_TryLifeup();
    case 0x2A: SetInputVar1000(); return OA_TryLifeup();       /* lifeup gamma */
    case 0x2B: return OA_TryHealingPSI(PETRIFICATION, 0x6c);  /* healing gamma */
    case 0x2C: return OA_TryHealingPSI(POISON, 0x5a);         /* healing alpha */
    case 0x2D: return OA_TryHealingPSI(UNCON, 0x14);          /* super healing */
    default:
        fprintf(stderr, "[port] item action %02X\n", oa);
        OA_NothingHappened();
        return OA_DONE;
    }
}

static int OverworldActionInterpreter(void) {
    return OA_DoAction(t60(4)); /* itemd::oa, psid::oa */
}

/* ------------------------------------------------------------------ */
/* Item / PSI / shop menus                                             */

static void B19_1803(void) {
    LoadCurrPlayerPtr();
    ZW_SET(UNK_84, ZW(UNK_60) + 0x20);
}

/* O_DrawCurrentTilepack: DrawTilepack (US), DrawTilepackClear (VER_JP:
 * MOTHER's two-row text puts the dakuten row above). */
static void O_DrawCurrentTilepack(void) {
    if (VER_JP) DrawTilepackClear();
    else DrawTilepack();
}

static void LoadItemNameptr(void) {
    GetItemDataPointer();
    Z(tilepack_ptr) = t60(0);
    Z1(tilepack_ptr) = t60(1);
    O_DrawCurrentTilepack(); /* LoadItemNameptr: DrawTilepackClear in MOTHER */
    B19_0b41();
}

/* B19_1b40: print the 8 item names from UNK_84. */
static void B19_1b40(void) {
    Z(UNK_70) = VER_JP ? 10 : 11;
    uint8_t x = 7;
    Z(ntbl_y) = 5;
    for (uint8_t y = 0; y < 8; y = (uint8_t)(Z(menucursor_pos) + 1)) {
        Z(ntbl_x) = x;
        Z(menucursor_pos) = y;
        CURR_ITEM = ind_rd(RAM_UNK_84, y);
        LoadItemNameptr();
        x = 0x13;
        if (Z(ntbl_x) == 0x13) { Z(ntbl_y) += 2; x = 7; }
    }
    Z(UNK_70) = 0;
}

static void Draw8Entry_LabelName(void) {
    GetPartyMemberPtr(CURR_PLR);
    ZW_SET(tilepack_ptr, ZW(UNK_60) + 0x38);
    Z(UNK_70) = VER_JP ? 6 : 7; /* MOTHER: 6-letter names at x 23 */
    Z(ntbl_x) = VER_JP ? 23 : 9;
    Z(ntbl_y) = 3;
    O_DrawCurrentTilepack(); /* Draw8Entry_LabelName: DrawTilepackClear in MOTHER */
}

static void Load8Entry_CharChoicer(void) {
    ZW_SET(UNK_80, CPU_Overworld8Entry_Choicer);
    PRINT_CURR_CHOICER();
}

static void B19_1b0e(void) {
    ZW_SET(UNK_80, CPU_PartyContentTrue_Choicer);
    B31_0f3f();
}

static int B19_17f6(void) {
    B31_10b0(0xff); /* '>' */
    CURR_ITEM = ind_rd(RAM_UNK_84, Z(menucursor_pos));
    return 0;
}

/* Carry set when backed out. */
int OpenOverworldGoods(void) {
    if (RT_ON()) rt_save_line(); /* $BF17 */
    DrawWindowJpDirect(CPU_window_8entries);
    uint8_t x = 0xff;
    for (;;) {
        /* @GoodsIncChar */
        x++;
        if (x >= 3) x = 0;
        uint8_t id;
    start:
        if (GetXCharacter(x, &id)) continue;
        CURR_PLR = id;
        Z(UNK_37) = x;
        Draw8Entry_LabelName();
        B19_1803();
        B19_1b40();
        if (RT_ON()) rt_restore_line(); /* $BF23 */
        Load8Entry_CharChoicer();
        x = Z(UNK_37);
        const uint8_t m = Z1(menucursor_pos);
        if (m & 0x40) return 1;
        if (m & 0x80) continue;
        if (!(m & 6)) continue;
        B19_1803();
        B19_1b0e();
        if (Z1(menucursor_pos) & 0x40) return 1;
        if (Z1(menucursor_pos) & 0x80) return B19_17f6();
        x = Z(UNK_37);
        goto start;
    }
}

int OpenMenuStorage(void) {
    if (RT_ON()) rt_save_line();
    DrawWindowJpDirect(CPU_window_8entries);
    ZW_SET(tilepack_ptr, RT_ON() ? 0xbf07 : CPU_label_thecloset);
    O_DrawCurrentTilepack();
    uint8_t x = 0xf8;
    for (;;) {
        x = (uint8_t)(x + 8);
        if (x >= 0x50) x = 0;
    show:
        if (!WRAMB(RAM_item_storage + x)) x = 0;
        Z(UNK_37) = x;
        ZW_SET(UNK_84, RAM_item_storage + Z(UNK_37));
        B19_1b40();
        if (RT_ON()) rt_restore_line();
        Load8Entry_CharChoicer();
        x = Z(UNK_37);
        const uint8_t m = Z1(menucursor_pos);
        if (m & 0x40) return 1;
        if (m & 0x80) continue;
        if (!(m & 6)) continue;
        ZW_SET(UNK_84, RAM_item_storage + Z(UNK_37));
        B19_1b0e();
        if (Z1(menucursor_pos) & 0x40) return 1;
        if (Z1(menucursor_pos) & 0x80) return B19_17f6();
        x = Z(UNK_37);
        goto show;
    }
}

/* Set while a talk started with the Talk button runs: the command window
 * (and the cash and party windows with it) was never opened, so they are
 * drawn when the talk needs them, each once (TalkButtonNeeds). */
static int s_talk_button;

/* 1 the first time a talk started with the Talk button needs that window
 * (TB_CASH: money, a choice; TB_PARTY: a "Who?" choice's names). */
/* Debug (M1_OBJRUN_TALK): a script run as a talk started with the button. */
void TalkButtonDebug(int on) { s_talk_button = on ? 1 : 0; }

int TalkButtonNeeds(int what) {
    if (!s_talk_button || (s_talk_button & what)) return 0;
    s_talk_button |= what;
    return 1;
}

int g_shop_list_open;

void commands_reset(void) {
    s_talk_button = 0;
    g_shop_list_open = 0;
    g_talk_request = 0;
}

/* B19_1814: shop menu from the script's item list. */
int B19_1814(void) {
    if (TalkButtonNeeds(TB_CASH)) { /* the cash window, as the command window brings it */
        const uint8_t x = Z(ntbl_x), y = Z(ntbl_y);
        DrawWindowJpDirect(CPU_cash_box_top_2);
        Z(ntbl_y) = y;
        Z(ntbl_x) = x;
    }
    if (RT_ON()) rt_save_line(); /* $BF1D */
    DrawWindowJpDirect(CPU_window_shopitems);
    B19_0b41();
    int c = 1;
    Z(UNK_84) = adc8(OSO, Z(object_data), &c);
    Z1(UNK_84) = adc8(0, Z1(object_data), &c);
    for (uint8_t y = 3; y < 11; y = (uint8_t)(Z(ntbl_y) + 2)) {
        Z(ntbl_y) = y;
        OSO++;
        CURR_ITEM = ind_rd(RAM_object_data, OSO);
        if (CURR_ITEM) {
            Z(UNK_70) = VER_JP ? 10 : 12;
            Z(ntbl_x) = 3;
            LoadItemNameptr();
            LOAD_ITEM_PRICE();
            Z(UNK_70) = 0;
            Z(ntbl_x) = VER_JP ? 13 : RT_ON() ? 16 : 15;
            ZW_SET(tilepack_ptr, CPU_label_currmoney);
            O_DrawCurrentTilepack();
        }
    }
    ZW_SET(UNK_80, CPU_ShopChoicer);
    if (RT_ON()) rt_restore_line(); /* $BF29 */
    g_shop_list_open = 1; /* the info bar reads this list (not another wait's leftover choicer) */
    B31_0f3f();
    g_shop_list_open = 0;
    if (!(Z1(menucursor_pos) & 0x80)) return 1;
    return B19_17f6();
}

static void B19_1935(void) {
    LoadCurrPlayerPtr();
    ZW_SET(UNK_84, ZW(UNK_60) + 0x30);
    uint8_t x = 0;
    for (uint8_t y = 0; y < 0x20; y++) {
        const uint8_t byte = ind_rd(RAM_UNK_84, y >> 3);
        if ((byte & all_bits(y & 7)) & fixed_rd((uint16_t)(CPU_overworldpsi_mask + (y >> 3)))) {
            g_ram[RAM_UNK_580 + x] = (uint8_t)(y + 0xc0);
            if (++x >= 8) goto done;
        }
    }
    while (x < 8) g_ram[RAM_UNK_580 + x++] = 0;
done:
    ZW_SET(UNK_84, RAM_UNK_580);
}

int OpenOverworldPSI(void) {
    DrawWindowJpDirect(CPU_window_8entries);
    uint8_t x = 0xff;
    for (;;) {
        x++;
        if (x >= 3) x = 0;
    start: {
        const uint8_t id = WRAMB(CPU_party_members + x);
        if (!id || id >= 3) continue;
        CURR_PLR = id;
        Z(UNK_37) = x;
        Draw8Entry_LabelName();
        B19_1935();
        B19_1b40();
        Load8Entry_CharChoicer();
        x = Z(UNK_37);
        const uint8_t m = Z1(menucursor_pos);
        if (m & 0x40) return 1;
        if (m & 0x80) continue;
        if (!(m & 6)) continue;
        B19_1935();
        if (!(t60(1) & 0xf0)) {
            B19_1b0e();
            if (Z1(menucursor_pos) & 0x40) return 1;
            if (Z1(menucursor_pos) & 0x80) return B19_17f6();
        }
        x = Z(UNK_37);
        goto start;
    }
    }
}

int OpenTeleportMenu(void) {
    DrawWindowJpDirect(CPU_window_8entries);
    ZW_SET(tilepack_ptr, RT_ON() ? 0xbef9 : CPU_label_teleportmenu_where);
    O_DrawCurrentTilepack();
    uint8_t bits = WRAMB(RAM_event_flags + 29);
    for (uint8_t x = 0; x < 8; x++) {
        g_ram[RAM_UNK_580 + x] = (bits & 0x80) ? (uint8_t)(x + 0x80) : 0;
        bits = (uint8_t)(bits << 1);
    }
    ZW_SET(UNK_84, RAM_UNK_580);
    B19_1b40();
    ZW_SET(UNK_80, CPU_teleport_choicer);
    B31_0f3f();
    if (!(Z1(menucursor_pos) & 0x80)) return 1;
    return B19_17f6();
}

/* B19_19e4: name registration. */
static void B19_1a8d(void) {
    ZW_SET(tilepack_ptr, CPU_B19_1ae5);
    O_DrawCurrentTilepack();
    g_ram[RAM_shadow_oam + 4] = 0x32;
    g_ram[RAM_shadow_oam + 5] = 1;
    g_ram[RAM_shadow_oam + 6] = 0;
    g_ram[RAM_shadow_oam + 7] = (uint8_t)((Z(UNK_37) << 3) + 0x48);
    ZW_SET(UNK_80, CPU_RegisterName_Choicer);
}

static void B19_1a72(uint8_t *x) {
    for (int i = 0; i < 0x11; i++) { g_ram[RAM_UNK_580 + *x] = fixed_rd((uint16_t)(CPU_RegName_Alphabet + *x)); (*x)++; }
    g_ram[RAM_irq_pointers + 0x3e + *x] = 0;
    for (int i = 0; i < 5; i++) { g_ram[RAM_UNK_580 + *x] = 0; (*x)++; }
}

int B19_19e4(void) {
    /* MOTHER Restored: the dialogue line is kept ($BF2F/$BF35) and the
     * unfilled letters show '.' instead of '?'. */
    const uint8_t blank = VER_JP ? TILE_QMARK : RT_ON() ? 0xa5 : 0xa2;
    if (RT_ON()) rt_save_line();
    DrawWindowJpDirect(CPU_cash_box_menu);
    ZW_SET(tilepack_ptr, CPU_B19_1ab6);
    O_DrawCurrentTilepack();
    O_DrawCurrentTilepack();
    if (VER_JP) {
        /* MOTHER: copy the alphabet, letters $41-$90 only (the kana of
         * "Back"/"End" and the control bytes become 0), with a space at 35. */
        for (int x = 0x29; x >= 0; x--) {
            uint8_t a = fixed_rd((uint16_t)(CPU_RegName_Alphabet + x));
            if (a < 0x41 || a >= 0x91) a = 0;
            g_ram[RAM_UNK_580 + x] = a;
        }
        g_ram[RAM_UNK_580 + 35] = TILE_SPACE;
        Z(UNK_D6) = TILE_SPACE;
    } else {
        uint8_t x = 0;
        B19_1a72(&x);
        B19_1a72(&x);
    }
    W(player_name_end) = 0;
    Z(UNK_37) = 0;
    for (int y = 0x10; y >= 0; y--) W(player_name + y) = blank;
    if (!VER_JP) Z(UNK_D6) = blank;
    B19_1a8d();
    PRINT_CURR_CHOICER();
    for (;;) {
        const uint8_t m = Z1(menucursor_pos);
        int end = 0;
        if (m & 0x80) {
            const uint8_t y = Z(menucursor_pos);
            if (y == 0x10) goto back;
            if (y == (VER_JP ? 0x25 : 0x26)) { end = 1; }
            else {
                const uint8_t ch = g_ram[RAM_UNK_580 + y];
                const uint8_t p = Z(UNK_37);
                W(player_name + p) = ch;
                if (p < 0x10) Z(UNK_37) = (uint8_t)(p + 1);
            }
        } else if (m & 0x40) {
        back: {
            uint8_t p = Z(UNK_37);
            if (p) {
                if (W(player_name + p) == blank) p--;
                Z(UNK_37) = p;
                W(player_name + p) = blank;
            }
        }
        } else {
            end = 1;
        }
        if (end && Z(UNK_37)) {
            uint8_t p = Z(UNK_37);
            if (W(player_name + p) != blank) p++;
            W(player_name + p) = 0;
            Z(UNK_D6) = 0;
            g_ram[RAM_shadow_oam + 4] = 0xf0;
            B19_0b41();
            if (RT_ON()) rt_restore_line();
            return 0;
        }
        B19_1a8d();
        B31_0f7c();
    }
}

/* ------------------------------------------------------------------ */
/* Equipment                                                           */

static void EquipItemStart(void);

/* EquipItemRoutine: carry set if it cannot be equipped. */
static int EquipItemRoutine(void) {
    Z1(UNK_6A) = g_ram[0x62] & 0x3f;
    uint8_t a = g_ram[0x62] & 0xc0;
    int c = 0;
    a = asl8(a, &c);
    a = rol8(a, &c);
    a = rol8(a, &c);
    c = 0;
    g_ram[0x62] = adc8(a, 0x28, &c);
    uint8_t y;
    if (GetItemInventorySlot(CURR_ITEM, &y)) return 1;
    Z(UNK_6A) = (uint8_t)(y + 0x20);
    EquipItemStart();
    return 0;
}

void EquipItemStart_confiscated(void) {
    Z1(UNK_6A) = 0;
    EquipItemStart();
}

static void EquipItemStart(void) {
    LoadCurrPlayerPtr();
    Z(curr_player_dataptr) = Z(UNK_60);
    Z1(curr_player_dataptr) = Z1(UNK_60);
    const uint8_t old_item = ind_rd(RAM_curr_player_dataptr, g_ram[0x62]);
    GetItemDataOffset_InA(old_item);
    ZW_SET(UNK_60, ZW(UNK_60) + CPU_ItemTable);
    g_ram[0x63] = t60(3) & 0x3f;
    const uint8_t slot = g_ram[0x62];
    const uint8_t stat = fixed_rd((uint16_t)(CPU_equipment_slot_stat_table - 0x28 + slot));
    const uint8_t newv = Z1(UNK_6A);
    if (!(stat & 0x80)) {
        uint16_t v = (uint16_t)(ind_rd(RAM_curr_player_dataptr, stat) | (ind_rd(RAM_curr_player_dataptr, (uint8_t)(stat + 1)) << 8));
        v = (uint16_t)(v - g_ram[0x63] + newv);
        ind_wr(RAM_curr_player_dataptr, stat, (uint8_t)v);
        ind_wr(RAM_curr_player_dataptr, (uint8_t)(stat + 1), (uint8_t)(v >> 8));
    } else {
        uint8_t r = ind_rd(RAM_curr_player_dataptr, 2);
        r &= (uint8_t)~(uint8_t)(g_ram[0x63] << 1);
        r |= (uint8_t)(newv << 1);
        ind_wr(RAM_curr_player_dataptr, 2, r);
    }
    /* B19_1cb8: swap the item between the bag and the equipment slot. */
    uint8_t a = newv;
    if (a) {
        uint8_t y = Z(UNK_6A);
        const uint8_t x = ind_rd(RAM_curr_player_dataptr, y);
        if (!ind_rd(RAM_curr_player_dataptr, slot)) {
            for (y++; y < 0x28; y++) ind_wr(RAM_curr_player_dataptr, (uint8_t)(y - 1), ind_rd(RAM_curr_player_dataptr, y));
            y--;
            a = 0;
        } else {
            y = Z(UNK_6A);
            a = ind_rd(RAM_curr_player_dataptr, slot);
        }
        ind_wr(RAM_curr_player_dataptr, y, a);
        a = x;
    }
    ind_wr(RAM_curr_player_dataptr, slot, a);
}

/* ------------------------------------------------------------------ */
/* Commands                                                            */

static void CLEAR(void) { CLEAR_TEXTBOXES_ROUTINE(); }

static void CommandTalk(void) {
    const uint8_t a = OBJECT_INTERACTION();
    if (a & 0x40) {
        if ((uint8_t)(a << 1) & 0x1e) {
            B31_02a2();
            Z(UNK_34) = 0x0a; /* TALK */
            if (!B19_0b0f()) { CLEAR(); return; }
        } else {
            DisplayText(2 * 2);
            OINST_END();
            CLEAR();
            return;
        }
    }
    DisplayText(1 * 2);
    OINST_END();
    CLEAR();
}

void OpenPresent(void);

static void CommandCheck(void) {
    const uint8_t a = OBJECT_INTERACTION();
    if (a && (OBJ_RD(OBJM_TYPE) & 0x3f) == 0x20) { OpenPresent(); CLEAR(); return; }
    if ((a & 0x40) && ((uint8_t)(a << 1) & 0x1e)) {
        Z(UNK_34) = 0x0b; /* CHECK */
        if (!B19_0b0f()) { CLEAR(); return; }
    }
    DisplayText(3 * 2);
    OINST_END();
    CLEAR();
}

static void CommandGoods(void);

/* SelectedOverworldGood's choice `action` (0 Use, 1 Eat, 2 Give, 3 Drop,
 * 4 Look) for CURR_PLR's CURR_ITEM, after OA_End. 1: back to the
 * Use/Eat/Give menu (Who? cancelled, or the item asks for it). */
static int GoodAction(uint8_t action) {
    int r = OA_DONE;
    switch (action) {
    case 0: { /* SELECTION_USE */
        const uint8_t power = t60(3); /* itemd::power */
        if (power) {
            /* SELECTION_Equip */
            g_ram[0x62] = power;
            if (!(t60(2) & fixed_rd((uint16_t)(CPU_PlayerUsableBitfieldLUT + CURR_PLR))) || EquipItemRoutine()) {
                DisplayTextAndFinishRoutine(0x0f * 2);
                return 0;
            }
            DisplayText(0x0e * 2);
            g_ram[RAM_soundqueue_triangle] = Triangle_Equip;
            FinishedTextboxRoutine();
            return 0;
        }
        const uint8_t users = t60(2) & 0x3f;
        if (!users) {
            DisplayText(0x0b * 2);
            OA_NothingHappened();
            FinishedTextboxRoutine();
            return 0;
        }
        if (!(users & fixed_rd((uint16_t)(CPU_PlayerUsableBitfieldLUT + CURR_PLR)))) {
            DisplayTextAndFinishRoutine(0x0c * 2);
            return 0;
        }
        r = OverworldActionInterpreter();
        break;
    }
    case 1: /* SELECTION_EAT */
        if (!(t60(2) & 0x40)) { DisplayTextAndFinishRoutine(0x0d * 2); return 0; }
        r = OverworldActionInterpreter();
        break;
    case 2: { /* SELECTION_GIVE */
        if (g_wram[RAM_pc_count - 0x6000] == 1) { DisplayTextAndFinishRoutine(6 * 2); return 0; }
        if (CURR_ITEM == 3) { DisplayTextAndFinishRoutine(0x13 * 2); return 0; }
        if (PromptWho()) return 1;
        if (IsTargetInventoryFull()) {
            if (CURR_PLR != Z(UNK_42)) { DisplayTextAndFinishRoutine(0x14 * 2); return 0; }
            goto weird;
        }
        RemoveItem();
        if (CURR_PLR == Z(UNK_42)) goto weird;
        if (PlayerStatusCheck()) {           /* giver is down */
            MOV_word60_word40();
            DisplayTextAndFinishRoutine(PlayerStatusCheck() ? 0x29 * 2 : 0x27 * 2);
            return 0;
        }
        MOV_word60_word40();
        DisplayTextAndFinishRoutine(PlayerStatusCheck() ? 0x26 * 2 : 0x12 * 2);
        return 0;
    weird:
        DisplayTextAndFinishRoutine(PlayerStatusCheck() ? 0x29 * 2 : 0x28 * 2);
        return 0;
    }
    case 3: /* SELECTION_DROP */
        if (TryDropItem()) { DisplayTextAndFinishRoutine(0x11 * 2); return 0; }
        DisplayTextAndFinishRoutine(PlayerStatusCheck() ? 0x2a * 2 : 0x10 * 2);
        return 0;
    case 4: { /* SELECTION_LOOK */
        const uint16_t id = (uint16_t)(0x3E8 /* UMSG::LOOK_NULLITEM */ + CURR_ITEM);
        Z(tilepack_ptr) = (uint8_t)id;
        Z(text_id) = (uint8_t)(id >> 8);
        O_PrintText();
        FinishedTextboxRoutine();
        return 0;
    }
    }
    if (r == OA_BACK_GOODS) return 1;
    if (r == OA_BACK_PSI) { void CommandPSI(void); CommandPSI(); return 0; }
    if (r == 3) return 0;
    FinishedTextboxRoutine();
    return 0;
}

/* SelectedOverworldGood: the Use/Eat/Give/Drop/Look menu. */
static void SelectedOverworldGood(void) {
    for (;;) {
        DrawWindowJpDirect(CPU_window_itemactions);
        MOV_word60_word40();
        if (PlayerStatusCheck() && CURR_ITEM != 3) ZW_SET(UNK_84, CPU_ItemUse_WhateverThisIS);
        else ZW_SET(UNK_84, CPU_EIGHT_OPTIONS_LUT);
        ZW_SET(UNK_80, CPU_ItemUse_Choicer);
        B31_0f3f();
        if (VER_JP) B31_10b0(0xc5);
        if (!(Z1(menucursor_pos) & 0x80)) { CommandGoods(); return; }
        if (!VER_JP) B31_10b0(0xff);
        OA_End();
        if (!GoodAction(Z(menucursor_pos))) return;
    }
}

/* ------------------------------------------------------------------ */
/* The second screen's Goods (gfx/companion.c): an item action chosen    */
/* there runs here, from the field loop when the party could open the     */
/* command window, as if chosen through it: the command window, Goods,    */
/* the member's item, then the action.                                    */

static struct { uint32_t at; uint8_t id, item, action; } s_goods_req;
static int s_goods_result; /* GoodsRequestResult */

int GoodsRequestResult(void) {
    const int r = s_goods_result;
    s_goods_result = 0;
    return r;
}

int GoodsActionsAllowed(uint8_t id, uint8_t item) {
    /* ItemUse_WhateverThisIS: a member who is down (status $F0) may only
     * Give or Drop, but item 3; MOTHER (Japan) has no Look. */
    const uint8_t status = WRAMB((uint16_t)(CPU_party_data - 0x40 + id * 0x40 + 1));
    if ((status & 0xf0) && item != 3) return 1 << 2 | 1 << 3;
    return VER_JP ? 0x0f : 0x1f;
}

void GoodsRequest(uint8_t id, uint8_t item, uint8_t action) {
    s_goods_req.at = REAL_FRAMES() + 1;
    s_goods_req.id = id;
    s_goods_req.item = item;
    s_goods_req.action = action;
}

int GoodsRequestPending(void) {
    if (s_goods_req.at && REAL_FRAMES() + 1 - s_goods_req.at >= 30) { s_goods_req.at = 0; s_goods_result = 2; } /* not taken: dropped */
    return s_goods_req.at != 0;
}

int TakeGoodsRequest(void) {
    const int ok = GoodsRequestPending();
    if (!ok) return 0;
    s_goods_req.at = 0;
    /* Still in the party, still holding it, and the action allowed. */
    int in = 0;
    for (uint8_t x = 0; x < 4; x++) {
        uint8_t id;
        if (!GetXCharacter(x, &id) && id == s_goods_req.id) in = 1;
    }
    if (!in || !s_goods_req.item) { s_goods_result = 2; return 0; }
    int has = 0;
    for (int i = 0; i < 8; i++)
        if (WRAMB((uint16_t)(CPU_party_data - 0x40 + s_goods_req.id * 0x40 + 0x20 + i)) == s_goods_req.item) has = 1;
    const int run = has && (GoodsActionsAllowed(s_goods_req.id, s_goods_req.item) >> s_goods_req.action & 1);
    s_goods_result = run ? 1 : 2;
    return run;
}

void GoodsFromSecondScreen(void) {
    /* Its windows show on the second screen, not over the game (not with
     * MOTHER (Japan): its menu letters come from raster splits that would
     * change the game's own picture). */
    if (!VER_JP) hw_divert_windows(1);
    g_ram[RAM_soundqueue_pulseg0] = PulseG0_MenuBloop;
    B30_026c(); /* the command window */
    /* (Its windows, Command, Cash and the party's names, set up as the
     * menu needs them but not shown on the second screen: only what the
     * action opens.) */
    if (g_hw.divert) {
        WaitNMI(); /* (what it queued, drawn first) */
        WaitNMI();
        memcpy(g_hw.vram2_hidden, g_hw.vram2_written, sizeof(g_hw.vram2_hidden));
        memset(g_hw.vram2_written, 0, sizeof(g_hw.vram2_written));
        g_hw.divert_shown = 1; /* (nothing of the setup was ever shown) */
    }
    CURR_PLR = s_goods_req.id;
    CURR_ITEM = s_goods_req.item;
    MOV_word60_word40();
    OA_End();
    /* Back to the Use/Eat/Give menu (Who? cancelled): there is none here,
     * so everything closes, as backing out of the menus does. Otherwise
     * the action closed the windows itself (FinishedTextboxRoutine). */
    if (GoodAction(s_goods_req.action)) CLEAR();
    WaitNMI(); /* (what it queued, drawn into the copy) */
    hw_divert_windows(0);
}

static void CommandGoods(void) {
    if (OpenOverworldGoods()) { CLEAR(); return; }
    SelectedOverworldGood();
}

void CommandPSI(void) {
    for (;;) {
        if (OpenOverworldPSI()) { CLEAR(); return; }
        /* SelectedOverworldPSI */
        OA_End();
        Z(UNK_43) = t60(7);
        int c = 1;
        (void)sbc8(te(0x16), Z(UNK_43), &c);
        (void)sbc8(te(0x17), 0, &c);
        if (!c) { DisplayTextAndFinishRoutine(8 * 2); return; }
        const int r = OverworldActionInterpreter();
        if (r == OA_BACK_PSI) continue;
        if (r == OA_BACK_GOODS) { SelectedOverworldGood(); return; }
        FinishedTextboxRoutine();
        return;
    }
}

static void CommandState(void);

static uint8_t bank19(uint16_t cpu) { return prg8(BANK_SetupBitfields, cpu - 0xA000u); }

/* CommandSetup (overworld.asm) runs SetupMenu (antipiracy.asm, bank $19).
 * The port opens its Settings screen instead (its main page), where
 * the same four rows (B, START and SELECT button functions, fight message
 * speed) are on the Gameplay page, set through setup_choice_* below; the
 * game waits meanwhile. */
static void CommandSetup(void) {
    options_open_setup();
    while (options_is_open()) sched_wait_frame();
    /* The button that closed Settings is not a press for the field (as
     * SetupMenu's choicer takes the B that ends it). Settings closes on
     * the frame of the press, before the game has read it, so one frame
     * first lets ReadPads see it held; else it arrives as a new press in
     * the command window (A on Back chose Setup again). */
    do sched_wait_frame(); while (Z(pad1_hold));
    Z(pad1_forced) = 0;
    CLEAR();
}

/* SetupMenu's rows as data: row y (0 B, 1 START, 2 SELECT, 3 message
 * speed) offers the columns whose SetupBitfields[y] bit is set; choosing
 * column x writes SetupMenu_Choices[y * 8 + x] to preferences[y], and on
 * row 3 also SetupMenu_MessageSpeeds[x] to battle_message_speed. */
static int setup_column(int row, int n) {
    const uint8_t bits = bank19((uint16_t)(CPU_SetupBitfields + row));
    for (int x = 0; x < 8; x++)
        if ((bits << x) & 0x80) {
            if (n == 0) return x;
            n--;
        }
    return -1;
}

int setup_choice_count(int row) {
    int n = 0;
    while (setup_column(row, n) >= 0) n++;
    return n;
}

int setup_choice_get(int row) {
    const uint8_t v = W(preferences + row);
    for (int i = 0, x; (x = setup_column(row, i)) >= 0; i++)
        if (bank19((uint16_t)(CPU_SetupMenu_Choices + row * 8 + x)) == v) return i;
    return -1;
}

void setup_choice_set(int row, int i) {
    const int x = setup_column(row, i);
    if (x < 0) return;
    W(preferences + row) = bank19((uint16_t)(CPU_SetupMenu_Choices + row * 8 + x));
    if (row == 3) W(battle_message_speed) = bank19((uint16_t)(CPU_SetupMenu_MessageSpeeds + (x & 7)));
}

int message_speed_setting(void) {
    if (g_config.message_speed >= 0) return g_config.message_speed;
    /* A new game's: the starting save's preferences (SetupFreshSaveData
     * copies it from $BE00 of the text pointers' bank). */
    const uint8_t v = prg8(BANK_MSG_pointerList, 0x1e00u + (CPU_preferences - RAM_save_file_current) + 3);
    for (int i = 0, x; (x = setup_column(3, i)) >= 0; i++)
        if (bank19((uint16_t)(CPU_SetupMenu_Choices + 3 * 8 + x)) == v) return i;
    return -1;
}

void message_speed_apply(void) {
    if (!VER_JP && g_config.message_speed >= 0 && g_config.message_speed < setup_choice_count(3))
        setup_choice_set(3, g_config.message_speed);
}

/* The Talk button (the port's, as EarthBound's L: "check" or "talk to"):
 * the command window's Talk without the window when the one in front
 * answers it, else its Check (presents, signs, or the nothing-here
 * message). The press is noted by the host
 * (g_talk_request: REAL_FRAMES() + 1) and taken by the field loop if it
 * is at most half a second old, fast-forward or not. */
uint32_t g_talk_request;

int TakeTalkRequest(void) {
    const uint32_t t = g_talk_request;
    g_talk_request = 0;
    return t && REAL_FRAMES() + 1 - t < 30;
}

void TalkButton(void) {
    g_ram[RAM_soundqueue_pulseg0] = PulseG0_MenuBloop; /* EarthBound's L: the cursor sound */
    s_talk_button = 1;
    const uint8_t a = OBJECT_INTERACTION();
    if ((a & 0x40) && ((uint8_t)(a << 1) & 0x1e) && (OBJ_RD(OBJM_TYPE) & 0x3f) != 0x20) {
        B31_02a2();
        Z(UNK_34) = 0x0a; /* TALK */
        if (!B19_0b0f()) { s_talk_button = 0; CLEAR(); return; }
    }
    s_talk_button = 0;
    CommandCheck();
}

/* B19_0178: the command window. B anywhere in it closes every window. */
void B19_0178(void) {
    g_ram[RAM_soundqueue_pulseg0] = PulseG0_MenuBloop;
    B30_026c();
    ZW_SET(UNK_80, CPU_Command_Choicer);
    PRINT_CURR_CHOICER();
    if (VER_JP) B31_10b0(0xc5); /* the cursor's mark, chosen or not */
    if (!(Z1(menucursor_pos) & 0x80)) { CLEAR(); return; }
    if (!VER_JP) B31_10b0(0xff);
    /* OverworldCommandLUT (VER_JP): Talk, Check, PSI, Goods; the
     * status screen is on B and there is no Setup. */
    static const uint8_t k_jp[4] = { 0, 1, 4, 2 };
    const uint8_t pos = Z(menucursor_pos);
    const uint8_t command = VER_JP ? (pos < 4 ? k_jp[pos] : 0xff) : pos;
    switch (command) {
    case 0: CommandTalk(); break;
    case 1: CommandCheck(); break;
    case 2: CommandGoods(); break;
    case 3: CommandState(); break;
    case 4: CommandPSI(); break;
    case 5: CommandSetup(); break;
    default: CLEAR(); break;
    }
}

/* ------------------------------------------------------------------ */
/* State screen (CommandState / OM_OPEN_FULLSTATS)                     */

static void B19_008f(uint8_t x) {
    GetItemDataPointer();
    ZW_SET(UNK_64, cpu_read16(ZW(UNK_60)));
    for (uint8_t y = 0; y < 0x10; y++) g_ram[RAM_BATTLER + (uint8_t)(x + y)] = ind_rd(RAM_UNK_64, y);
}

/* B30_1ccd: PSI flag byte offset (Y) and bit for curr_item_id. */
static uint8_t B30_1ccd(uint8_t *y) {
    int c = 0;
    uint8_t a = adc8(CURR_ITEM, 0xc0, &c);
    a = ror8(a, &c);
    *y = (uint8_t)(a >> 2);
    return all_bits(CURR_ITEM & 7);
}

/* B19_00b3: list known PSI into BATTLER $40.. and draw it. Carry set if
 * there are more pages. */
static int B19_00b3(void) {
    uint8_t x = 0x40;
    for (;;) {
        Z(UNK_68) = x;
        uint8_t y;
        const uint8_t bit = B30_1ccd(&y);
        x = Z(UNK_68);
        if (bit & g_ram[RAM_BATTLER + y]) { B19_008f(x); x = (uint8_t)(x + 0x10); }
        if (++CURR_ITEM == 0) {
            CURR_ITEM = 0xc0;
            if (x < 0x41) return 0;
            while (x < 0x80) { g_ram[RAM_BATTLER + x] = 0; x = (uint8_t)(x + 0x10); }
            break;
        }
        if (x >= 0x80) break;
    }
    ZW_SET(tilepack_ptr, CPU_State_PSIOverlay);
    while (DrawTilepackClear()) {}
    return 1;
}

/* Unequip (the port's, from the State screen with Start): the Settings
 * screen's Unequip page for this member; the game waits meanwhile, and
 * the button that closed it is let go before the State screen reads the
 * pad again. */
static void UnequipMenu(uint8_t id) {
    options_open_unequip(id);
    while (options_is_open()) sched_wait_frame();
    do sched_wait_frame(); while (Z(pad1_hold)); /* as CommandSetup */
    Z(pad1_forced) = 0;
}

/* EquipItemRoutine undone for one slot (0 weapon, 1 coin, 2 ring, 3
 * pendant; party_info + $28): the item goes to the first free Goods slot
 * (+$20-$27) and its value comes off Offense (+7), Defense (+9) or, for a
 * pendant, its resistance bits (+2, value << 1). 0 done, 1 no room in
 * Goods, 2 nothing worn there. */
int UnequipSlot(uint8_t id, int slot) {
    const uint16_t d = (uint16_t)(CPU_party_data - 0x40 + id * 0x40);
    const uint8_t item = WRAMB(d + 0x28 + slot);
    if (!item) return 2;
    int free = -1;
    for (int i = 0; i < 8 && free < 0; i++)
        if (!WRAMB(d + 0x20 + i)) free = i;
    if (free < 0) return 1;
    const uint8_t value = prg8(BANK_ItemTable, CPU_ItemTable + item * 8u + 3) & 0x3f;
    if (slot == 3) {
        WRAMB(d + 2) &= (uint8_t)~(value << 1);
    } else {
        const uint16_t at = (uint16_t)(d + (slot == 0 ? 7 : 9));
        unsigned v = (unsigned)(WRAMB(at) | (WRAMB(at + 1) << 8));
        v = v >= value ? v - value : 0;
        WRAMB(at) = (uint8_t)v;
        WRAMB(at + 1) = (uint8_t)(v >> 8);
    }
    WRAMB(d + 0x20 + free) = item;
    WRAMB(d + 0x28 + slot) = 0;
    return 0;
}

static void CommandState(void) {
    uint8_t bits = WRAMB(RAM_learned_melodies);
    uint8_t y = 0xf0;
    for (; y < 0xf8; y++) {
        /* music_note : dot_tile (us/fontmap.asm $96/$A5, jp $77/$70) */
        g_ram[RAM_BATTLER + y] = (bits & 1) ? (VER_JP ? 0x77 : 0x96) : (VER_JP ? 0x70 : 0xa5);
        bits >>= 1;
    }
    g_ram[RAM_BATTLER + y] = 0;
    for (;;) {
        for (uint8_t x = 0; x < 4; x++) {
            uint8_t id;
            if (GetXCharacter(x, &id)) continue;
            g_state_member = id; /* for the info bar */
            GetPartyMemberPtr(id);
            for (int i = 0x3f; i >= 0; i--) g_ram[RAM_BATTLER + i] = t60((uint8_t)i);
            uint8_t xx = 0x80;
            for (uint8_t s = 0x28; s < 0x2c; s++) {
                CURR_ITEM = g_ram[RAM_BATTLER + s];
                B19_008f(xx);
                xx = (uint8_t)(xx + 0x10);
            }
            DrawCurrentWindow(CPU_cash_box_middle);
            ZW_SET(tilepack_ptr, CPU_State_TextOverlay);
            O_DrawCurrentTilepack();
            CURR_ITEM = 0xc0;
            B19_00b3();
            ZW_SET(UNK_80, CPU_State_Choicer);
            PRINT_CURR_CHOICER();
            for (;;) {
                if (Z1(menucursor_pos) & 0x40) { CLEAR(); return; }
                if (Z1(menucursor_pos) == 0x10) { /* Start: Unequip, then this member again */
                    UnequipMenu(id);
                    x--;
                    break;
                }
                if (!Z(menucursor_pos)) break;
                if (!B19_00b3()) B19_00b3();
                Z(ntbl_x) = 10;
                Z(ntbl_y) = 3;
                B31_0f7c();
            }
        }
    }
}

void OM_OPEN_FULLSTATS(void) {
    g_ram[RAM_soundqueue_pulseg0] = PulseG0_MenuBloop;
    CommandState();
}

/* ------------------------------------------------------------------ */
/* Presents, map, phone                                                */

static void B19_0a3f(void) {
    uint8_t bit;
    GetPresentFlag(&bit);
    const uint8_t c = (uint8_t)(((ind_rd(RAM_object_data, 6) & 0x80) != 0));
    const uint8_t d = ind_rd(RAM_object_data, 7);
    const uint8_t idx = (uint8_t)(((d >> 1) | (c << 7)) >> 2);
    WRAMB(RAM_present_flags + idx) |= all_bits(bit);
}

void OpenPresent(void) {
    GetObjectDataAndBank();
    uint8_t bit;
    const uint8_t flags = GetPresentFlag(&bit);
    if (flags & all_bits(bit)) {
        DisplayText(0x3b * 2);
        OINST_END();
        return;
    }
    B31_02c2(4);
    DisplayText(0x33 * 2);
    g_ram[RAM_soundqueue_pulseg0] = PulseG0_PlayerAttack;
    CURR_ITEM = ind_rd(RAM_object_data, 6) & 0x7f;
    if (!CURR_ITEM) {
        B19_0a3f();
        DisplayText(0x3b * 2);
        OINST_END();
        return;
    }
    B19_1b8c();
    DisplayText(0x34 * 2);
    for (uint8_t x = 0; x < 4; x++) {
        uint8_t id;
        if (GetXCharacter(x, &id)) continue;
        CURR_PLR = id;
        if (!IsTargetInventoryFull()) {
            B19_0a3f();
            B19_1b6f();
            DisplayText(0x35 * 2);
            g_ram[RAM_soundqueue_pulseg0] = PulseG0_ItemDropGet;
            OINST_END();
            return;
        }
    }
    DisplayText(0x37 * 2);
    OINST_END();
}

int OpenMapEffect(void) {
    /* Map: New (port option): the world map, anywhere. */
    if (g_config.new_map) {
        OINST_END();
        if (!world_map_run()) DisplayTextAndFinishRoutine(0x3d * 2); /* no map here, the town map's words */
        return 0;
    }
    const uint8_t pal = Z(map_current_palette);
    if (pal != 1 && pal != 2) { DisplayTextAndFinishRoutine(0x3d * 2); return 0; } /* US only */
    OINST_END();
    OT0_DefaultTransition();
    ClearSprites();
    SetScroll(0, 8);
    Z(ram_PPUMASK) |= 0x06;
    /* The town map is a nametable picture stored as CHR data. */
    g_field_visible = 0;
    g_scene_fill = -16; /* graph paper */
    BANK_SWAP(0x5b, BANK_CHR1000);
    B30_0e6d();
    BankswitchCHRFromTable(CPU_map_chr_bankswitch_data);
    /* The cursor: shadow OAM 0 at the player's map cell. The 9th bits of
     * the position become the flip bits (@MapCursorAttr), unless the ROM's
     * `sta shadow_oam+2` there is gone (MOTHER 25th Anniversary Edition
     * makes it NOPs: its cursor is drawn the right way round). */
    const int flip = prg8(BANK_OpenMapEffect_MapCursorAttr, CPU_OpenMapEffect_MapCursorAttr + 8 - 0xa000u) == 0x8d;
    g_ram[RAM_shadow_oam + 1] = 0xdf;
    g_ram[RAM_shadow_oam + 2] = 0;
    const uint8_t *pl = &g_wram[RAM_object_memory - 0x6000];
    uint8_t a = pl[OBJM_XPOS + 1];
    if (a & 0x80) { g_ram[RAM_shadow_oam + 2] |= flip ? 0x40 : 0; a = (uint8_t)(a - 7); }
    g_ram[RAM_shadow_oam + 3] = (uint8_t)(a - 8);
    a = pl[OBJM_YPOS + 1];
    if (a & 0x80) { g_ram[RAM_shadow_oam + 2] |= flip ? 0x80 : 0; a = (uint8_t)(a - 7); }
    g_ram[RAM_shadow_oam] = (uint8_t)(a - 0x21);
    LoadPalette(CPU_map_palettes_data);
    Z(pad1_forced) = 0;
    do {
        WaitXFrames_Min1(8);
        g_ram[RAM_shadow_oam + 1] ^= 0xdf; /* blink */
    } while (!(Z(pad1_forced) & 0x40)); /* B */
    Z(pad1_forced) = 0;
    g_ram[RAM_shadow_oam] = 0xf0;
    PpuSync();
    B31_0ddf();
    RestorePalette();
    Z(ram_PPUMASK) &= 0xf9;
    BANK_SWAP(0x7e, BANK_CHR1800);
    g_ram[RAM_disable_dmc] = 0;
    if (VER_JP) jump_B30_0b70(); /* its callers' frames dropped (pla x4) */
    ClearSprites();
    STORE_COORDINATES();
    return 0;
}

void OpenMapWithButton(void) {
    g_ram[RAM_soundqueue_pulseg0] = PulseG0_MenuBloop;
    OpenMapEffect();
}

void Idle_DadPhonecall(void) {
    if (Z(UNK_D4) & 0x80) return;
    if (g_ram[RAM_dad_call_timer + 2] < 6) return;
    if (g_ram[RAM_dad_call_timer + 1] < 0x90) return;
    Z(UNK_D4) |= 0x80;
    B30_0de4(0x2f);
    DisplayText(0x3e * 2);
    DisplayText(0x3f * 2);
    DisplayText(0x40 * 2);
    PS = 0x37;
    if (RT_ON()) rt_prompt_width(); /* $BFBC */
    B19_0dc1();
    if (!(Z1(menucursor_pos) & 0x40) && Z(menucursor_pos)) {
        Game_Begin();
        DisplayText(0x43 * 2);
        /* jmp OINST_Reset */
        OINST_END();
        OT0_DefaultTransition();
        game_reset();
    }
    DisplayText(0x41 * 2);
    DisplayText(0x42 * 2);
    OINST_END();
    CLEAR();
}

/* ------------------------------------------------------------------ */
/* Not yet ported: teleport travel, Live House, tombstone, landmine     */

