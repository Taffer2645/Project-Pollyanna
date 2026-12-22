#pragma once
#include <stdint.h>

/* Text and windows (text.c). */
void AddTo_UNK_74(uint8_t a);
void CalculateNTAddr(void);
void AddTile(uint8_t a);
void B31_1161(void);
uint8_t TiledArea(void);
uint8_t ClearAreaOnScreen(void);
void AddSpacesOnScreen(void);
void GetTextData(void);
void GetTextRowPtr(void);
uint8_t DrawTilepack(void);
uint8_t DrawTilepackClear(void);
void WriteTilesIn74(void);
void AddTileViaNMI(uint8_t a);
void PRINT_STRING(void);
void B30_02b3(void);
void B30_0274(void);
void B30_026c(void);
void DrawCurrentWindow(uint16_t pack);
void DrawWindowJpDirect(uint16_t pack);
void CLEAR_TEXTBOXES_ROUTINE(void);
int message_has_money(void);
void GetPartyMemberPtr(uint8_t a);
void SetupPartyUi(void);
uint8_t B30_07af(uint8_t a);
void DELAY_PRINT_SCROLL(uint8_t x);
/* The rows a battle message's line takes in the map's dialogue (wrapped
 * when too wide; 1 otherwise). */
int text_battle_rows(void);
/* Debug (M1_TEXTCHECK): the message being printed, for its log. */
extern unsigned g_text_msg;
