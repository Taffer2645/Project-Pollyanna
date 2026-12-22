/* The field main loop (constant.asm PostInit .. B30_0c2b), the walking
 * step (title.asm DoWalkingStep) and save loading (overworld.asm
 * B19_1e88 / Game_Begin). */
#include "game/port.h"
#include "mods/scripting.h"
#include "game/visible_enemies.h"
#include "platform/config.h"
#include "game/run.h"
#include "game/autosave.h"
#include "mods/mods.h"
#include "game/field.h"
#include "game/ui_layer.h"
#include "game/text.h"
#include "game/tap_walk.h"
#include "game/title.h"
#include "game/sounds.h"
#include "game/overworld.h"
#include "game/battle.h"
#include "audio/music.h"
#include <stdio.h>
#include <stdlib.h>
#include <setjmp.h>
#include "game/menu.h"


/* ------------------------------------------------------------------ */

static uint8_t GetButtonMode(uint8_t a) {
    const uint8_t y = fixed_rd((uint16_t)(CPU_GetButtonMode_ButtonPriorityTable + ((a >> 4) & 7)));
    return W(preferences + y);
}

static void BANKSET_H13(void) { BANK_SWAP(0x13, BANK_PRGA000); }
static void BANKSET_H14(void) { BANK_SWAP(0x14, BANK_PRG8000); }

/* RepelRing_Effect (US, bank $19): while the Repel Ring has charges, a
 * battle weaker than Ninten's level is cancelled and uses one up. */
int repel_ring_spend(uint8_t group) {
    if (!W(repel_counter)) return 0;
    const uint8_t d = prg8(BANK_Repel_BattleDifficultyTable, (unsigned)(CPU_Repel_BattleDifficultyTable + group));
    const uint8_t lvl = prg8(BANK_Repel_LevelTable, (unsigned)(CPU_Repel_LevelTable + d));
    if (lvl >= W(Ninten_Data + 0x10)) return 0; /* party_info::level */
    W(repel_counter)--;
    if (getenv("M1_DEBUG"))
        fprintf(stderr, "[repel] group %02X repelled, %d left\n", group, W(repel_counter));
    return 1;
}
static void repel_ring_breaks(void) {
    /* UNK_73 = UMSG::REPEL_RING_BREAK (big endian) */
    Z(text_id) = (uint8_t)(1745 >> 8);
    Z(tilepack_ptr) = (uint8_t)1745;
    O_PrintText();
    OINST_END();
    CLEAR_TEXTBOXES_ROUTINE();
    BANKSET_H14();
}
static void RepelRing_Effect(void) {
    if (!repel_ring_spend(Z(enemy_group))) return;
    Z(enemy_group) = 0;
    if (!W(repel_counter)) repel_ring_breaks();
}

/* OnStepEffect: cold/poison damage per step. */
static void OnStepEffect(void) {
    for (uint8_t x = 0; x < 4; x++) {
        const uint8_t id = g_wram[CPU_party_members - 0x6000 + x];
        if (!id) continue;
        const uint16_t p = (uint16_t)(RAM_save_file_current + (id & 7) * 0x40);
        ZW_SET(UNK_60, p);
        const uint8_t st = cpu_read((uint16_t)(p + 1));
        if (!(st & 1) && !(st & 2)) continue;
        Z(UNK_64) = 7;
        if ((uint8_t)((x + Z(step_count)) & 7)) continue;
        const uint16_t hp = cpu_read16((uint16_t)(p + 0x14));
        if (hp >= 1 && hp - 1 != 0) {
            cpu_write((uint16_t)(p + 0x14), (uint8_t)(hp - 1));
            cpu_write((uint16_t)(p + 0x15), (uint8_t)((hp - 1) >> 8));
        }
        BackupAndFillPalette(0x16);
        RestoreAndUpdatePalette();
    }
}

void DoWalkingStep(void) {
    if (Z(enemy_group) | Z(fade_flag) | Z(is_scripted) | Z(autowalk_direction) |
        Z(is_tank) | Z1(UNK_24))
        return;
    if (Z(UNK_A0) & 0x80) return;
    OnStepEffect();
    /* Debug: M1_BATTLE=<group> starts that battle on the first step (or
     * after M1_BATTLE_STEPS steps); M1_NOENC turns random battles off. */
    static int forced, steps;
    if (!forced && getenv("M1_BATTLE") &&
        ++steps > (getenv("M1_BATTLE_STEPS") ? atoi(getenv("M1_BATTLE_STEPS")) : 0)) {
        forced = 1;
        Z(enemy_group) = (uint8_t)strtol(getenv("M1_BATTLE"), 0, 16);
        g_battle_random = 1;
        return;
    }
    /* Debug: M1_CUTSCENE=1 (Live House) / 2 (tombstone, on the first
     * object after the party) plays on the first step. */
    static int cut;
    if (!cut && getenv("M1_CUTSCENE")) {
        cut = 1;
        void OINST_DoLiveHouse_impl(void);
        void OINST_DoTombstone_impl(void);
        if (atoi(getenv("M1_CUTSCENE")) == 1) OINST_DoLiveHouse_impl();
        else { ZW_SET(object_pointer, RAM_object_memory + 0x80); OINST_DoTombstone_impl(); }
    }
    /* Debug: M1_MELODY=<hex frames> plays the melody scene, M1_MAP=1 opens
     * the town map (outdoors), on the first step. */
    /* M1_SCENE=n plays overworld transition n (2-7) there. */
    static int mel, map, scene;
    if (!scene && getenv("M1_SCENE")) {
        scene = 1;
        Z(fade_type) = (uint8_t)atoi(getenv("M1_SCENE"));
        void OverworldTransitionIntepreter(void);
        OverworldTransitionIntepreter();
    }
    if (!mel && getenv("M1_MELODY")) { mel = 1; MelodyScene((uint8_t)strtol(getenv("M1_MELODY"), 0, 16)); }
    if (!map && getenv("M1_MAP")) { map = 1; int OpenMapEffect(void); OpenMapEffect(); }
    static int sweep;
    if (!sweep && getenv("M1_TEXTSWEEP")) { sweep = 1; void text_sweep(void); text_sweep(); }
    static int objrun;
    if (!objrun && getenv("M1_OBJRUN")) { objrun = 1; void obj_run(void); obj_run(); }
    static int bsweep;
    if (!bsweep && getenv("M1_BATTLESWEEP")) { bsweep = 1; void battle_text_sweep(void); battle_text_sweep(); }
    /* Debug: M1_ENDING=1 plays Giegue's outro and the credits. */
    if (getenv("M1_ENDING")) { void GiegueOutro(void); GiegueOutro(); }
    /* Debug: M1_TELEPORT=n (0-7) PSI-teleports to destination n. */
    static int tele;
    if (!tele && getenv("M1_TELEPORT")) {
        tele = 1;
        void PSITELEPORT_START(void);
        g_ram[ZP_curr_item_id] = (uint8_t)(0x80 + atoi(getenv("M1_TELEPORT")));
        PSITELEPORT_START();
    }
    if (getenv("M1_NOENC")) return;
    /* Easy Ring (MOTHER Restored, as the port balances it): no random
     * battle for a few steps after one, a moment to walk away. */
    static uint8_t s_grace;
    if (s_grace && restored_easyring_equipped()) {
        s_grace--;
        Z(enemy_group) = 0;
        return;
    }

    /* Bank $14 is mapped at $8000 (BANKSET_H14). */
    uint8_t a = cpu_read((uint16_t)(CPU_AREA_ENCOUNTER_LIST + Z(map_area)));
    for (;;) {
        if (!a) { Z(UNK_24) = 0; Z(enemy_group) = 0; return; }
        if (a & 7) break;
        a = GetMetaSaveA((uint8_t)(a >> 3));
    }
    const uint8_t y = a;
    uint8_t f = (uint8_t)((a & 7) + Z(UNK_24));
    if (f >= 9) f = 8;
    uint8_t chance = restored_encounter_threshold(f, cpu_read((uint16_t)(CPU_AREA_FREQ_TABLE - 1 + f)));
    /* Settings > Gameplay > Encounters: the area's chance scaled (the
     * roll is still made, so the random number moves as usual). */
    if (g_config.encounter_rate != 100) {
        const unsigned v = (unsigned)chance * (unsigned)g_config.encounter_rate / 100u;
        chance = (uint8_t)(v > 0xff ? 0xff : v);
    }
    if (RNG_BYTE() >= chance) {
        Z(enemy_group) = 0;
        return;
    }
    uint8_t c = (uint8_t)(Z(UNK_24) + 1);
    if (c >= 3) c = 2;
    Z(UNK_24) = c;
    const uint16_t set = (uint16_t)(CPU_SPAWN_SETS + (y & 0xf8) * 2);
    ZW_SET(UNK_68, set);
    uint8_t battle;
    do { battle = cpu_read((uint16_t)(set + (RNG_BYTE() >> 4))); } while (!battle);
    Z(enemy_group) = battle;
    g_battle_random = 1;
    /* Visible enemies (port option): the battles are on the map instead,
     * and the Repel Ring works on the enemies there. */
    if (visible_enemies_on()) Z(enemy_group) = 0;
    else RepelRing_Effect();
    /* Mod scripts may cancel or change the battle (scripting.h). */
    if (Z(enemy_group)) Z(enemy_group) = scripting_encounter(Z(enemy_group));
    if (!Z(enemy_group)) g_battle_random = 0;
    else s_grace = (uint8_t)restored_easyring_safe_steps();
}

/* B30_0c2b: run the step animation, streaming the map ring. */
static void B30_0c2b(void) {
    if (Z(UNK_1F) < 7) {
        Z(new_animation_timer) = 0x10;
        B30_105e();
        B30_10b1();
        while (Z(new_animation_timer)) sched_wait_frame();
        while (Z(current_animation_timer) >= 9) sched_wait_frame();
        Z(oam_and_300_clear_flag) = (uint8_t)((Z(oam_and_300_clear_flag) >> 1) | 0x80);
        B31_0065();
        Z(oam_and_300_clear_flag) = (uint8_t)(Z(oam_and_300_clear_flag) << 1);
        const uint8_t x = B30_1232();
        g_ram[RAM_nmi_queue + x] = 0;
        Z(nmi_data_offset) = 0;
        Z(new_animation_timer) = 0x80;
    } else {
        B30_105e();
        B30_10b1();
        const uint8_t x = B30_1232();
        g_ram[RAM_nmi_queue + x] = 0;
        Z(nmi_data_offset) = 0;
        Z(new_animation_timer) = 0x10;
        if (Z(UNK_1F) < 0x0f) {
            while (Z(new_animation_timer)) sched_wait_frame();
            Z(oam_and_300_clear_flag) = (uint8_t)((Z(oam_and_300_clear_flag) >> 1) | 0x80);
            B31_0065();
            Z(oam_and_300_clear_flag) = (uint8_t)(Z(oam_and_300_clear_flag) << 1);
        }
    }
    if (Z(UNK_A0) & 1) {
        const uint8_t x = B30_121c();
        g_ram[RAM_nmi_queue + x] = 0;
        Z(nmi_data_offset) = 0;
        Z(new_animation_timer) = 0x80;
    }
    if (!(Z(UNK_A0) & 0x80)) Z(step_count)++;
}

/* B30_0b76 as a jump target: PSI Teleport drops its callers' frames
 * (pla x4) and ends with jmp B30_0b76. */
static jmp_buf s_b0b76;

/* Mods' "area" event after a lost battle: GAME_OVER's doors (B30_196b)
 * lead to the "Continue?" scene, whose own door to the save point has the
 * event as any door does; but for the Blue Robo's, right to an area. */
static int lost_to_area(void) { return g_ram[BZ_ENDTYPE] == ENDTYPE_BLUEROBO_SLIP; }

/* The field loop from B30_0b57. Never returns. */
void field_loop(void) {
    enum { T_B0B57, T_B0B5D, T_B0B70, T_B0B76 };
    volatile int at = T_B0B57;
    volatile int entered = 0, new_area = 0; /* new_area: tell the mods once it's loaded */
    if (setjmp(s_b0b76)) at = T_B0B76;
    for (;;) {
        switch (at) {
        case T_B0B57:
            BANKSET_H13();
            OverworldTransitionIntepreter();
            if (entered) autosave_note_event(); /* a new area (not the boot) */
            entered = new_area = 1;
            scripting_leave_area();
            visible_enemies_area();
            /* fallthrough */
        case T_B0B5D:
            SetupPartyUi();
            GetScreenMapData();
            /* Mods hear of it here: this is what sets map_area. */
            if (new_area) scripting_area();
            new_area = 0;
            Z(UNK_24) = 0;
            Z(UNK_d) = (uint8_t)((W(ypos_direction) & 0x0f) ^ 0x84);
            /* fallthrough */
        case T_B0B70:
            ClearSprites();
            STORE_COORDINATES();
            /* fallthrough */
        case T_B0B76:
            break;
        }
        at = T_B0B76;

        B30_1e99();
        B31_0ef0();
        /* Running is the US release's (Setup's Run button): not in MOTHER. */
        if (!Z1(UNK_24) && (!VER_JP || g_config.run_jp)) {
            /* MOTHER (Japan) has no running (Settings adds it): Select or
             * Start, which its field does not use. */
            const uint8_t a = Z(pad1_hold) & (VER_JP ? 0x30 : 0x70); /* B | SELECT | START */
            int run = VER_JP ? a != 0 : (a && (GetButtonMode(a) & 8)) ? 1 : 0;
            /* Run button: Toggle (port option): each press of the Run
             * button since the last pass flips running on or off. */
            static int s_run_on;
            const uint8_t p = g_run_presses;
            g_run_presses = 0;
            if (g_config.run_toggle) {
                if (VER_JP ? (p & 0x30) != 0 : p && (GetButtonMode(p) & 8)) s_run_on = !s_run_on;
                run = s_run_on;
            } else {
                s_run_on = 0;
            }
            Z(UNK_1F) = (uint8_t)run;
            run_begin_pass();
        }
        PpuSync();
        if (Z(fade_flag)) { at = T_B0B57; continue; }

        B30_1d01();
        B30_1fda();
        B30_0c2b();
        scripting_pause();
        visible_enemies_pause();

        battle_instant_show(); /* an instant win's box, the map back */
        int normal = 1, free_walk = 0;
        g_walk_ready = 0; /* (menus and talk opened below run with it off) */
        if (Z(is_scripted)) {
            BANKSET_H13();
            if (!B19_01c6()) normal = 0;
        }
        /* Visible enemies: the Repel Ring sent some away and broke. */
        if (normal && !(Z(autowalk_direction) | Z(is_tank) | Z(is_scripted) | Z(fade_flag)) &&
            visible_enemies_take_repel_break()) {
            BANKSET_H14();
            repel_ring_breaks();
            Z(pad1_forced) = 0;
        }
        /* Visible enemies: a touch starts its battle this step, before any
         * button (a menu opened now would put it off). */
        if (normal && !(Z(autowalk_direction) | Z(is_tank) | Z(is_scripted) | Z(fade_flag)) &&
            visible_enemies_take_battle()) {
            Z(pad1_forced) = 0;
            normal = 0;
        }
        if (normal) {
            BANKSET_H13();
            const uint8_t y = Z(pad1_forced);
            Z(pad1_forced) = 0;
            if (!(Z(autowalk_direction) | Z(is_tank) | Z(is_scripted) | Z(fade_flag))) {
                /* VER_JP: A and B only (B opens the status screen). */
                const uint8_t a = y & (VER_JP ? 0xc0 : 0xf0);
                if (TakeTalkRequest()) {
                    TalkButton();
                } else if (TakeGoodsRequest()) {
                    GoodsFromSecondScreen();
                } else if (a & 0x80) {
                    B19_0178();
                } else if (a && VER_JP) {
                    OM_OPEN_FULLSTATS();
                } else if (a) {
                    const uint8_t m = GetButtonMode(a) & 0xa0;
                    if (m & 0x80) OM_OPEN_FULLSTATS();
                    else if (m) OpenMapWithButton();
                } else {
                    Idle_DadPhonecall();
                    free_walk = 1;
                    g_walk_ready = 1;
                }
                BANKSET_H14();
                DoWalkingStep();
            }
        }

        scripting_step(free_walk && !(Z(autowalk_direction) | Z(is_tank) | Z(is_scripted) | Z(fade_flag)));
        visible_enemies_step(free_walk && !(Z(autowalk_direction) | Z(is_tank) | Z(is_scripted) | Z(fade_flag)));

        /* B30_0beb: a battle this step */
        if (Z(enemy_group)) {
            const uint8_t group = Z(enemy_group);
            scripting_battle_start(group);
            if (Z(enemy_group) == (uint8_t)((CPU_BATTLE_A2 - CPU_BATTLES_START) / 10)) {
                /* @giegue_battle: the cliff, the battle, then the ending
                 * (which never returns). */
                void GiegueIntro(void);
                void GiegueOutro(void);
                GiegueIntro();
                if (ENTERBATTLE()) { scripting_battle_end(group, 1); visible_enemies_battle_end(1); new_area = lost_to_area(); at = T_B0B5D; continue; }
                scripting_battle_end(group, 0); visible_enemies_battle_end(0);
                GiegueOutro();
            }
            PpuSync();
            const uint8_t music = g_ram[RAM_current_music];
            if (ENTERBATTLE()) { scripting_battle_end(group, 1); visible_enemies_battle_end(1); new_area = lost_to_area(); at = T_B0B5D; continue; }
            scripting_battle_end(group, 0); visible_enemies_battle_end(0);
            PlayMusic(music);
            autosave_note_event();
            if (Z(is_scripted)) {
                BANKSET_H13();
                B19_0b53();
                if (Z(fade_flag)) { new_area = 1; at = T_B0B5D; continue; }
            }
            at = T_B0B70;
        }
        /* (An instant win's rewards come on the next pass: saved after.) */
        autosave_field_tick(free_walk && !Z(enemy_group) && !battle_instant_pending() &&
                            !(Z(autowalk_direction) | Z(is_tank) | Z(is_scripted) | Z(fade_flag)));
    }
}

/* ------------------------------------------------------------------ */
/* Boot                                                                */

/* B19_1ebb / B19_1eca: UNK_68 = save slot address, UNK_64 = $7400. */
static void B19_1ebb(uint8_t slot) {
    slot &= 7;
    Z1(UNK_68) = (uint8_t)(slot * 3 + 0x77);
    Z(UNK_68) = 0;
    ZW_SET(UNK_64, CPU_starting_sram);
}

/* B19_1e88: copy slot to save_file_current. */
static void B19_1e88(uint8_t slot) {
    B19_1ebb(slot);
    const uint16_t src = ZW(UNK_68);
    for (int i = 0; i < 0x300; i++)
        cpu_write((uint16_t)(CPU_starting_sram + i), cpu_read((uint16_t)(src + i)));
}

/* MemoryInit / MusicInit, the parts that matter here. */
void reset_init(void) {
    for (int i = 0; i < 0x100; i++) g_ram[i] = 0;
    ClearOam(0);
    Z(ram_PPUCTRL) = 8;
    Z(bankswitch_flags) = 0x80;
    Z(ram_PPUMASK) = 0x18;
    if (!VER_JP) Z(music_bank) = 0x1c; /* MusicInit: .ifndef VER_JP */
    for (int i = 0; i < 0x100; i++) g_ram[0x700 + i] = 0;
    /* MusicInit: BankswitchMusic, then the driver's init. */
    BANK_SWAP(VER_JP ? BANK_Music_Tick : Z(music_bank), BANK_PRG8000);
    BANK_SWAP(0x1d, BANK_PRGA000);
    Music_Init();
    BANK_SWAP(0x13, BANK_PRGA000);
    /* CHR banks the title and file select leave set: party sprites ($60)
     * and the window/text tiles ($7E/$7F). */
    BANK_SWAP(0x60, BANK_CHR0000);
    BANK_SWAP(0x7e, BANK_CHR1800);
    BANK_SWAP(0x7f, BANK_CHR1C00);
}

/* Debug boot: continue from a save slot (as the title screen's Continue
 * does), straight into the field. */
void field_boot_from_save(int slot) {
    reset_init();
    /* The file select passes the 0-based menu index. */
    const uint8_t index = (uint8_t)(slot - 1);
    B19_1e88(index);
    W(save_slot) = (uint8_t)(0xb0 | index);
    /* The file select loads this (MOTHER, Japan: the status names and other
     * text the game reads from save RAM at $6C00). */
    LoadNamingScreen2();
    /* Debug: M1_WARP=x,y (hex world units) starts somewhere else. */
    if (getenv("M1_WARP")) {
        unsigned x = 0, y = 0;
        if (sscanf(getenv("M1_WARP"), "%x,%x", &x, &y) == 2) {
            /* Low bits (music, direction) kept from the save unless given. */
            const int full = (x & 0x3f) || (y & 0x3f);
            W(xpos_music) = (uint8_t)(full ? x : ((x & 0xc0) | (W(xpos_music) & 0x3f)));
            W(xpos_music + 1) = (uint8_t)(x >> 8);
            W(ypos_direction) = (uint8_t)(full ? y : ((y & 0xc0) | (W(ypos_direction) & 0x3f)));
            W(ypos_direction + 1) = (uint8_t)(y >> 8);
        }
    }
    message_speed_apply(); /* as the title screen's Continue */
    /* Debug: M1_MSG_SPEED=0..4 (Setup's message speed, slowest first). */
    if (getenv("M1_MSG_SPEED")) {
        void setup_choice_set(int row, int i);
        setup_choice_set(3, atoi(getenv("M1_MSG_SPEED")));
    }
    Z(fade_type) = 0;
    field_loop();
}

/* ------------------------------------------------------------------ */
/* PSI Teleport (constant.asm PSITELEPORT_START .. B30_0daf)           */

void REMOVE_PARTY_MEMBER(uint8_t id, int *carry);
void obj_do_teleport(uint8_t y);

/* B30_0daf (teleport stage x sets the walking speed) is in script.c. */

/* B30_0d8b: one step of the run-up (objects, party, sprites, scroll). */
static void B30_0d8b(uint8_t x) {
    B30_0daf(x);
    B30_1e99();
    PpuSync();
    B30_1d01();
    B30_1fda();
    B30_0c2b();
}

/* B30_0d9d: walk in the direction the player faces. */
static void B30_0d9d(void) {
    const uint8_t d = W(ypos_direction) & 0x0f;
    g_wram[RAM_object_memory - 0x6000 + 0x19] = d;
    Z(autowalk_direction) = (uint8_t)(d | 0x40);
}

/* B30_1a16: the party's "burnt" sprite after a crash. */
static void B30_1a16(void) {
    PpuSync();
    Refresh_SpriteObjects();
    for (uint8_t x = 0; x < 4; x++) {
        uint8_t id;
        if (GetXCharacter(x, &id)) break;
        B30_18ba(x);
        if (ind_rd(RAM_UNK_38, 1) & 0x80) continue;
        const uint8_t so = OBJ_RD(OBJM_OAM2);
        SPR_OBJ(so, 6) = (uint8_t)CPU_SPRITEDEF_TELEPORT_FRY;
        SPR_OBJ(so, 7) = (uint8_t)(CPU_SPRITEDEF_TELEPORT_FRY >> 8);
    }
    Z(new_animation_timer) = 1;
    PpuSync();
}

/* jmp B30_0b70 (after the callers' frames were dropped): sprites cleared,
 * the coordinates stored, then the field loop goes on. */
void jump_B30_0b70(void) {
    ClearSprites();
    STORE_COORDINATES();
    longjmp(s_b0b76, 1);
}

static void B30_0d79(uint8_t music) {
    Z(autowalk_direction) = 0;
    Z(pad1_forced) = 0;
    Z(UNK_f) = 0;
    B30_0daf(0);
    PlayMusic(music);
    longjmp(s_b0b76, 1);
}

void PSITELEPORT_START(void) {
    uint8_t music = g_ram[RAM_current_music];
    Z(UNK_f) = 0xff;
    PlayMusic(0xff);
    CLEAR_TEXTBOXES_ROUTINE();
    g_ram[RAM_soundqueue_pulseg1] = PulseG1_DimensionSlip;
    B30_0d9d();
    /* Run-up: speed up until stage $2D; steering allowed, a wall crashes. */
    uint8_t x = 5;
    do {
        B30_0d8b(x);
        if (Z(UNK_A0) & 0x80) {
            /* PSITELEPORT_Crash */
            PlayMusic(0xff);
            B30_1a16();
            g_ram[RAM_soundqueue_noise] = Noise_Bomb;
            Z(ram_PPUMASK) |= 1; /* greyscale */
            for (int i = 8; i; i--) DoHorizontalShake();
            Z(ram_PPUMASK) &= 0x1e;
            WAIT_CLOSE_MENU();
            B30_0d79(music);
        }
        const uint8_t a = fixed_rd((uint16_t)(CPU_Direction_By_Input + (Z(pad1_hold) & 0x0f)));
        if (!(a & 0x80)) {
            const uint8_t d = (uint8_t)(a | 0x40);
            if ((uint8_t)(d ^ Z(autowalk_direction)) != 4) Z(autowalk_direction) = d;
        }
        x = (uint8_t)(Z1(UNK_24) + 1);
    } while (x < 0x2d);
    PpuSync();
    for (uint8_t so = 4 * 8; so; so = (uint8_t)(so - 8)) {
        SPR_OBJ(so, 4) = (uint8_t)(SPR_OBJ(so, 4) << 1);
        SPR_OBJ(so, 5) = (uint8_t)(SPR_OBJ(so, 5) << 1);
    }
    for (int i = 10; i; i--) { B30_0c2b(); PpuSync(); }
    g_ram[RAM_soundqueue_triangle] = Triangle_Freeze;
    BackupAndFillPalette(0x22);
    /* The jump: destination from the chosen place's item data. */
    BANKSET_H13();
    GetItemDataPointer();     /* B19_1bd4 */
    obj_do_teleport(2);
    B19_0b41();
    TeleportParty();
    /* The destination's music replaces the saved one. */
    music = W(xpos_music) & 0x3f;
    W(xpos_music) &= 0xc0;
    REMOVE_PARTY_MEMBER(7, 0); /* REMOVE_NPCS_FROM_PARTY: Flying Man, EVE */
    REMOVE_PARTY_MEMBER(6, 0);
    WaitXFrames_Min1(20);
    scripting_leave_area();
    SetupPartyUi();
    GetScreenMapData();
    scripting_area();
    ClearSprites();
    STORE_COORDINATES();
    B30_0d9d();
    /* Slow down on arrival. */
    x = 0x2c;
    for (;;) {
        B30_0d8b(x);
        const uint8_t n = (uint8_t)(Z1(UNK_24) - 2);
        if (n & 0x80) break;
        x = n;
    }
    B30_0d79(music);
}
