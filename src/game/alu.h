#pragma once
/* 8-bit arithmetic with an explicit carry, for routines whose results
 * depend on the 6502's carry chains (text layout, number printing). */
#include <stdint.h>

static inline uint8_t adc8(uint8_t a, uint8_t b, int *c) {
    const unsigned r = (unsigned)a + b + (unsigned)(*c ? 1 : 0);
    *c = r > 0xff;
    return (uint8_t)r;
}
/* Also reports signed overflow (the V flag). */
static inline uint8_t adc8v(uint8_t a, uint8_t b, int *c, int *v) {
    const unsigned r = (unsigned)a + b + (unsigned)(*c ? 1 : 0);
    *v = (~(a ^ b) & (a ^ r) & 0x80) != 0;
    *c = r > 0xff;
    return (uint8_t)r;
}
static inline uint8_t sbc8(uint8_t a, uint8_t b, int *c) {
    const int r = (int)a - b - (*c ? 0 : 1);
    *c = r >= 0;
    return (uint8_t)r;
}
static inline uint8_t asl8(uint8_t a, int *c) { *c = (a >> 7) & 1; return (uint8_t)(a << 1); }
static inline uint8_t lsr8(uint8_t a, int *c) { *c = a & 1; return (uint8_t)(a >> 1); }
static inline uint8_t rol8(uint8_t a, int *c) {
    const int n = (a >> 7) & 1;
    a = (uint8_t)((a << 1) | (*c ? 1 : 0));
    *c = n;
    return a;
}
static inline uint8_t ror8(uint8_t a, int *c) {
    const int n = a & 1;
    a = (uint8_t)((a >> 1) | (*c ? 0x80 : 0));
    *c = n;
    return a;
}
/* CMP: carry = a >= b. */
static inline int cmp_c(uint8_t a, uint8_t b) { return a >= b; }
