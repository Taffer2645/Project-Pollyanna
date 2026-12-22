/* Party objects (constant.asm InitPartyObjects .. B30_18ba). */
#include "game/port.h"
#include "game/field.h"
#include <stdio.h>

#define OBJ_TYPE_FOLLOWER 0x0c
#define STATUS_UNCON 0x80

static uint8_t party_member(int i) { return g_wram[CPU_party_members - 0x6000 + i]; }

/* SetPartyObjectSprite: UNK_38 = &save_file_current[id*$40]; copy the
 * character's object flags, tile count and sprite into the object. */
void B30_1840(void);

void SetPartyObjectSprite(uint8_t id) {
    const uint16_t p = (uint16_t)(RAM_save_file_current + (id & 7) * 0x40);
    ZW_SET(UNK_38, p);
    OBJ_WR(OBJM_DATA_PTR, (uint8_t)p);
    OBJ_WR(OBJM_DATA_PTR + 1, (uint8_t)(p >> 8));
    const uint8_t d = ind_rd(RAM_UNK_38, PI_UNK_1D);
    OBJ_WR(OBJM_BITFIELD1, d & 0xf0);
    OBJ_WR(OBJM_TILES, d & 0x0f);
    B30_1840();
}

/* B30_1840: sprite from the character data; the fainted sprite (+$A0)
 * and only the UNCON status if unconscious. */
void B30_1840(void) {
    OBJ_WR(OBJM_SPRITE_BASE, ind_rd(RAM_UNK_38, PI_SPRITE_POINTER));
    OBJ_WR(OBJM_SPRITE_BASE + 1, ind_rd(RAM_UNK_38, PI_SPRITE_POINTER + 1));
    const uint8_t st = ind_rd(RAM_UNK_38, PI_STATUS);
    if (st & 0x80) {
        ind_wr(RAM_UNK_38, PI_STATUS, st & STATUS_UNCON);
        OBJ_WR16(OBJM_SPRITE_BASE, OBJ_RD16(OBJM_SPRITE_BASE) + 0xa0);
    }
}

void LoadPartyObjectData(void) {
    OBJ_WR(OBJM_XPOS, Z(UNK_AA));
    OBJ_WR(OBJM_XPOS + 1, Z1(UNK_AA));
    OBJ_WR(OBJM_YPOS, Z(UNK_AC));
    OBJ_WR(OBJM_YPOS + 1, Z1(UNK_AC));
    OBJ_WR(OBJM_COL_OFFSET, Z(UNK_A1));
    OBJ_WR(OBJM_COL_POINTER, Z(UNK_A6));
    OBJ_WR(OBJM_COL_POINTER + 1, Z1(UNK_A6));
    OBJ_WR(OBJM_DIRECTION, Z(movement_direction));
    OBJ_WR(OBJM_UNK2, Z(movement_direction));
}

void LoadPartyObjectDataAndSprite(uint8_t id) {
    SetPartyObjectSprite(id);
    LoadPartyObjectData();
}

void B30_186c(uint8_t index) {
    ZW_SET(object_pointer, (uint16_t)(RAM_object_memory + index * OBJM_SIZEOF));
}

/* Position one step behind the object (opposite its facing). */
void B30_1884(void) {
    const uint8_t dir = OBJ_RD(OBJM_DIRECTION);
    Z(movement_direction) = dir;
    const uint16_t t = (uint16_t)(CPU_xy_unknown + (uint8_t)((dir ^ 4) << 3));
    ZW_SET(UNK_AA, OBJ_RD16(OBJM_XPOS) + cpu_read16(t));
    ZW_SET(UNK_AC, OBJ_RD16(OBJM_YPOS) + cpu_read16((uint16_t)(t + 2)));
    B30_155d();
    NextEntity();
}

void B30_18ba(uint8_t index) {
    B30_186c(index);
    Z(UNK_38) = OBJ_RD(OBJM_DATA_PTR);
    Z1(UNK_38) = OBJ_RD(OBJM_DATA_PTR + 1);
}

/* B30_1768: add member `id` at slot x+1, behind party object x. */
static void B30_1768(uint8_t id, uint8_t x) {
    B30_186c(x);
    B30_1884();
    g_wram[CPU_party_members - 0x6000 + x + 1] = id;
    LoadPartyObjectDataAndSprite(id);
    OBJ_WR(OBJM_UNK3, Z(movement_direction));
    OBJ_WR(OBJM_TYPE, OBJ_TYPE_FOLLOWER);
}

void InitPartyObjects(void) {
    if (Z(fade_flag) & 0x80) {
        Z(movement_direction) = Z(fade_flag) & 0x0f;
        Z(UNK_AA) = g_wram[RAM_object_memory - 0x6000 + 4] & 0xc0;
        Z1(UNK_AA) = g_wram[RAM_object_memory - 0x6000 + 5];
        Z(UNK_AC) = g_wram[RAM_object_memory - 0x6000 + 6] & 0xc0;
        Z1(UNK_AC) = g_wram[RAM_object_memory - 0x6000 + 7];
    } else {
        Z(movement_direction) = W(ypos_direction) & 0x3f;
        Z(player_x) = W(xpos_music) & 0xc0;
        Z1(player_x) = W(xpos_music + 1);
        ZW_SET(UNK_AA, ZW(player_x) + 0x200);
        Z(player_y) = W(ypos_direction) & 0xc0;
        Z1(player_y) = W(ypos_direction + 1);
        ZW_SET(UNK_AC, ZW(player_y) + 0x1c0);
        GetCurrentSectorPalette();
    }

    B30_155d();
    BeginPartyObjectIteration();

    if (Z(is_tank)) {
        LoadPartyObjectData();
        if ((OBJ_RD(OBJM_TYPE) & 0x3f) == 0x0d) {
            B30_1884();
            OBJ_WR(OBJM_UNK3, Z(movement_direction));
            Z(movement_direction) ^= 4;
            LoadPartyObjectData();
        }
    } else {
        for (uint8_t x = 0; x < 4; x++) {
            uint8_t a = party_member(x);
            if (a) {
                LoadPartyObjectDataAndSprite(a);
                OBJ_WR(OBJM_UNK3, 0x88);
                a = x ? OBJ_TYPE_FOLLOWER : ind_rd(RAM_UNK_38, PI_UNK_1C);
            }
            OBJ_WR(OBJM_TYPE, a);
            if (!(Z(fade_flag) & 0xc0)) {
                /* @do_fadeflag: without a door transition (Continue), the
                 * followers line up behind the leader; through a door
                 * they all start on the leader's spot. */
                for (uint8_t i = 0; i < 3; i++) {
                    const uint8_t id = party_member(i + 1);
                    if (!id) {
                        NextEntity();
                        OBJ_WR(OBJM_TYPE, 0);
                    } else {
                        B30_1768(id, i);
                    }
                }
                break;
            }
            NextEntity();
        }
    }

    const uint8_t music = W(xpos_music) & 0x3f;
    if (music) PlayMusic(music);
    Z(fade_flag) = 0;
    Z(autowalk_direction) &= 0xcf;
}

/* TeleportParty: every member's breadcrumb position = xpos_music.. */
void TeleportParty(void) {
    for (uint8_t x = 0; x < 4; x++) {
        const uint8_t id = g_wram[CPU_party_members - 0x6000 + x];
        if (!id) continue;
        ZW_SET(UNK_60, (uint16_t)(CPU_party_data - 0x40 + id * 0x40));
        for (uint8_t y = 0x2c; y < 0x30; y++) ind_wr(RAM_UNK_60, y, W(xpos_music + (y - 0x2c)));
    }
}
