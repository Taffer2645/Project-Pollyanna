#pragma once
#include <stddef.h>
#include <stdint.h>

uint32_t crc32_buf(const uint8_t *p, size_t n);

/* Applies a BPS patch to src. On success returns NULL and sets *out (malloc'd)
 * and *out_size; otherwise returns a short reason. Checks all three CRCs. */
const char *bps_apply(const uint8_t *src, size_t src_size, const uint8_t *patch, size_t patch_size,
                      uint8_t **out, size_t *out_size);
/* Applies an IPS patch to img in place (it can't change the size). */
const char *ips_apply(uint8_t *img, size_t size, const uint8_t *patch, size_t patch_size);
/* A BPS patch turning src into tgt (both size bytes); *out is malloc'd. */
const char *bps_create(const uint8_t *src, const uint8_t *tgt, size_t size, uint8_t **out, size_t *out_size);
/* An IPS patch turning src's data into tgt's (both size bytes, the
 * 16-byte header left alone); *out is malloc'd. No checksum: it applies
 * to any ROM of the size. */
const char *ips_create(const uint8_t *src, const uint8_t *tgt, size_t size, uint8_t **out, size_t *out_size);
