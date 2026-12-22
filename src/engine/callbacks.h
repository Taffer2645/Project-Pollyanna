#pragma once
#include <stdint.h>

/* The original jumps through addresses stored in data: RTS-trick jump
 * tables, post_nmi_callback, IRQ handler lists, object tick routines. The
 * port keeps those addresses (they live in RAM and ROM tables) and maps
 * each to the C function that ports it. Banked addresses are told apart by
 * the bank mapped at the time of the call, like the CPU would. */

typedef void (*Routine)(void);

/* Call the routine at a 6502 address (the target itself, not target-1). */
void call_routine(uint16_t addr);
/* Same, for RTS-trick table entries that store target-1. */
static inline void call_routine_rts(uint16_t addr_minus_1) { call_routine((uint16_t)(addr_minus_1 + 1)); }

/* Look up without calling; NULL if unported. */
Routine routine_at(uint16_t addr);
