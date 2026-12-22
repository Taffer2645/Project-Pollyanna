/* Running: Fixed (see run.h). */
#include "game/run.h"
#include "game/port.h"
#include "platform/config.h"
#include <string.h>

#define SLOTS 64

int g_run_fixed_active;
uint32_t g_run_slow_sprites;
static uint8_t s_half[SLOTS];

int run_slow_type(uint8_t type) {
    type &= 0x3f;
    return (type >= 0x11 && type <= 0x13) || (type >= 0x15 && type <= 0x17) || type == 0x22;
}

int run_npc_step(int slot) {
    if (slot < 0 || slot >= SLOTS) return 0;
    if (s_half[slot]) { s_half[slot] = 0; return 1; }
    s_half[slot] = 1;
    return 0;
}

void run_npc_clear(int slot) {
    if (slot >= 0 && slot < SLOTS) s_half[slot] = 0;
}

/* An NPC still halfway through a running step: still there, awake and
 * one that is slowed. One that went to sleep, was despawned or changed
 * mid-move would never finish it, and kept running on (it looked like
 * running switching itself on), so its mark is dropped. */
static int any_half(void) {
    int any = 0;
    for (int i = 0; i < SLOTS; i++) {
        if (!s_half[i]) continue;
        const uint8_t t = i < 44 ? g_wram[RAM_object_memory - 0x6000 + i * 32] : 0;
        if (!(t & 0x3f) || (t & 0x80) || !run_slow_type(t)) s_half[i] = 0;
        else any = 1;
    }
    return any;
}

uint8_t g_run_presses;

void run_begin_pass(void) {
    if (VER_JP ? g_config.run_jp != 2 : !g_config.run_fixed) {
        g_run_fixed_active = 0;
        memset(s_half, 0, sizeof(s_half));
        return;
    }
    /* Letting go mid-step runs one more step so the NPCs end on their
     * tiles; only one, whatever is still marked after it is dropped. */
    static int s_extra;
    int running = Z(UNK_1F) == 1;
    if (running) s_extra = 0;
    else if (!s_extra && any_half()) {
        Z(UNK_1F) = 1;
        running = 1;
        s_extra = 1;
    } else {
        s_extra = 0;
    }
    g_run_fixed_active = running;
    if (!running) memset(s_half, 0, sizeof(s_half));
}
