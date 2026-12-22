/* Field objects: the per-step object passes, object ticks (NPCs, doors,
 * party, vehicles), tile and object collision. Ported from constant.asm
 * (B30_1d01 .. B31_0bca). Names follow the disassembly. */
#include "game/port.h"
#include "game/run.h"
#include "game/field.h"
#include "game/margin_npcs.h"
#include "game/overworld.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define OP RAM_object_pointer
#define OD RAM_object_data

uint8_t RNG_BYTE(void) {
    Z1(random_num) = (uint8_t)(Z(random_num) + Z1(random_num));
    const unsigned lo = (unsigned)Z(random_num) + 0x75;
    Z(random_num) = (uint8_t)lo;
    Z1(random_num) = (uint8_t)(Z1(random_num) + 0x63 + (lo > 0xff));
    return Z1(random_num);
}

static uint8_t all_bits(uint8_t x) { return fixed_rd((uint16_t)(CPU_All_Bits + (x & 7))); }

/* xy_unknown[dir*8 + i] */
static uint8_t xy(uint8_t index) { return fixed_rd((uint16_t)(CPU_xy_unknown + index)); }

/* ------------------------------------------------------------------ */
/* Iteration                                                           */

void BeginPartyObjectIteration(void) {
    ZW_SET(object_pointer, RAM_object_memory);
    Z(UNK_36) = 0xfc;
}

void NextEntity(void) {
    ZW_SET(object_pointer, ZW(object_pointer) + OBJM_SIZEOF);
}

/* SetObjectBank: map the object list bank for an area; returns the index
 * within that bank. */
uint8_t SetObjectBank(uint8_t a) {
    uint8_t bank;
    if (a >= 0x2b) { bank = 0x12; a = (uint8_t)(a - 0x2b); }
    else if (a >= 0x1a) { bank = 0x11; a = (uint8_t)(a - 0x1a); }
    else bank = 0x10;
    BANK_SWAP(bank, BANK_PRG8000);
    return a;
}

void B30_1e3e(void) {
    ZW_SET(object_pointer, RAM_object_memory + 0x80);
    Z(UNK_36) = 0x28;
}

void B30_1e29(void) {
    const uint8_t i = SetObjectBank(Z(map_area));
    ZW_SET(UNK_38, cpu_read16((uint16_t)(0x8000 + i * 2)));
    Z(UNK_37) = 2;
    B30_1e3e();
}

void B30_1e4b(void) {
    const uint8_t hi = ind_rd(RAM_UNK_38, 1);
    if (!hi) { Z(UNK_37) = 0; return; }
    Z1(object_data) = hi;
    Z(object_data) = ind_rd(RAM_UNK_38, 0);
}

void NextObjectPointer(void) {
    ZW_SET(UNK_38, ZW(UNK_38) + Z(UNK_37));
    NextEntity();
}

void SetObjectType(uint8_t a) {
    OBJ_WR(OBJM_TYPE, a);
    const uint16_t cfg = (uint16_t)(CPU_Object_Configs + (uint8_t)(a << 2));
    OBJ_WR(OBJM_TILES, fixed_rd((uint16_t)(cfg + 2)));
    OBJ_WR(OBJM_BITFIELD1, fixed_rd((uint16_t)(cfg + 3)));
}

uint8_t g_obj_ticked[44];

void InitializeObject(void) {
    {   /* Native: not ticked since it was set up (margin_npcs.c). */
        const unsigned slot = (unsigned)((uint16_t)(ZW(object_pointer) - RAM_object_memory) >> 5);
        if (slot < 44) g_obj_ticked[slot] = 0;
    }
    OBJ_WR(OBJM_AREA, Z(map_area));
    if (!Z(UNK_37)) { OBJ_WR(OBJM_TYPE, 0); return; }
    const uint8_t type = ind_rd(OD, 0) & 0x3f;
    if (!type) { OBJ_WR(OBJM_TYPE, 0); return; }
    SetObjectType(type);
    OBJ_WR(OBJM_DIRECTION, ind_rd(OD, 2) & 0x3f);
    OBJ_WR(OBJM_SPRITE_BASE, ind_rd(OD, 4));
    OBJ_WR(OBJM_SPRITE_BASE + 1, ind_rd(OD, 5));
    Z(UNK_AA) = ind_rd(OD, 0) & 0xc0;
    OBJ_WR(OBJM_XPOS, Z(UNK_AA));
    Z1(UNK_AA) = ind_rd(OD, 1);
    OBJ_WR(OBJM_XPOS + 1, Z1(UNK_AA));
    Z(UNK_AC) = ind_rd(OD, 2) & 0xc0;
    OBJ_WR(OBJM_YPOS, Z(UNK_AC));
    Z1(UNK_AC) = ind_rd(OD, 3);
    OBJ_WR(OBJM_YPOS + 1, Z1(UNK_AC));
    OBJ_WR(OBJM_DATA_PTR, Z(object_data));
    OBJ_WR(OBJM_DATA_PTR + 1, Z1(object_data));
    B30_155d();
    OBJ_WR(OBJM_COL_OFFSET, Z(UNK_A1));
    OBJ_WR(OBJM_COL_POINTER, Z(UNK_A6));
    OBJ_WR(OBJM_COL_POINTER + 1, Z1(UNK_A6));
    for (int i = 0; i < 8; i++) OBJ_WR(OBJM_UNK1 + i, 0);
}

/* B30_1d72: initialise every object of the current area. */
void B30_1d72(void) {
    B30_1e29();
    do {
        B30_1e4b();
        InitializeObject();
        NextObjectPointer();
    } while (--Z(UNK_36));
}

/* Carry set if the object at UNK_3A.. is within the active window:
 * x in [player_x-$40, player_x+$440), y in [player_y, player_y+$3C0]. */
int B31_01d4(void) {
    const uint16_t dy = (uint16_t)(rd16(RAM_UNK_3A + 2) - ZW(player_y));
    ZW_SET(UNK_64, dy);
    if (dy > 0x3c0) return 0;
    /* Widescreen widens the window by the live margin cells. */
    const uint16_t e = (uint16_t)(g_ws_extra_cells * 0x40);
    const uint16_t left = (uint16_t)(ZW(player_x) - 0x40 - e);
    const uint16_t dx = (uint16_t)(rd16(RAM_UNK_3A) - left);
    ZW_SET(UNK_60, dx);
    return dx <= 0x480 + 2 * e;
}

/* B31_01d4's window without the widescreen cells, for the current
 * object; touches no game RAM. */
static int in_original_window(void) {
    const uint16_t dy = (uint16_t)(OBJ_RD16(OBJM_YPOS) - ZW(player_y));
    const uint16_t dx = (uint16_t)(OBJ_RD16(OBJM_XPOS) - (uint16_t)(ZW(player_x) - 0x40));
    return dy <= 0x3c0 && dx <= 0x480;
}
static uint8_t s_margin_rng[2] = { 0x5c, 0xa3 };

int IsObjectNearPlayer(void) {
    wr16(RAM_UNK_3A, OBJ_RD16(OBJM_XPOS));
    wr16(RAM_UNK_3A + 2, OBJ_RD16(OBJM_YPOS));
    return B31_01d4();
}

/* ------------------------------------------------------------------ */
/* Movement helpers                                                    */

static uint8_t B31_0607(void) { return (uint8_t)(Z(movement_direction) << 3); }

/* B31_059b: object_m_sprite = sprite_base + a. */
void B31_059b(uint8_t a) {
    OBJ_WR16(OBJM_SPRITE, OBJ_RD16(OBJM_SPRITE_BASE) + a);
}

/* B31_0577: walking frame toggle, OAM mode and direction frame. */
static void B31_0577(void) {
    const uint8_t t = (uint8_t)((OBJ_RD(OBJM_TILES) & 0x3f) | 0x40);
    Z(UNK_60) = t;
    OBJ_WR(OBJM_TILES, (uint8_t)(((Z(movement_direction) >> 1) & 0x40) ^ t));
    OBJ_WR(OBJM_NOT_OAM, 0x38);
    B31_059b(xy((uint8_t)((OBJ_RD(OBJM_DIRECTION) << 3) + 4)));
}

void B31_0552(void) {
    const uint8_t x = B31_0607();
    OBJ_WR(OBJM_SXVEL, (uint8_t)(xy((uint8_t)(x + 6)) << 1));
    OBJ_WR(OBJM_SYVEL, (uint8_t)(xy((uint8_t)(x + 7)) << 1));
    B31_0577();
}

void B31_0567(void) {
    const uint8_t x = B31_0607();
    OBJ_WR(OBJM_SXVEL, xy((uint8_t)(x + 6)));
    OBJ_WR(OBJM_SYVEL, xy((uint8_t)(x + 7)));
    B31_0577();
}

static void B31_05ef(void) {
    const uint8_t x = B31_0607();
    for (int i = 0; i < 4; i++) g_ram[RAM_UNK_3A + i] = xy((uint8_t)(x + i));
}

/* Destination of a step: UNK_3A = position + delta, UNK_AA/AC aligned,
 * ring index updated. */
static void B31_05c0(void) {
    const uint16_t nx = (uint16_t)(OBJ_RD16(OBJM_XPOS) + rd16(RAM_UNK_3A));
    wr16(RAM_UNK_3A, nx);
    Z(UNK_AA) = (uint8_t)(nx & 0xc0);
    Z1(UNK_AA) = (uint8_t)(nx >> 8);
    const uint16_t ny = (uint16_t)(OBJ_RD16(OBJM_YPOS) + rd16(RAM_UNK_3A + 2));
    wr16(RAM_UNK_3A + 2, ny);
    Z(UNK_AC) = (uint8_t)(ny & 0xc0);
    Z1(UNK_AC) = (uint8_t)(ny >> 8);
    B30_155d();
}

void B31_05bd(void) { B31_05ef(); B31_05c0(); }

void B31_05af(void) {
    B31_05ef();
    wr16(RAM_UNK_3A, (uint16_t)(rd16(RAM_UNK_3A) << 1));
    wr16(RAM_UNK_3A + 2, (uint16_t)(rd16(RAM_UNK_3A + 2) << 1));
    B31_05c0();
}

/* ------------------------------------------------------------------ */
/* Tile collision                                                      */

/* Tile property of the ring cell at offset (x, y) from UNK_A1. y is in
 * the high nibble (+/-$10 per row). */
static uint8_t GetMapTileProperty(uint8_t dx, uint8_t dy) {
    uint8_t a3 = (uint8_t)(dy + Z(UNK_A1));
    uint8_t y = (uint8_t)(dx + a3);
    uint8_t a = (uint8_t)((y ^ a3) & 0xf0);
    if (a) {
        a3 &= 0xf0;
        y = (uint8_t)((y & 0x0f) | a3);
        a = 1;
    }
    Z(UNK_A3) = (uint8_t)((a ^ Z1(UNK_A6)) + 0xfc);
    const uint8_t tile = ind_rd(RAM_UNK_A2, y);
    const uint8_t ts = (tile & 0x80) ? Z(map_tileset_2) : Z(map_tileset_1);
    Z(UNK_A4) = (uint8_t)((ts & 1) << 7);
    Z1(UNK_A4) = (uint8_t)((ts >> 1) + (CPU_Map_TileProperties >> 8));
    return ind_rd(RAM_UNK_A4, tile & 0x7f);
}

static uint8_t GetMapTileImOn(void) {
    const uint8_t a = GetMapTileProperty(0, 0);
    Z1(movement_direction) = a;
    return a;
}

/* Returns carry: 1 = blocked. */
static int Movement_INPLACE(void) { SetObjectBank(Z(map_area)); return 1; }
static int B31_0497(void) { SetObjectBank(Z(map_area)); return 0; }

static int movement_check(void) {
    const uint8_t L = 1, R = 0xff, U = 0x10, D = 0xf0;
    uint8_t t;
    switch (Z(movement_direction)) {
    case 2: /* right */
        t = GetMapTileImOn();
        if (t & 0x30) {
            if (!(t & 0x20)) return Movement_INPLACE();
            if (t & 0x1c) return Movement_INPLACE();
        }
        t = GetMapTileProperty(R, 0);
        if (!(t & 0x20)) return B31_0497();
        if (t & 0x03) return Movement_INPLACE();
        return B31_0497();
    case 6: /* left */
        t = GetMapTileImOn();
        if (t & 0x30) {
            if (!(t & 0x20)) return Movement_INPLACE();
            if (t & 0x13) return Movement_INPLACE();
        }
        t = GetMapTileProperty(L, 0);
        if (!(t & 0x20)) return B31_0497();
        if (t & 0x0c) return Movement_INPLACE();
        return B31_0497();
    case 0: /* up */
        if (GetMapTileImOn() & 0x16) return Movement_INPLACE();
        if (GetMapTileProperty(0, U) & 0x09) return Movement_INPLACE();
        return B31_0497();
    case 1: /* up-right */
        if (GetMapTileImOn() & 0x14) return Movement_INPLACE();
        if (GetMapTileProperty(0, U) & 0x08) return Movement_INPLACE();
        if (GetMapTileProperty(R, 0) & 0x02) return Movement_INPLACE();
        if (GetMapTileProperty(R, U) & 0x01) return Movement_INPLACE();
        return B31_0497();
    case 7: /* up-left */
        if (GetMapTileImOn() & 0x12) return Movement_INPLACE();
        if (GetMapTileProperty(0, U) & 0x01) return Movement_INPLACE();
        if (GetMapTileProperty(L, 0) & 0x04) return Movement_INPLACE();
        if (GetMapTileProperty(L, U) & 0x08) return Movement_INPLACE();
        return B31_0497();
    case 4: /* down */
        if (GetMapTileImOn() & 0x19) return Movement_INPLACE();
        if (GetMapTileProperty(0, D) & 0x06) return Movement_INPLACE();
        return B31_0497();
    case 3: /* down-right */
        if (GetMapTileImOn() & 0x18) return Movement_INPLACE();
        if (GetMapTileProperty(0, D) & 0x04) return Movement_INPLACE();
        if (GetMapTileProperty(R, 0) & 0x01) return Movement_INPLACE();
        if (GetMapTileProperty(R, D) & 0x02) return Movement_INPLACE();
        return B31_0497();
    case 5: /* down-left */
        if (GetMapTileImOn() & 0x11) return Movement_INPLACE();
        if (GetMapTileProperty(0, D) & 0x02) return Movement_INPLACE();
        if (GetMapTileProperty(L, 0) & 0x08) return Movement_INPLACE();
        if (GetMapTileProperty(L, D) & 0x04) return Movement_INPLACE();
        return B31_0497();
    default: /* 8: in place */
        return Movement_INPLACE();
    }
}

/* B31_03b4: tile collision for movement_direction. Carry = blocked. */
int B31_03b4(void) {
    BANK_SWAP(0x14, BANK_PRG8000); /* .BANK(Map_TileProperties) */
    Z(UNK_A2) = Z(UNK_A6);
    return movement_check();
}

/* CheckWanderingOOB: carry set if UNK_AA/AC is outside the object's area. */
static int CheckWanderingOOB(void) {
    const uint8_t ac1 = Z1(UNK_AC);
    BANK_SWAP(((ac1 >> 4) & 0x0e) | 1, BANK_PRG8000);
    Z1(UNK_68) = (uint8_t)(((ac1 >> 2) & 7) + 0x98);
    Z(UNK_68) = Z1(UNK_AA) & 0xfc;
    const uint8_t area = ind_rd(RAM_UNK_68, 1) & 0x3f;
    const int oob = area != OBJ_RD(OBJM_AREA);
    SetObjectBank(Z(map_area));
    return oob;
}

/* ------------------------------------------------------------------ */
/* Object collision (occupancy ring)                                   */

/* B31_0286: object_data = &object_memory[a]; returns its bitfield1. */
uint8_t B31_0286(uint8_t a) {
    ZW_SET(object_data, (uint16_t)(RAM_object_memory + a * OBJM_SIZEOF));
    return ind_rd(OD, OBJM_BITFIELD1);
}

/* B31_0275: object occupying ring cell UNK_A1. Returns bitfield1 (0 if
 * none, Z flag) and sets *x to the object's index. */
uint8_t B31_0275(uint8_t *x) {
    uint8_t a = ind_rd(RAM_UNK_A6, Z(UNK_A1));
    if (!a) return 0;
    if (!(a & 0x80)) a = (uint8_t)(0x28 - a);
    a = (uint8_t)(a + 4);
    if (x) *x = a;
    return B31_0286(a);
}

/* B30_1ef9: update screen position, and move the occupancy stamp. */
void B30_1ef9(void) {
    Z1(UNK_68) = OBJ_RD(OBJM_COL_OFFSET);
    Z(UNK_6A) = OBJ_RD(OBJM_COL_POINTER);
    Z1(UNK_6A) = OBJ_RD(OBJM_COL_POINTER + 1);

    if (!(OBJ_RD(OBJM_TYPE) & 0x80)) {
        const uint16_t dx = (uint16_t)(OBJ_RD16(OBJM_XPOS) - (uint16_t)(ZW(player_x) + 0x60));
        const uint16_t dy = (uint16_t)(OBJ_RD16(OBJM_YPOS) - (uint16_t)(ZW(player_y) + 0xa4));
        ZW_SET(UNK_60, dx);
        ZW_SET(UNK_64, dy);
        OBJ_WR(OBJM_TILES, OBJ_RD(OBJM_TILES) | (uint8_t)(((dx >> 8) & 4) << 5));
        OBJ_WR(OBJM_NOT_OAM, OBJ_RD(OBJM_NOT_OAM) | (uint8_t)(((dy >> 8) & 4) << 5));
        OBJ_WR(OBJM_SXPOS, (uint8_t)(dx >> 2));
        OBJ_WR(OBJM_SYPOS, (uint8_t)(dy >> 2));
        Z1(UNK_60) = (uint8_t)((dx >> 8) >> 2);
        Z1(UNK_64) = (uint8_t)((dy >> 8) >> 2);
        if (Z(movement_direction) & 0x80) {
            ind_wr(RAM_UNK_6A, Z1(UNK_68), Z(UNK_36));
            return;
        }
        OBJ_WR16(OBJM_XPOS, rd16(RAM_UNK_3A));
        OBJ_WR16(OBJM_YPOS, rd16(RAM_UNK_3A + 2));
        OBJ_WR(OBJM_COL_OFFSET, Z(UNK_A1));
        OBJ_WR(OBJM_COL_POINTER, Z(UNK_A6));
        OBJ_WR(OBJM_COL_POINTER + 1, Z1(UNK_A6));
        ind_wr(RAM_UNK_A6, Z(UNK_A1), Z(UNK_36));
    }
    /* Leaving the old cell: clear it if it still holds our stamp. */
    const uint8_t v = (uint8_t)(Z(UNK_36) ^ ind_rd(RAM_UNK_6A, Z1(UNK_68)));
    if (v == 0) ind_wr(RAM_UNK_6A, Z1(UNK_68), 0);
}

void B30_1fbf(void) {
    Z(UNK_A1) = OBJ_RD(OBJM_COL_OFFSET);
    Z(UNK_A6) = OBJ_RD(OBJM_COL_POINTER);
    Z1(UNK_A6) = OBJ_RD(OBJM_COL_POINTER + 1);
    ind_wr(RAM_UNK_A6, Z(UNK_A1), 0);
    OBJ_WR(OBJM_TYPE, 0);
}

/* B31_09fa: object in the way of the player's step. Carry = blocked. */
static int B31_09fa(void) {
    uint8_t x = 0;
    const uint8_t bf = B31_0275(&x);
    if (getenv("M1_DEBUG"))
        fprintf(stderr, "[dbg] step dir=%02X cell=%02X occ=%02X bf=%02X obj=%04X type=%02X\n",
                Z(movement_direction), Z(UNK_A1), ind_rd(RAM_UNK_A6, Z(UNK_A1)), bf,
                ZW(object_data), bf ? ind_rd(OD, 0) : 0);
    if (!bf) return 0;
    int c = (bf & 0x80) != 0; /* collidable */
    if (!((Z(movement_direction) & 1) && c)) {
        if (!Z(UNK_f)) {
            ind_wr(OD, OBJM_PLAYER_TOUCH, Z(movement_direction) | 0x40);
            if (!(Z(is_scripted) & 0x80)) Z(is_scripted) = x;
        }
        if (!c) return 0;
    }
    if (!(Z(autowalk_direction) & 0x10)) return 1;
    return 0;
}

/* ------------------------------------------------------------------ */
/* Flags                                                               */

void GetObjectData(void) {
    Z(object_data) = OBJ_RD(OBJM_DATA_PTR);
    Z1(object_data) = OBJ_RD(OBJM_DATA_PTR + 1);
}

/* get_story_flag_data: *bit = flag bit index, returns the event flag byte
 * and sets *byte_index. */
static uint8_t get_story_flag_data(uint8_t y, uint8_t *bit, uint8_t *byte_index) {
    const uint8_t d = ind_rd(OD, y);
    *bit = d & 7;
    *byte_index = d >> 3;
    return g_wram[RAM_event_flags - 0x6000 + *byte_index];
}

/* Carry set (and the object despawned) if its spawn flag says so. */
int CheckObjectNoSpawn(void) {
    GetObjectData();
    uint8_t y = OBJ_RD(OBJM_BITFIELD1) & 0x0f;
    const uint8_t mode = ind_rd(OD, y);
    y++;
    uint8_t bit, idx;
    if (mode == 5) {
        if (!(get_story_flag_data(y, &bit, &idx) & all_bits(bit))) return 0;
    } else if (mode == 6) {
        if (get_story_flag_data(y, &bit, &idx) & all_bits(bit)) return 0;
    } else {
        return 0;
    }
    OBJ_WR(OBJM_TYPE, OBJ_RD(OBJM_TYPE) | 0x80);
    return 1;
}

/* ------------------------------------------------------------------ */
/* Ticks                                                               */

static void B31_072e(void) { Z(movement_direction) = 0x88; }
static void ResetObjectMScreenVel(void) { OBJ_WR(OBJM_SXVEL, 0); OBJ_WR(OBJM_SYVEL, 0); }
static void ClampObjectMTileCount(void) { OBJ_WR(OBJM_TILES, OBJ_RD(OBJM_TILES) & 0x3f); }
static void SetObjectMNotOam(void) { OBJ_WR(OBJM_NOT_OAM, 0x38); }
static void B31_074d(void) { OBJ_WR(OBJM_TILES, OBJ_RD(OBJM_TILES) | 0x40); }

static void DummyTick(void) {}

static void B31_0720(void) {
    ResetObjectMScreenVel();
    ClampObjectMTileCount();
    SetObjectMNotOam();
    B31_059b(0);
    B31_072e();
}

static void B31_0720_FlagCheck(void) { if (!CheckObjectNoSpawn()) B31_0720(); }

static void set_story_flag_data(uint8_t idx, uint8_t v) {
    g_wram[RAM_event_flags - 0x6000 + idx] = v;
    B31_0720();
}

static void OBJTICK_Flagset_See(void) {
    GetObjectData();
    uint8_t bit, idx;
    const uint8_t v = get_story_flag_data(4, &bit, &idx);
    set_story_flag_data(idx, v | all_bits(bit));
}

static void OBJTICK_Flagreset_See(void) {
    GetObjectData();
    uint8_t bit, idx;
    const uint8_t v = get_story_flag_data(4, &bit, &idx);
    set_story_flag_data(idx, (uint8_t)((v | all_bits(bit)) ^ all_bits(bit)));
}

/* obj_do_teleport: door target from object data (UNK_60),y. */
void obj_do_teleport(uint8_t y) {
    const uint16_t x = (uint16_t)((ind_rd(RAM_UNK_60, y) | (ind_rd(RAM_UNK_60, (uint8_t)(y + 1)) << 8)) - 0x200);
    const uint16_t yy = (uint16_t)((ind_rd(RAM_UNK_60, (uint8_t)(y + 2)) | (ind_rd(RAM_UNK_60, (uint8_t)(y + 3)) << 8)) - 0x1c0);
    W(xpos_music) = (uint8_t)x;
    W(xpos_music + 1) = (uint8_t)(x >> 8);
    W(ypos_direction) = (uint8_t)yy;
    W(ypos_direction + 1) = (uint8_t)(yy >> 8);
    Z(fade_flag) = 0x40;
}

void obj_prep_teleport(uint8_t y) {
    Z(UNK_60) = Z(object_data);
    Z1(UNK_60) = Z1(object_data);
    obj_do_teleport(y);
}

static int get_obj_doorargdef_header(void) {
    GetObjectData();
    obj_prep_teleport(4);
    B31_072e();
    return 1;
}

static void OBJTICK_Hole(void) {
    if (OBJ_RD(OBJM_PLAYER_TOUCH)) get_obj_doorargdef_header();
    else B31_072e();
}

static int OBJTICK_Door_c(void) {
    const uint8_t a = (uint8_t)(((OBJ_RD(OBJM_DIRECTION) | 0x40) ^ OBJ_RD(OBJM_PLAYER_TOUCH)) & 0x4f);
    if (!a) return get_obj_doorargdef_header();
    B31_072e();
    return 0;
}
static void OBJTICK_Door(void) { OBJTICK_Door_c(); }

static void OBJTICK_Stairs(void) {
    if (OBJTICK_Door_c()) Z(fade_type) = 1;
}

/* B31_07fc: RNG, unless NPCs are frozen (UNK_24+1), in which case the
 * caller is abandoned for OBJTICK_Stationary_NPC. Returns -1 then. */
static int B31_07fc(void) {
    if (Z1(UNK_24)) return -1;
    return RNG_BYTE();
}

static void OBJTICK_Stationary_NPC(void) {
    Z(movement_direction) = 0x88;
    B31_0567();
}

static void WriteShakePointer(void) {
    OBJ_WR(OBJM_SXVEL, (uint8_t)CPU_ShakeTable);
    OBJ_WR(OBJM_SYVEL, (uint8_t)(CPU_ShakeTable >> 8));
    ClampObjectMTileCount();
    OBJ_WR(OBJM_NOT_OAM, 0x78);
    B31_059b(0);
    B31_072e();
}

/* B31_07dc: try to wander one step in direction a. */
static void B31_07dc(uint8_t a) {
    Z(movement_direction) = a;
    B31_05bd();
    if (CheckWanderingOOB()) { OBJTICK_Stationary_NPC(); return; }
    if (!B31_01d4()) { OBJTICK_Stationary_NPC(); return; }
    if (B31_0275(0)) { OBJTICK_Stationary_NPC(); return; }
    if (B31_03b4()) { OBJTICK_Stationary_NPC(); return; }
    B31_0567();
}

static void B31_06d9(void) {
    if (CheckObjectNoSpawn()) return;
    const int r = B31_07fc();
    if (r < 0) { OBJTICK_Stationary_NPC(); return; }
    const uint8_t a = (uint8_t)((r & 0xf0) >> 3);
    if (a >= 8) { WriteShakePointer(); return; }
    B31_07dc(a);
    ClampObjectMTileCount();
}

static void B31_06f7(void) {
    const int r = B31_07fc();
    if (r < 0) { OBJTICK_Stationary_NPC(); return; }
    if (r & 0xf0) B31_0720();
    else WriteShakePointer();
}
static void B31_06f1(void) { if (!CheckObjectNoSpawn()) B31_06f7(); }

uint8_t GetPresentFlag(uint8_t *bit) {
    const int c = (ind_rd(OD, 6) & 0x80) != 0;
    const uint8_t d = ind_rd(OD, 7);
    *bit = d & 7;
    const uint8_t idx = (uint8_t)(((d >> 1) | (c << 7)) >> 2);
    return g_wram[RAM_present_flags - 0x6000 + idx];
}

static void OBJTICK_Present(void) {
    ResetObjectMScreenVel();
    ClampObjectMTileCount();
    SetObjectMNotOam();
    GetObjectData();
    uint8_t bit;
    const uint8_t v = GetPresentFlag(&bit);
    B31_059b((v & all_bits(bit)) ? 4 : 0);
    B31_072e();
}

/* B31_0965 / B31_095b tails. */
static void B31_0967(uint8_t a) { OBJ_WR(OBJM_TYPE, a); }

static void B31_0788(void) {
    if (!OBJ_RD(OBJM_UNK3 + 1)) {
        OBJ_WR(OBJM_UNK3 + 1, OBJM_AREA);
        OBJ_WR(OBJM_DIRECTION, (uint8_t)((OBJ_RD(OBJM_DIRECTION) ^ 4) & 0x0f));
    }
    Z(movement_direction) = OBJ_RD(OBJM_DIRECTION);
    B31_05af();
    if (B31_01d4()) {
        Z(autowalk_direction) = 0xf8;
        B31_0552();
        return;
    }
    Z(autowalk_direction) = 0;
    B31_0967(0x80);
}

static void wander(uint8_t a) {
    /* B31_07d2 */
    a = (uint8_t)(a >> 2);
    if (a >= 8) { OBJTICK_Stationary_NPC(); return; }
    OBJ_WR(OBJM_DIRECTION, a);
    B31_07dc(a);
}

static void OBJTICK_Wandering_NPC(void) {
    const int r = B31_07fc();
    if (r < 0) { OBJTICK_Stationary_NPC(); return; }
    wander((uint8_t)(r & 0xf8));
}

static void OBJTICK_Wandering_NPC_FlagCheck(void) {
    if (!CheckObjectNoSpawn()) OBJTICK_Wandering_NPC();
}

static void OBJTICK_Wandering_NPC_Fast(void) {
    const int r = B31_07fc();
    if (r < 0) { OBJTICK_Stationary_NPC(); return; }
    uint8_t a = (uint8_t)(r & 0xe0);
    const int c = (a >> 1) & 1; /* lsr twice: carry = bit 1 */
    a = (uint8_t)(a >> 2);
    if (!c) { wander(a); return; }
    /* Carry set falls through into the flag-checked slow wanderer. */
    OBJTICK_Wandering_NPC_FlagCheck();
}

static void OBJTICK_Wandering_NPC_Fast_FlagCheck(void) {
    if (!CheckObjectNoSpawn()) OBJTICK_Wandering_NPC_Fast();
}

static void OBJTICK_Stationary_NPC_FlagCheck(void) {
    if (!CheckObjectNoSpawn()) OBJTICK_Stationary_NPC();
}

static void OBJTICK_Spinning_NPC(void) {
    const int r = B31_07fc();
    if (r < 0) { OBJTICK_Stationary_NPC(); return; }
    const uint8_t a = (uint8_t)((r & 0xe0) >> 4);
    if (a >= 8) { OBJTICK_Stationary_NPC(); return; }
    OBJ_WR(OBJM_DIRECTION, a);
    OBJTICK_Stationary_NPC();
    B31_074d();
}

static void OBJTICK_Spinning_NPC_FlagCheck(void) {
    if (!CheckObjectNoSpawn()) OBJTICK_Spinning_NPC();
}

static void B31_082b(uint8_t a) {
    if (a != 0) { OBJTICK_Stationary_NPC(); return; }
    Z(autowalk_direction) = 0;
    const uint8_t t = OBJ_RD(OBJM_UNK2) & 0x7f;
    SetObjectType(t);
    TickObject(t);
}

/* OBJTICK_Moving: objects following a scripted path. */
static void OBJTICK_Moving(void) {
    uint8_t a = OBJ_RD(OBJM_UNK3 + 1);
    if (!a) {
        const uint16_t p = OBJ_RD16(OBJM_UNK2 + 1);
        ZW_SET(object_data, p);
        OBJ_WR16(OBJM_UNK2 + 1, p + 2);
        const uint8_t cmd = ind_rd(OD, 0);
        if (cmd < 0x10) { B31_082b(cmd); return; }
        OBJ_WR(OBJM_UNK3, cmd);
        a = ind_rd(OD, 1);
    }
    a = (uint8_t)(a - 1);
    OBJ_WR(OBJM_UNK3 + 1, a);
    if (!a) {
        ZW_SET(object_data, OBJ_RD16(OBJM_UNK2 + 1));
        if (ind_rd(OD, 0) < 0x10)
            Z(is_scripted) = (uint8_t)(0x28 - Z(UNK_36) + 0x84);
    }
    const uint8_t x = OBJ_RD(OBJM_UNK3);
    uint8_t t = x;
    if (x & 0x20)
        t = fixed_rd((uint16_t)(CPU_Object_Configs + 2 + (uint8_t)(OBJ_RD(OBJM_UNK2) << 2)));
    else
        t = x & 0x20; /* A is (x & $20) = 0 here */
    OBJ_WR(OBJM_TILES, t);
    if (!(x & 0x08)) OBJ_WR(OBJM_DIRECTION, x & 7);
    if (!(x & 0x80)) {
        Z(movement_direction) = x & 7;
        B31_05bd();
    } else {
        Z(movement_direction) = 0x88;
    }
    Z(autowalk_direction) = (uint8_t)(((x & 0x40) << 1) | 0x70 | Z(movement_direction));
    B31_0567();
}

static void obj_set_chr_spr_low(uint8_t a) { BANK_SWAP(a, BANK_CHR0800); }

static void B31_08d2(void) {
    if (CheckObjectNoSpawn()) return;
    OBJTICK_Stationary_NPC();
    B31_074d();
    obj_set_chr_spr_low(0x74);
}

static void B31_08e8(void) {
    if (CheckObjectNoSpawn()) return;
    OBJTICK_Stationary_NPC();
    obj_set_chr_spr_low(0x74);
}

static void B31_08f5(void) {
    if (CheckObjectNoSpawn()) return;
    OBJTICK_Stationary_NPC();
    obj_set_chr_spr_low(0x72);
}

/* B31_09b3: the controlling object drives the camera. */
static void B31_09b3(void) {
    Z(UNK_A0) = Z(movement_direction);
    Z(UNK_E7) = (uint8_t)((OBJ_RD(OBJM_NOT_OAM) & 0x40) | Z(UNK_1F));
    Z(shift_x) = OBJ_RD(OBJM_SXVEL);
    Z(shift_y) = OBJ_RD(OBJM_SYVEL);
}

/* B31_09cd: next direction from autowalk or the pad; bit 7 = none. */
static uint8_t B31_09cd(void) {
    const uint8_t aw = Z(autowalk_direction);
    if (aw) {
        if (aw & 0x80) return aw;
        const uint8_t x = OBJ_RD(OBJM_UNK3);
        OBJ_WR(OBJM_UNK3, aw);
        return x & 0x8f;
    }
    const uint8_t x = Z(pad1_hold) & 0x0f;
    const uint8_t dir = fixed_rd((uint16_t)(CPU_Direction_By_Input + x));
    uint8_t d = Z(UNK_d);
    if (d & 0x80) {
        d &= 0x0f;
        if (d == dir) return 0x88;
        Z(UNK_d) = d;
    }
    return dir;
}

static void B31_0a24(void) {
    GetObjectData();
    if (ind_rd(OD, 1) & 0x40) ClampObjectMTileCount();
}

static void B31_095b(int carry) {
    Z(movement_direction) = 0;
    Z(is_tank) = 0;
    B31_0967(carry ? 0x10 : 0x80);
}

static void B31_094c(void) {
    /* The carry B31_095b tests is still the one OBJTICK_Player's
     * `lda is_tank / asl a` left: bit 7 of is_tank. */
    const int carry = (Z(is_tank) & 0x80) != 0;
    Z(UNK_A0) = 0x88;
    Z(UNK_E7) = 0;
    Z(shift_x) = 0;
    Z(shift_y) = 0;
    ResetObjectMScreenVel();
    B31_095b(carry);
}

/* Party followers. */
static void B31_0905(void) {
    if (Z(is_tank)) { B31_095b(0); return; }
    if (!(Z(movement_direction) & 0x80)) {
        const uint8_t x = OBJ_RD(OBJM_UNK2);
        OBJ_WR(OBJM_UNK2, Z(player_direction));
        OBJ_WR(OBJM_DIRECTION, x);
        Z(player_direction) = x;
        const uint8_t u = OBJ_RD(OBJM_UNK3);
        OBJ_WR(OBJM_UNK3, Z(movement_direction));
        Z(movement_direction) = u;
        if (!(u & 0x80)) B31_05bd();
    }
    B31_0567();
    B31_0a24();
    if ((OBJ_RD(OBJM_TILES) & 0x0f) == 10) /* EVE */
        BANK_SWAP(((Z(step_count) << 1) & 2) | 0x70, BANK_CHR0800);
}

static void OBJTICK_Player(void) {
    if ((uint8_t)(Z(is_tank) << 1)) { B31_094c(); return; }
    uint8_t a = B31_09cd();
    int blocked = 0;
    if (a & 0x80) {
        blocked = 1;
    } else {
        OBJ_WR(OBJM_DIRECTION, a);
        Z(player_direction) = a;
        for (;;) {
            Z(movement_direction) = a;
            B31_05bd();
            if (Z1(UNK_24) >= 0x28) break;
            if (B31_09fa()) { blocked = 1; break; }
            if (B31_03b4()) { blocked = 1; break; }
            const uint8_t prop = Z1(movement_direction);
            if (!(prop & 0x80)) break;
            if (prop & 0x40) {
                OBJ_WR(OBJM_DIRECTION, 0);
                Z(player_direction) = 0;
                break;
            }
            /* Sliding tile: turn one step counter-clockwise and retry. */
            a = (uint8_t)((Z(movement_direction) - 1) & 0x0f);
        }
    }
    if (blocked) Z(movement_direction) = 0x88;
    B31_0567();
    B31_0a24();
    B31_09b3();
}

/* Vehicles and special controllers. */
static uint8_t B31_0b0b(void) {
    const uint8_t x = B31_0607();
    OBJ_WR(OBJM_SXVEL, xy((uint8_t)(x + 6)));
    OBJ_WR(OBJM_SYVEL, xy((uint8_t)(x + 7)));
    ClampObjectMTileCount();
    SetObjectMNotOam();
    if (Z(movement_direction) & 0x80) return Z(movement_direction);
    const uint8_t v = fixed_rd((uint16_t)(CPU_B31_0c35 + OBJ_RD(OBJM_DIRECTION)));
    OBJ_WR(OBJM_TILES, (uint8_t)((v & 0x40) | OBJ_RD(OBJM_TILES)));
    return v & 0x1f;
}

static void B31_0abb(void) {
    Z(movement_direction) = 0x88;
    B31_0b0b();
    B31_09b3();
}

static void OBJTICK_TrainHead(void) {
    uint8_t a = OBJ_RD(OBJM_UNK3 + 1);
    if (!a) {
        const uint8_t i = SetObjectBank(Z(map_area));
        ZW_SET(UNK_60, cpu_read16((uint16_t)(0x8000 + i * 2)));
        uint8_t y = (uint8_t)(OBJ_RD(OBJM_UNK2 + 1) << 1);
        Z(object_data) = ind_rd(RAM_UNK_60, y);
        Z1(object_data) = ind_rd(RAM_UNK_60, (uint8_t)(y + 1));
        y = OBJ_RD(OBJM_UNK2 + 2);
        const uint8_t cmd = ind_rd(OD, y);
        if (cmd < 0x10) {
            /* B31_0a9b: end of the track; teleport the party. */
            if (cmd == 0) Z(is_tank) = 0;
            y++;
            obj_prep_teleport(y);
            y = (uint8_t)(y + 4);
            OBJ_WR(OBJM_UNK2 + 2, y);
            if (!Z(is_tank)) {
                Z(is_tank) = 0x80;
                TeleportParty();
                B30_0daf(0);
            }
            B31_0abb();
            return;
        }
        a = ind_rd(OD, (uint8_t)(y + 1));
        OBJ_WR(OBJM_UNK2 + 2, (uint8_t)(y + 2));
        OBJ_WR(OBJM_UNK3, cmd);
    }
    OBJ_WR(OBJM_UNK3 + 1, (uint8_t)(a - 1));
    const uint8_t u = OBJ_RD(OBJM_UNK3);
    if (u & 0x80) { B31_0abb(); return; }
    Z(movement_direction) = u & 0x0f;
    OBJ_WR(OBJM_DIRECTION, u & 0x0f);
    B31_05bd();
    B31_059b(B31_0b0b());
    B31_09b3();
}

static void OBJTICK_TrainTail(void) {
    if (!(Z(movement_direction) & 0x80)) {
        const uint8_t x = OBJ_RD(OBJM_UNK3);
        OBJ_WR(OBJM_UNK3, Z(movement_direction));
        if (!(x & 0x80)) {
            Z(movement_direction) = x;
            OBJ_WR(OBJM_DIRECTION, x ^ 4);
            const int behind = rd16(RAM_object_memory + 6) >= OBJ_RD16(OBJM_YPOS);
            uint8_t bf = OBJ_RD(OBJM_BITFIELD1);
            bf = behind ? (uint8_t)(bf & 0xef) : (uint8_t)(bf | 0x10);
            OBJ_WR(OBJM_BITFIELD1, bf);
            B31_05bd();
            uint8_t f = B31_0b0b();
            const uint8_t v = fixed_rd((uint16_t)(CPU_B31_0c35 + OBJ_RD(OBJM_DIRECTION)));
            if (v >= 0x40) f = (uint8_t)(f - 4);
            B31_059b(f);
            return;
        }
    }
    Z(movement_direction) = 0x88;
    B31_0b0b();
}

static void B31_0b76(void) {
    B31_0567();
    B31_074d();
    Z(movement_direction) = Z(UNK_A0);
    const uint8_t x = B31_0607();
    Z(UNK_E7) = Z(UNK_1F);
    Z(shift_x) = xy((uint8_t)(x + 6));
    Z(shift_y) = xy((uint8_t)(x + 7));
}

static void B31_0b3a(void) {
    const uint8_t a = B31_09cd();
    if (a & 0x80) {
        Z(UNK_A0) = 0x88;
        Z(movement_direction) = 0x88;
        B31_0b76();
        return;
    }
    OBJ_WR(OBJM_DIRECTION, a);
    Z(UNK_A0) = a;
    uint8_t x = a;
    uint8_t u = OBJ_RD(OBJM_UNK3 + 1);
    if (u) {
        if (!(u & 0x80)) {
            u = (uint8_t)(u - 1);
            OBJ_WR(OBJM_UNK3 + 1, u);
            if (u < 5) x = 7;
        } else {
            OBJ_WR(OBJM_UNK3 + 1, (uint8_t)(u + 1));
            if (u < 0xfd) x = 5;
        }
    }
    Z(movement_direction) = x;
    B31_05bd();
    B31_0b76();
}

static void B31_0b92(void) {
    const uint8_t a = B31_09cd();
    int stop = 1;
    if (!(a & 0x80)) {
        OBJ_WR(OBJM_DIRECTION, a);
        Z(movement_direction) = a;
        B31_05bd();
        if (!B31_09fa()) {
            if (Z(autowalk_direction)) {
                stop = 0;
            } else {
                BANK_SWAP(0x14, BANK_PRG8000);
                Z(UNK_A2) = Z(UNK_A6);
                GetMapTileImOn();
                SetObjectBank(Z(map_area));
                if (Z1(movement_direction) & 0x40) stop = 0;
            }
        }
    }
    if (stop) Z(movement_direction) = 0x88;
    B31_0567();
    B31_09b3();
}

static void B31_08de(void) {
    B31_0b92();
    B31_074d();
    obj_set_chr_spr_low(0x74);
}

static void B31_0bca(void) {
    const uint8_t a = B31_09cd();
    Z(movement_direction) = a;
    if (!(a & 0x80)) B31_05bd();
    B31_0567();
    ClampObjectMTileCount();
    B31_09b3();
}

typedef void (*TickFn)(void);
static const TickFn k_ticks[0x2e] = {
    DummyTick, OBJTICK_Door, OBJTICK_Door, OBJTICK_Stairs, OBJTICK_Hole, DummyTick, DummyTick,
    OBJTICK_Moving, OBJTICK_Player, B31_0b3a, B31_0b92, B31_08de, B31_0905, OBJTICK_TrainHead,
    OBJTICK_TrainTail, B31_0bca,
    OBJTICK_Stationary_NPC, OBJTICK_Wandering_NPC, OBJTICK_Wandering_NPC_Fast, OBJTICK_Spinning_NPC,
    OBJTICK_Stationary_NPC_FlagCheck, OBJTICK_Wandering_NPC_FlagCheck,
    OBJTICK_Wandering_NPC_Fast_FlagCheck, OBJTICK_Spinning_NPC_FlagCheck,
    B31_0720, B31_0720, B31_0720, B31_0720,
    B31_0720_FlagCheck, B31_0720_FlagCheck, B31_0720_FlagCheck, B31_0720_FlagCheck,
    OBJTICK_Present, B31_06f1, OBJTICK_Wandering_NPC_Fast, B31_0720, B31_0720, B31_0720,
    B31_0788, B31_06d9, B31_08d2, OBJTICK_Flagset_See, OBJTICK_Flagreset_See,
    B31_08f5, B31_08e8, B31_0720_FlagCheck,
};

void TickObject(uint8_t type) {
    /* The original indexes Object_Configs with type*4 (8-bit), so types
     * past $3F wrap; real data never does that. */
    type &= 0x3f;
    if (type < 0x2e) k_ticks[type]();
}

/* ------------------------------------------------------------------ */
/* Per-step passes                                                     */

static int obj_slot(void) { return (int)((uint16_t)(ZW(object_pointer) - RAM_object_memory) >> 5); }

/* Running: Fixed, second half of an NPC's move: no new step, but the
 * screen position follows the camera, at the move's midpoint (the
 * NPC's position is already the destination). The off-screen bits are
 * set afresh, as a tick does before B30_1ef9. */
static void run_hold_npc(void) {
    const int8_t vx = (int8_t)OBJ_RD(OBJM_SXVEL), vy = (int8_t)OBJ_RD(OBJM_SYVEL);
    const uint16_t x = (uint16_t)(OBJ_RD16(OBJM_XPOS) - vx * 32);
    const uint16_t y = (uint16_t)(OBJ_RD16(OBJM_YPOS) - vy * 32);
    const uint16_t dx = (uint16_t)(x - (uint16_t)(ZW(player_x) + 0x60));
    const uint16_t dy = (uint16_t)(y - (uint16_t)(ZW(player_y) + 0xa4));
    OBJ_WR(OBJM_TILES, (uint8_t)((OBJ_RD(OBJM_TILES) & 0x7f) | (((dx >> 8) & 4) << 5)));
    OBJ_WR(OBJM_NOT_OAM, (uint8_t)((OBJ_RD(OBJM_NOT_OAM) & 0x7f) | (((dy >> 8) & 4) << 5)));
    OBJ_WR(OBJM_SXPOS, (uint8_t)(dx >> 2));
    OBJ_WR(OBJM_SYPOS, (uint8_t)(dy >> 2));
}

/* B30_1e99: activate/deactivate world objects, then tick active ones. */
void B30_1e99(void) {
    B30_1e29();
    do {
        B30_1e4b();
        if (OBJ_RD(OBJM_AREA) != Z(map_area)) {
            if (!((uint8_t)(OBJ_RD(OBJM_TYPE) << 1)) || !IsObjectNearPlayer()) {
                InitializeObject();
                run_npc_clear(obj_slot());
                margin_npcs_handoff((uint8_t)(0x28 - Z(UNK_36)));
            } else
                goto active;
        }
        if (!((uint8_t)(OBJ_RD(OBJM_TYPE) << 1))) goto next;
        if (!IsObjectNearPlayer()) {
            OBJ_WR(OBJM_TYPE, OBJ_RD(OBJM_TYPE) | 0x80);
            run_npc_clear(obj_slot());
            goto next;
        }
    active:
        OBJ_WR(OBJM_TYPE, OBJ_RD(OBJM_TYPE) & 0x3f);
    next:
        NextObjectPointer();
    } while (--Z(UNK_36));

    B30_1e3e();
    do {
        const uint8_t t = OBJ_RD(OBJM_TYPE);
        if (t && !(t & 0x80) && g_run_fixed_active && run_slow_type(t) && run_npc_step(obj_slot())) {
            /* The pass above woke every object in the window; a story-flag
             * NPC goes back to sleep in its tick (CheckObjectNoSpawn). This
             * pass skips the tick, so do that check here, or a hidden NPC
             * shows while running. */
            const uint8_t tt = t & 0x3f;
            if (!(tt >= 0x15 && tt <= 0x17) || !CheckObjectNoSpawn()) run_hold_npc();
        } else if (t && !(t & 0x80)) {
            /* Widescreen: objects awake only because of the wider window
             * use their own random numbers, so the game's sequence (and
             * with it encounters) stays the same as at 4:3. */
            const int margin = g_ws_extra_cells && !in_original_window();
            uint8_t keep0 = 0, keep1 = 0;
            if (margin) {
                keep0 = Z(random_num); keep1 = Z1(random_num);
                Z(random_num) = s_margin_rng[0]; Z1(random_num) = s_margin_rng[1];
            }
            TickObject(t);
            B30_1ef9();
            g_obj_ticked[obj_slot()] = 1;
            if (margin) {
                s_margin_rng[0] = Z(random_num); s_margin_rng[1] = Z1(random_num);
                Z(random_num) = keep0; Z1(random_num) = keep1;
            }
        }
        NextEntity();
    } while (--Z(UNK_36));
    margin_npcs_step();
}

/* B30_1d01: tick the party (4 records) and save the position. */
void B30_1d01(void) {
    BeginPartyObjectIteration();
    do {
        const uint8_t t = OBJ_RD(OBJM_TYPE);
        if ((uint8_t)(t << 1)) {
            if (!IsObjectNearPlayer()) {
                OBJ_WR(OBJM_TYPE, t | 0x80);
            } else {
                OBJ_WR(OBJM_TYPE, t & 0x3f);
                TickObject(t & 0x3f);
                B30_1ef9();
            }
        }
        NextEntity();
    } while (++Z(UNK_36));

    if (!Z(fade_flag)) {
        W(xpos_music) = (uint8_t)((Z(player_x) & 0xc0) | g_ram[RAM_current_music]);
        W(xpos_music + 1) = Z1(player_x);
        W(ypos_direction) = (uint8_t)((Z(player_y) & 0xc0) | g_wram[RAM_object_memory - 0x6000 + 0x15]);
        W(ypos_direction + 1) = Z1(player_y);
    }
}

uint8_t g_sprite_slot_obj_next[32], g_sprite_slot_obj[32];

/* B30_1fda: copy active objects' sprites into SpriteObjects 1..31. */
void B30_1fda(void) {
    uint8_t x;
    memset(g_sprite_slot_obj_next, 0, sizeof(g_sprite_slot_obj_next));
    if (g_wram[RAM_event_flags - 0x6000 + 31] & 1) {
        ZW_SET(object_pointer, RAM_object_memory + 0x80);
        Z(UNK_36) = 0x28;
    } else {
        ZW_SET(object_pointer, RAM_object_memory);
        Z(UNK_36) = 0x2c;
    }
    Z(sprite_object_set2_start) = 3 * 8;
    g_ram[RAM_SPRITE_OBJECTS] = 0;
    g_run_slow_sprites = 0;
    x = 8;
    for (;;) {
        const uint8_t t = OBJ_RD(OBJM_TYPE);
        if (t && !(t & 0x80) && (OBJ_RD(OBJM_TILES) & 0x3f)) {
            uint8_t saved = 0;
            if (OBJ_RD(OBJM_BITFIELD1) & OBJ_BF1_HIGHPRIORITY) { saved = x; x = 0; }
            Z(UNK_37) = saved;
            OBJ_WR(OBJM_OAM2, x);
            g_sprite_slot_obj_next[x >> 3] = (uint8_t)(obj_slot() + 1);
            if (run_slow_type(t)) g_run_slow_sprites |= 1u << (x >> 3);
            for (uint8_t y = OBJM_TILES; y < OBJM_TILES + 6; y++) {
                g_ram[RAM_SPRITE_OBJECTS + x] = OBJ_RD(y);
                x++;
            }
            const uint8_t walk = (g_ram[RAM_SPRITE_OBJECTS + (uint8_t)(x - 6)] & 0x40) ? 4 : 0;
            const uint16_t def = (uint16_t)(OBJ_RD16(OBJM_SPRITE) + walk);
            g_ram[RAM_SPRITE_OBJECTS + x] = (uint8_t)def; x++;
            g_ram[RAM_SPRITE_OBJECTS + x] = (uint8_t)(def >> 8); x++;
            if (x == 0) return; /* all 32 SpriteObjects used */
            /* A high-priority object took slot 0; resume where we were. */
            if (Z(UNK_37)) x = Z(UNK_37);
        }
        NextEntity();
        if (--Z(UNK_36) == 0) break;
    }
    /* Clear the remaining SpriteObjects. */
    do {
        g_ram[RAM_SPRITE_OBJECTS + x] = 0;
        x = (uint8_t)(x + 8);
    } while (x);
}

/* B31_0065: undo the walking-frame +4 on all SpriteObjects. */
void B31_0065(void) {
    uint8_t x = 0;
    do {
        if (g_ram[RAM_SPRITE_OBJECTS + x] & 0x40) {
            const uint16_t p = (uint16_t)(g_ram[RAM_SPRITE_OBJECTS + x + 6] |
                                          (g_ram[RAM_SPRITE_OBJECTS + x + 7] << 8));
            const uint16_t n = (uint16_t)(p - 4);
            g_ram[RAM_SPRITE_OBJECTS + x + 6] = (uint8_t)n;
            g_ram[RAM_SPRITE_OBJECTS + x + 7] = (uint8_t)(n >> 8);
        }
        x = (uint8_t)(x + 8);
    } while (x);
}
