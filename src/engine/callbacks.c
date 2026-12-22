#include "engine/callbacks.h"
#include "engine/hw.h"
#include "engine/routines.h"
#include <stdio.h>

/* bank = -1 for the fixed bank ($C000-$FFFF) and RAM. */
/* addr points at the CPU_ address in g_sym, the loaded ROM's table. */
typedef struct RoutineEntry { int bank; const uint32_t *addr; Routine fn; const char *name; } RoutineEntry;

#define FIXED(sym, fn) { -1, &CPU_##sym, fn, #sym }
#define BANKED(bank, sym, fn) { bank, &CPU_##sym, fn, #sym }

static const RoutineEntry k_routines[] = {
#include "engine/routine_table.inc"
};

static int bank_for(uint16_t addr) {
    if (addr >= 0xc000 || addr < 0x8000) return -1;
    return g_hw.bank[addr < 0xa000 ? BANK_PRG8000 : BANK_PRGA000];
}

Routine routine_at(uint16_t addr) {
    const int bank = bank_for(addr);
    for (size_t i = 0; i < sizeof(k_routines) / sizeof(k_routines[0]); i++)
        if (*k_routines[i].addr == addr && (k_routines[i].bank == bank || k_routines[i].bank == -2))
            return k_routines[i].fn;
    return 0;
}

void call_routine(uint16_t addr) {
    Routine fn = routine_at(addr);
    if (fn) { fn(); return; }
    static uint16_t warned[64];
    static int nwarned;
    for (int i = 0; i < nwarned; i++) if (warned[i] == addr) return;
    if (nwarned < 64) warned[nwarned++] = addr;
    fprintf(stderr, "[port] unported routine $%04X (bank %d)\n", addr, bank_for(addr));
}
