/* BPS patches (beat format), applied in memory. */
#include "mods/bps.h"
#include <stdlib.h>
#include <string.h>

uint32_t crc32_buf(const uint8_t *p, size_t n) {
    static uint32_t table[256];
    if (!table[1]) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
    }
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++) c = table[(c ^ p[i]) & 0xff] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* Variable-length number; returns 0 past the end of the patch. */
static int vnum(const uint8_t *p, size_t end, size_t *i, uint64_t *out) {
    uint64_t d = 0, s = 1;
    for (;;) {
        if (*i >= end) return 0;
        const uint8_t x = p[(*i)++];
        d += (uint64_t)(x & 0x7f) * s;
        if (x & 0x80) { *out = d; return 1; }
        s <<= 7;
        d += s;
    }
}

const char *bps_apply(const uint8_t *src, size_t src_size, const uint8_t *patch, size_t patch_size,
                      uint8_t **out, size_t *out_size) {
    *out = NULL;
    if (patch_size < 16 || memcmp(patch, "BPS1", 4) != 0) return "not a BPS patch";
    const size_t end = patch_size - 12;
    if (crc32_buf(patch, patch_size - 4) != rd32(patch + patch_size - 4)) return "patch file is damaged";
    if (crc32_buf(src, src_size) != rd32(patch + end)) return "patch is for a different ROM";
    size_t i = 4;
    uint64_t ssz, tsz, msz;
    if (!vnum(patch, end, &i, &ssz) || !vnum(patch, end, &i, &tsz) || !vnum(patch, end, &i, &msz))
        return "bad patch header";
    if (ssz != src_size || tsz > 64u * 1024 * 1024 || msz > end - i) return "bad patch header";
    i += (size_t)msz;
    uint8_t *t = calloc(1, (size_t)tsz ? (size_t)tsz : 1);
    if (!t) return "out of memory";
    size_t op = 0;
    int64_t sr = 0, tr = 0;
    while (i < end) {
        uint64_t d, o;
        if (!vnum(patch, end, &i, &d)) goto bad;
        const unsigned act = (unsigned)(d & 3);
        const size_t len = (size_t)(d >> 2) + 1;
        if (op + len > tsz) goto bad;
        switch (act) {
        case 0: /* SourceRead */
            if (op + len > src_size) goto bad;
            memcpy(t + op, src + op, len);
            break;
        case 1: /* TargetRead */
            if (i + len > end) goto bad;
            memcpy(t + op, patch + i, len);
            i += len;
            break;
        case 2: /* SourceCopy */
            if (!vnum(patch, end, &i, &o)) goto bad;
            sr += (o & 1) ? -(int64_t)(o >> 1) : (int64_t)(o >> 1);
            if (sr < 0 || (uint64_t)sr + len > src_size) goto bad;
            memcpy(t + op, src + sr, len);
            sr += (int64_t)len;
            break;
        default: /* TargetCopy (may overlap: byte by byte) */
            if (!vnum(patch, end, &i, &o)) goto bad;
            tr += (o & 1) ? -(int64_t)(o >> 1) : (int64_t)(o >> 1);
            if (tr < 0 || (uint64_t)tr + len > op + len) goto bad;
            for (size_t k = 0; k < len; k++) t[op + k] = t[tr++];
            break;
        }
        op += len;
    }
    if (op != tsz || crc32_buf(t, (size_t)tsz) != rd32(patch + end + 4)) goto bad;
    *out = t;
    *out_size = (size_t)tsz;
    return NULL;
bad:
    free(t);
    return "patch could not be applied";
}

/* IPS: records of a 3-byte offset, a 2-byte size and the bytes (size 0:
 * a 2-byte count and one byte repeated), ended by "EOF". The image keeps
 * its size; a record past its end fails (the port's ROM can't grow). */
const char *ips_apply(uint8_t *img, size_t size, const uint8_t *patch, size_t patch_size) {
    if (patch_size < 8 || memcmp(patch, "PATCH", 5) != 0) return "not an IPS patch";
    size_t i = 5;
    for (;;) {
        if (i + 3 > patch_size) return "patch file is damaged";
        if (memcmp(patch + i, "EOF", 3) == 0) return NULL; /* a truncation after it is ignored */
        const size_t off = (size_t)patch[i] << 16 | (size_t)patch[i + 1] << 8 | patch[i + 2];
        if (i + 5 > patch_size) return "patch file is damaged";
        size_t n = (size_t)patch[i + 3] << 8 | patch[i + 4];
        i += 5;
        if (n) {
            if (i + n > patch_size) return "patch file is damaged";
            if (off + n > size) return "patch makes the ROM bigger";
            memcpy(img + off, patch + i, n);
            i += n;
        } else {
            if (i + 3 > patch_size) return "patch file is damaged";
            n = (size_t)patch[i] << 8 | patch[i + 1];
            if (off + n > size) return "patch makes the ROM bigger";
            memset(img + off, patch[i + 2], n);
            i += 3;
        }
    }
}

typedef struct { uint8_t *p; size_t n, cap; } Buf;
static int put(Buf *b, uint8_t v) {
    if (b->n == b->cap) {
        const size_t cap = b->cap ? b->cap * 2 : 4096;
        uint8_t *p = realloc(b->p, cap);
        if (!p) return 0;
        b->p = p;
        b->cap = cap;
    }
    b->p[b->n++] = v;
    return 1;
}
static int put_num(Buf *b, uint64_t d) {
    for (;;) {
        const uint8_t x = d & 0x7f;
        d >>= 7;
        if (!d) return put(b, 0x80 | x);
        if (!put(b, x)) return 0;
        d--;
    }
}
static int put32(Buf *b, uint32_t v) {
    return put(b, (uint8_t)v) && put(b, (uint8_t)(v >> 8)) && put(b, (uint8_t)(v >> 16)) && put(b, (uint8_t)(v >> 24));
}

/* BPS from two images of one size: SourceRead where they agree, else
 * TargetRead. A changed run ends at 8 equal bytes, so small gaps between
 * changes are not split into many actions. */
const char *bps_create(const uint8_t *src, const uint8_t *tgt, size_t size, uint8_t **out, size_t *out_size) {
    Buf b = { 0 };
    int ok = put(&b, 'B') && put(&b, 'P') && put(&b, 'S') && put(&b, '1') &&
             put_num(&b, size) && put_num(&b, size) && put_num(&b, 0);
    size_t i = 0;
    while (ok && i < size) {
        size_t j = i;
        if (src[i] == tgt[i]) {
            while (j < size && src[j] == tgt[j]) j++;
            ok = put_num(&b, ((uint64_t)(j - i - 1) << 2) | 0);
        } else {
            for (;;) {
                while (j < size && src[j] != tgt[j]) j++;
                size_t k = j;
                while (k < size && k < j + 8 && src[k] == tgt[k]) k++;
                if (k == size || k == j + 8) break;
                j = k;
            }
            ok = put_num(&b, ((uint64_t)(j - i - 1) << 2) | 1);
            for (size_t k = i; ok && k < j; k++) ok = put(&b, tgt[k]);
        }
        i = j;
    }
    ok = ok && put32(&b, crc32_buf(src, size)) && put32(&b, crc32_buf(tgt, size));
    ok = ok && put32(&b, crc32_buf(b.p, b.n));
    if (!ok) { free(b.p); return "out of memory"; }
    *out = b.p;
    *out_size = b.n;
    return NULL;
}

/* IPS from two images of one size, the header (16 bytes) left out. Like
 * bps_create, a record runs on over gaps of fewer than 8 equal bytes, and
 * a record is at most 65535 bytes. IPS has no room for an offset past
 * 16 MB or one spelling "EOF" ($454F46): a record starting there begins a
 * byte earlier. */
const char *ips_create(const uint8_t *src, const uint8_t *tgt, size_t size, uint8_t **out, size_t *out_size) {
    if (size > 0xffffff) return "the ROM is too big for an IPS patch";
    Buf b = { 0 };
    int ok = put(&b, 'P') && put(&b, 'A') && put(&b, 'T') && put(&b, 'C') && put(&b, 'H');
    size_t i = 16;
    while (ok && i < size) {
        if (src[i] == tgt[i]) { i++; continue; }
        if (i == 0x454f46) i--;
        size_t j = i;
        for (;;) {
            while (j < size && j - i < 0xffff && src[j] != tgt[j]) j++;
            size_t k = j;
            while (k < size && k < j + 8 && src[k] == tgt[k]) k++;
            if (k == size || k == j + 8 || j - i >= 0xffff || k - i > 0xffff) break;
            j = k;
        }
        const size_t n = j - i;
        ok = put(&b, (uint8_t)(i >> 16)) && put(&b, (uint8_t)(i >> 8)) && put(&b, (uint8_t)i) &&
             put(&b, (uint8_t)(n >> 8)) && put(&b, (uint8_t)n);
        for (size_t k = i; ok && k < j; k++) ok = put(&b, tgt[k]);
        i = j;
    }
    ok = ok && put(&b, 'E') && put(&b, 'O') && put(&b, 'F');
    if (!ok) { free(b.p); return "out of memory"; }
    *out = b.p;
    *out_size = b.n;
    return NULL;
}
