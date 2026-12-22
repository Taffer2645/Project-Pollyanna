#include "rom/rom.h"
#include "platform/files.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

Rom g_rom;
/* The loaded ROM's disassembly addresses (generated/rom_symbols.h). */
RomSyms g_sym;

/* The supported US dumps (NES 2.0 md5 54387b6e..., iNES 5bacf7ba...) differ
 * only by header, so the check is an FNV-1a hash of the PRG+CHR payload. */
#define US_PAYLOAD_FNV 0xC50A3168u
/* "Earthbound Zero (P) (H)": the prototype with a fan fix-up (typos,
 * the title screen's layout, two font tiles, the anti-piracy check off).
 * Its changes are all data the port reads, or code it doesn't use. */
#define ZERO_FIXED_PAYLOAD_FNV 0xFB02D258u

static uint32_t fnv1a(const uint8_t *p, size_t n) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 16777619u; }
    return h;
}

#define ROM_PAYLOAD (ROM_PRG_SIZE + ROM_CHR_SIZE)
#define ROM_FILE_SIZE (ROM_HEADER_SIZE + ROM_PAYLOAD)

/* The two boards: US (256KB CHR) and MOTHER, Japan (128KB CHR). */
#define JP_CHR_SIZE 0x20000u
#define JP_PAYLOAD (ROM_PRG_SIZE + JP_CHR_SIZE)
/* MOTHER (Japan), iNES MD5 bf1e0bc9..., the build mother-main matches, and
 * its Virtual Console release (a few palette and text bytes differ). */
#define JP_PAYLOAD_FNV 0x5C45D5F9u
#define JP_VC_PAYLOAD_FNV 0x6A820E03u

static int read_image(const char *path, uint8_t **image, size_t *payload, char *err, size_t err_len) {
    FILE *f = fopen_utf8(path, "rb");
    if (!f) { snprintf(err, err_len, "Could not open ROM: %s", path); return 0; }
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    /* With its 16-byte header, or a headerless dump of PRG+CHR. */
    size_t pay = 0;
    int headered = 0;
    if (n == (long)ROM_FILE_SIZE || n == (long)ROM_PAYLOAD) pay = ROM_PAYLOAD;
    if (n == (long)(ROM_HEADER_SIZE + JP_PAYLOAD) || n == (long)JP_PAYLOAD) pay = JP_PAYLOAD;
    headered = pay && n == (long)(ROM_HEADER_SIZE + pay);
    if (!pay) {
        fclose(f);
        snprintf(err, err_len, "%s is %ld bytes; expected EarthBound Beginnings (US, 512KB) or MOTHER (Japan, 384KB).", path, n);
        return 0;
    }
    /* Always room for the US board: the Japanese CHR's missing half reads 0. */
    uint8_t *buf = calloc(1, ROM_FILE_SIZE);
    if (!buf || fread(buf + (headered ? 0 : ROM_HEADER_SIZE), 1, (size_t)n, f) != (size_t)n) {
        fclose(f); free(buf);
        snprintf(err, err_len, "Could not read ROM: %s", path);
        return 0;
    }
    fclose(f);
    /* A missing or wrong header is replaced by the iNES one of the
     * supported dump (MMC3, 256KB PRG, 256KB or 128KB CHR, battery): the
     * header describes the board, which is always the same for this game.
     * A valid iNES or NES 2.0 header is kept as it was. */
    const uint8_t chr16k = pay == ROM_PAYLOAD ? 0x20 : 0x10;
    const int valid = memcmp(buf, "NES\x1a", 4) == 0 && buf[4] == 0x10 && buf[5] == chr16k &&
                      ((buf[6] >> 4) | (buf[7] & 0xf0)) == 4;
    if (!headered || !valid) {
        const uint8_t k_ines[ROM_HEADER_SIZE] = { 'N', 'E', 'S', 0x1a, 0x10, chr16k, 0x42 };
        memcpy(buf, k_ines, ROM_HEADER_SIZE);
    }
    *image = buf;
    *payload = pay;
    return 1;
}

int rom_read_image(const char *path, uint8_t **image, char *err, size_t err_len) {
    size_t pay;
    if (!read_image(path, image, &pay, err, err_len)) return 0;
    if (pay != ROM_PAYLOAD) {
        free(*image);
        snprintf(err, err_len, "%s is a MOTHER (Japan) ROM; mods are made from EarthBound Beginnings.", path);
        return 0;
    }
    return 1;
}

int rom_load(const char *path, char *err, size_t err_len) {
    uint8_t *buf;
    size_t pay;
    if (!read_image(path, &buf, &pay, err, err_len)) return 0;
    const uint32_t h = fnv1a(buf + ROM_HEADER_SIZE, pay);
    const int us = h == US_PAYLOAD_FNV || h == ZERO_FIXED_PAYLOAD_FNV;
    const int jp = h == JP_PAYLOAD_FNV || h == JP_VC_PAYLOAD_FNV;
    if (!us && !jp) {
        free(buf);
        snprintf(err, err_len, "%s is not EarthBound Beginnings (US) or MOTHER (Japan).", path);
        return 0;
    }
    rom_free();
    g_sym = jp ? g_sym_jp : g_sym_us;
    g_rom.region = jp ? ROM_REGION_JP : ROM_REGION_US;
    g_rom.file = buf;
    g_rom.file_size = ROM_HEADER_SIZE + pay;
    g_rom.prg = buf + ROM_HEADER_SIZE;
    g_rom.chr = buf + ROM_HEADER_SIZE + ROM_PRG_SIZE;
    return 1;
}

void rom_free(void) {
    free(g_rom.file);
    memset(&g_rom, 0, sizeof(g_rom));
}
