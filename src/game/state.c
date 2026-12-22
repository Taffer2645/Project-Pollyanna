#include "game/state.h"
#include "rom/rom.h"
#include <string.h>

uint8_t g_ram[0x800];
uint8_t g_wram[0x2000];

void state_new_game(void) {
    memset(g_ram, 0, sizeof(g_ram));
    memset(g_wram, 0, sizeof(g_wram));
    /* SAVEFILE segment: $200 bytes that become save_file_current. */
    memcpy(&g_wram[W_save_current - 0x6000], g_rom.file + ROM_starting_sram, 0x200);
}
