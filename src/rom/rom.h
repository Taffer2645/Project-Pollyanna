#pragma once
#include <stddef.h>
#include <stdint.h>
#include "generated/rom_symbols.h"

/* The user's EarthBound Beginnings (US prototype) ROM. Nothing from it is
 * built into the port; all game data is read from here at startup. */

#define ROM_HEADER_SIZE 16u
#define ROM_PRG_SIZE    0x40000u /* 32 x 8KB banks */
#define ROM_CHR_SIZE    0x40000u /* 256 x 1KB banks */

enum { ROM_REGION_US, ROM_REGION_JP };

typedef struct Rom {
    int region;         /* ROM_REGION_*: which game, and g_sym's table */
    uint8_t *file;      /* whole image, header included (always room for 512KB) */
    size_t file_size;
    const uint8_t *prg; /* file + 16 */
    const uint8_t *chr; /* file + 16 + PRG */
} Rom;

extern Rom g_rom;
/* MOTHER (Japan) is loaded: the disassembly's VER_JP branches apply. */
#define VER_JP (g_rom.region == ROM_REGION_JP)

/* Returns 0 and fills err on failure. Accepts iNES or NES 2.0 headers,
 * and headerless or wrongly headered dumps (given the iNES header). */
int rom_load(const char *path, char *err, size_t err_len);
/* Reads a 512KB image the way rom_load does (header fixed up) without
 * checking which game it is, for comparing an edited ROM. *image is
 * malloc'd, 16 + 512KB. */
int rom_read_image(const char *path, uint8_t **image, char *err, size_t err_len);
void rom_free(void);

/* Byte from an 8KB PRG bank (0..31) at an offset within the bank. */
static inline uint8_t prg8(int bank, unsigned off) {
    return g_rom.prg[((unsigned)(bank & 31) << 13) | (off & 0x1fffu)];
}
/* Byte at a ROM_ file offset from rom_symbols.h. */
static inline uint8_t rom_at(unsigned file_off) {
    return g_rom.file[file_off];
}
/* Pointer to an 8x8 2bpp tile (16 bytes) in 1KB CHR bank `bank`. */
static inline const uint8_t *chr_tile(int bank, int tile) {
    return g_rom.chr + ((unsigned)(bank & 0xff) << 10) + ((unsigned)(tile & 63) << 4);
}
