#pragma once
#include <stdint.h>

/* overworld.asm (bank $13): commands, dialogue, object scripts, menus. */

#define ZP_curr_player_id 0x28
#define ZP_curr_item_id   0x29
#define ZP_input_word     0x2A
#define ZP_printing_state 0x2C
#define ZP_tableentry     0x40

/* Dialogue */
void DisplayText(uint8_t x);
void O_PrintText(void);
/* Called when the player has closed a message's "more" arrow, before the
 * next text prints (instant win: the battle's numbers, put back). */
extern void (*g_text_after_break)(void);
/* 1: the text is a battle message (Battle_Text), which ends at [02]. */
extern int g_text_battle;
void O_TextInterpretString(uint8_t a);
void O_TextInterpretCurrent(void);
void DrawYesNoPrompt(void);
void B19_0dc1(void);
void T_DoBreak(uint16_t choicer);
void B19_1c0a(void);
void B19_1c28(void);
void EndText(void);
void DisplayTextAndFinishRoutine(uint8_t x);
void FinishedTextboxRoutine(void);

/* Scripts */
int OINST_END(void);
int B19_0b0f(void);
int B19_0b19(uint8_t y);
int B19_0b48(void);
int B19_0b53(void);
int B19_01c6(void);
void B19_0b41(void);
void GetObjectDataAndBank(void);

/* Objects */
uint8_t OBJECT_INTERACTION(void);
int B31_0266(void);
void B31_02a2(void);
void B31_02bf(uint8_t x);
void B31_02c2(uint8_t a);

/* Commands */
void B19_0178(void);
/* A mod script's message box (script.c). */
void ScriptMessage(const char *text);
/* Party catch-up (battle_fixed.c): raise a joining recruit's level. */
void RecruitCatchUp(uint8_t id);
/* The Talk button (commands.c). */
extern uint32_t g_talk_request;
int TakeTalkRequest(void);
void TalkButton(void);
enum { TB_CASH = 2, TB_PARTY = 4 };
int TalkButtonNeeds(int what);
void TalkButtonDebug(int on);
/* game_reset: a talk, a shop's list, port text left half-way. */
void commands_reset(void);
void port_text_reset(void);
/* The Repel Ring sends this enemy group away, for one of its charges
 * (field_loop.c RepelRing_Effect). */
int repel_ring_spend(uint8_t group);
void OM_OPEN_FULLSTATS(void);
void OpenMapWithButton(void);
void Idle_DadPhonecall(void);

/* Shared helpers */
int GetXCharacter(uint8_t x, uint8_t *id);
void LoadCurrPlayerPtr(void);
void GetItemDataOffset_InA(uint8_t a);
void GetItemDataPointer(void);
void LOAD_ITEM_PRICE(void);
void B19_1b6f(void);
void B19_1b8c(void);
int GetItemInventorySlot(uint8_t a, uint8_t *y);
int IsTargetInventoryFull(void);
void B30_0de4(uint8_t a);
void B30_0daf(uint8_t x);
void Game_Begin(void);

/* The second screen's Goods (commands.c): GoodsRequest asks for item
 * `item` of member `id` to be used (action 0 Use, 1 Eat, 2 Give, 3 Drop,
 * 4 Look) the next time the party could open the command window; a
 * request not taken within half a second is dropped. Allowed: the
 * actions' bits for that member and item. */
int GoodsActionsAllowed(uint8_t id, uint8_t item);
void GoodsRequest(uint8_t id, uint8_t item, uint8_t action);
int GoodsRequestPending(void);
/* Once per request: 1 it ran, 2 it could not (dropped, or no longer
 * possible); 0 nothing new. */
int GoodsRequestResult(void);
/* Field loop: 1 (once) when a request is to run now; then it calls
 * GoodsFromSecondScreen. */
int TakeGoodsRequest(void);
void GoodsFromSecondScreen(void);
