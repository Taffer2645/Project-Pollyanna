#pragma once
/* Helpers shared by the ported game routines.
 *
 * The ports keep the original's data layout: zero-page variables, object
 * memory and pointers into banked ROM. These helpers give that layout
 * readable names so the C can follow the disassembly line by line. */
#include <stdint.h>
#include "engine/hw.h"
#include "engine/nmi.h"
#include "engine/callbacks.h"
#include "engine/sched.h"
#include "game/state.h"
#include "rom/rom.h"

/* Characters the code itself writes (us/fontmap.asm, jp/fontmap.asm). */
#define TILE_SPACE ((uint8_t)(VER_JP ? 0xc0 : 0xa0))
#define TILE_QMARK ((uint8_t)(VER_JP ? 0xc2 : 0xa2))
#define Z(name)        g_ram[RAM_##name]
#define Z1(name)       g_ram[RAM_##name + 1]
#define ZW(name)       rd16(RAM_##name)
#define ZW_SET(name,v) wr16(RAM_##name, (uint16_t)(v))

/* (zp),y addressing. */
static inline uint16_t zp16(uint8_t zp) {
    return (uint16_t)(g_ram[zp] | (g_ram[(uint8_t)(zp + 1)] << 8));
}
static inline uint8_t ind_rd(uint8_t zp, uint8_t y) { return cpu_read((uint16_t)(zp16(zp) + y)); }
static inline void ind_wr(uint8_t zp, uint8_t y, uint8_t v) { cpu_write((uint16_t)(zp16(zp) + y), v); }

/* Fields of the object at object_pointer (object_m_* in ram.asm). */
enum {
    OBJM_TYPE = 0x00, OBJM_AREA = 0x01, OBJM_DATA_PTR = 0x02, OBJM_XPOS = 0x04,
    OBJM_YPOS = 0x06, OBJM_TILES = 0x08, OBJM_NOT_OAM = 0x09, OBJM_SXPOS = 0x0a,
    OBJM_SYPOS = 0x0b, OBJM_SXVEL = 0x0c, OBJM_SYVEL = 0x0d, OBJM_SPRITE = 0x0e,
    OBJM_OAM2 = 0x10, OBJM_COL_OFFSET = 0x11, OBJM_COL_POINTER = 0x12,
    OBJM_BITFIELD1 = 0x14, OBJM_DIRECTION = 0x15, OBJM_SPRITE_BASE = 0x16,
    OBJM_UNK1 = 0x18, OBJM_UNK3 = 0x19, OBJM_PLAYER_TOUCH = 0x1b,
    OBJM_SCRIPT_OFFSET = 0x1c, OBJM_UNK2 = 0x1d, OBJM_SIZEOF = 0x20,
};
#define OBJ_BF1_COLLIDABLE   0x80
#define OBJ_BF1_INTERACTABLE 0x40
#define OBJ_BF1_CHANGEDIR    0x20
#define OBJ_BF1_HIGHPRIORITY 0x10

#define OBJ_RD(f)     ind_rd(RAM_object_pointer, (f))
#define OBJ_WR(f, v)  ind_wr(RAM_object_pointer, (f), (uint8_t)(v))
#define OBJ_RD16(f)   ((uint16_t)(OBJ_RD(f) | (OBJ_RD((f) + 1) << 8)))
#define OBJ_WR16(f,v) do { uint16_t v_ = (uint16_t)(v); OBJ_WR(f, v_); OBJ_WR((f) + 1, v_ >> 8); } while (0)

/* party_info (0x40 bytes per character in the save). */
enum {
    PI_STATUS = 0x01, PI_UNK_1C = 0x1c, PI_UNK_1D = 0x1d, PI_SPRITE_POINTER = 0x1e,
};

/* SpriteObject fields at $300 + n*8. */
#define SPR_OBJ(n, f) g_ram[RAM_SPRITE_OBJECTS + (uint8_t)(n) + (f)]

/* ROM data reached through the fixed bank. */
static inline uint8_t fixed_rd(uint16_t cpu_addr) { return cpu_read(cpu_addr); }

/* WRAM labels that come from the SAVEFILE segment (CPU_ names). */
#define W(name) g_wram[CPU_##name - 0x6000]

/* Random number (RNG_BYTE). */
uint8_t RNG_BYTE(void);

/* BANK_SWAP and friends. */
#define BANK_SWAP(a, slot) bank_swap((uint8_t)(a), (slot))
static inline void EnablePRGRam(void) {}
static inline void WriteProtectPRGRam(void) {}
