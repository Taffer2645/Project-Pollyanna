#pragma once
#include <stdint.h>

/* Ported field routines (constant.asm, title.asm, overworld.asm). */

/* field_map.c */
extern uint8_t g_ws_extra_cells, g_ws_requested_cells;
uint8_t GetMetaSaveA(uint8_t a);
void GetCurrentSector(void);
void GetCurrentSectorPalette(void);
void SwapPatternTables(void);
void B30_155d(void);
void Draw_NewChunk(void);
void B30_111d(void);
void B30_10b1(void);
void B30_109e(void);
void B30_105e(void);
void GetScreenMapData(void);
void STORE_COORDINATES(void);
uint8_t B30_1232(void);
uint8_t B30_121c(void);

/* objects.c */
uint8_t RNG_BYTE(void);
void jump_B30_0b70(void);
void GAME_OVER_looper(uint8_t y);
void MelodyScene(uint8_t timer);
void BeginPartyObjectIteration(void);
void NextEntity(void);
uint8_t SetObjectBank(uint8_t area);
void B30_1e3e(void);
void B30_1e29(void);
void B30_1e4b(void);
void NextObjectPointer(void);
void SetObjectType(uint8_t a);
void InitializeObject(void);
void B30_1d72(void);
int B31_01d4(void);
int IsObjectNearPlayer(void);
void B31_059b(uint8_t a);
void B31_0552(void);
void B31_0567(void);
void B31_05bd(void);
void B31_05af(void);
int B31_03b4(void);
void B30_1ef9(void);
void B30_1fbf(void);
void GetObjectData(void);
int CheckObjectNoSpawn(void);
void obj_prep_teleport(uint8_t y);
void obj_do_teleport(uint8_t y);
void TickObject(uint8_t type);
uint8_t B31_0275(uint8_t *x);
uint8_t B31_0286(uint8_t a);
uint8_t GetPresentFlag(uint8_t *bit);
void B30_1e99(void);
void B30_1d01(void);
void B30_1fda(void);
/* Which object (index + 1, 0 = none) each SpriteObject slot shows:
 * written by B30_1fda with the sprite list, and moved along with the OAM
 * built from it until that OAM is shown (g_sprite_slot_obj), so the
 * renderer pairs the picture's sprites with the right objects when the
 * game repacks slots. */
extern uint8_t g_sprite_slot_obj_next[32], g_sprite_slot_obj[32];
/* Each slot's sprite position (9-bit screen x, y) in the shown OAM, and
 * whether it had one (smooth motion follows objects by it). */
extern int16_t g_sprite_slot_pos[32][2];
extern uint8_t g_sprite_slot_has_pos[32];
void B31_0065(void);

/* party.c */
void InitPartyObjects(void);
void SetPartyObjectSprite(uint8_t id);
void LoadPartyObjectData(void);
void LoadPartyObjectDataAndSprite(uint8_t id);
void B30_186c(uint8_t index);
void B30_1884(void);
void B30_18ba(uint8_t index);
void TeleportParty(void);
void B30_1840(void);

/* palette.c */
void BackupPalette(void);
void RestorePalette(void);
void UpdatePalette(void);
void B31_0eb5(uint8_t frames);
void RestoreAndUpdatePalette(void);
void DarkenPalette(void);
void FillPalette(uint8_t a);
void BackupAndFillPalette(uint8_t a);
void FillBackgroundColor(uint8_t a);
void B31_0e21(uint8_t a);
void B31_0e30(void);
void LoadPalette(uint16_t addr);
void B30_0e6d(void);  /* transitions.c: CHR $0000-$03FF into nametable $2000 */
void OT0_DefaultTransition(void);
void B31_0ddf(void);
void ResetScroll(void);
void SetScroll(uint8_t x, uint8_t y);
void DoHorizontalShake(void);
void B31_0ef0(void);
void Refresh_SpriteObjects(void);
void PlayMusic(uint8_t a);
void ChangeMusic(uint8_t a);

/* field_loop.c */
void field_boot_from_save(int slot);
void field_loop(void);   /* from B30_0b57; never returns */
void reset_init(void);   /* MemoryInit + MusicInit */
void OverworldTransitionIntepreter(void);
void DoWalkingStep(void);
