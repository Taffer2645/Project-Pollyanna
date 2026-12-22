#pragma once
#include <stdint.h>

/* Boot, title and file select (title.c). */
void boot_from_reset(void);
void BankswitchCHRFromTable(uint16_t addr);
/* B30_0e08: $800 bytes of CHR page `page` (via $1800) into WRAM at dst. */
void B30_0e08(uint16_t dst, uint8_t page);
void LoadNamingScreen2(void);
