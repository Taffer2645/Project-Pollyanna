/* The sound driver (music.asm, banks $1C/$1D): sound effect slots, the
 * music sequencer with its volume and pitch envelopes, and the DMC drums.
 * It runs once per NMI with the music banks mapped and writes the APU
 * registers, which audio/apu.c turns into sound. */
#include "audio/music.h"
#include "audio/apu.h"
#include "game/port.h"
#include "platform/config.h"
#include "gfx/options_menu.h"
#include "platform/input.h"
#include <stdio.h>

/* Driver RAM ($0780-$07FF) and zero page ($B0-$BF). */
#define CURRPTR(i)  g_ram[0x780 + (uint8_t)(i)]  /* currptr_pulse0 + channel*4 */
#define U786        g_ram[0x786]
#define CURRENT_MUSIC g_ram[0x78C]
#define U78A        g_ram[0x78A]
#define U78B        g_ram[0x78B]
#define ME_TRANSPOSE g_ram[0x790]
#define ME_NLOFS    g_ram[0x791]
#define ME_DATAPTR(i) g_ram[0x792 + (i)]
#define ME_ENV0(x)  g_ram[0x79A + (x)]
#define ME_ENV1(x)  g_ram[0x79D + (x)]
#define ME_PHRASE(i) g_ram[0x7A0 + (i)]
#define ME_PHRIDX(x) g_ram[0x7A8 + (x)]
#define MC_COUNTER(x) g_ram[0x7AC + (x)]
#define MC_LSOFS(x) g_ram[0x7B0 + (x)]
#define MC_NLC(x)   g_ram[0x7B4 + (x)]
#define MC_NEWNL(x) g_ram[0x7B8 + (x)]
#define MC_LOOP(x)  g_ram[0x7BC + (x)]
#define U7C0(x)     g_ram[0x7C0 + (x)]
#define U7C3(x)     g_ram[0x7C3 + (x)]
#define U7C7(x)     g_ram[0x7C7 + (x)]
#define U7C8(x)     g_ram[0x7C8 + (x)]
#define MUSIC_ID    g_ram[0x7CC]
#define U7CD(x)     g_ram[0x7CD + (x)]
#define U7D1(x)     g_ram[0x7D1 + (x)]
#define U7D5(x)     g_ram[0x7D5 + (x)]
#define U7D6        g_ram[0x7D6]
#define U7D9        g_ram[0x7D9]
#define U7DA(x)     g_ram[0x7DA + (x)]
#define U7DE        g_ram[0x7DE]
#define U7DF(x)     g_ram[0x7DF + (x)]
#define SFXFC       g_ram[0x7E0]   /* sfx_framecounter */
#define U7E2        g_ram[0x7E2]
#define U7E3(x)     g_ram[0x7E3 + (x)]
#define U7E4        g_ram[0x7E4]
#define U7E6        g_ram[0x7E6]
#define U7E7(x)     g_ram[0x7E7 + (x)]
#define U7E8        g_ram[0x7E8]
#define SQUEUE(x)   g_ram[0x7F0 + (x)]
#define DISABLE_DMC g_ram[0x7F7]
#define SACTIVE(x)  g_ram[0x7F8 + (x)]
#define U7FF        g_ram[0x7FF]
#define ZB(n)       g_ram[0xb0 + (n)]   /* unk_b0 .. unk_bf */

enum { SQ1 = 0x4000, SQ2 = 0x4004, TRI = 0x4008, NOISE = 0x400c };
#define AW(a, v) apu_write((uint16_t)(a), (uint8_t)(v))
#define RD(a) cpu_read((uint16_t)(a))

/* The US credits play from their own copy of the music engine (bank $1B,
 * credits_music.asm): the same sequencer without sound effects, with its
 * own tables. It runs when that bank is the music bank. */
static int s_cr;
#define TBL(name) (s_cr ? CPU_C_##name : CPU_##name)

/* ------------------------------------------------------------------ */
/* Sound effect helpers                                                */

/* B28_00a3: copy 4 bytes of instrument data to a channel's registers. */
static void set_regs(uint8_t reg_lo, uint16_t inst) {
    ZB(0) = reg_lo;
    ZB(1) = 0x40;
    ZB(2) = (uint8_t)inst;
    ZB(3) = (uint8_t)(inst >> 8);
    for (uint8_t y = 0; y < 4; y++) AW(0x4000 + reg_lo + y, RD(inst + y));
}
static void SetSQ1Registers(uint16_t inst) { set_regs(0x00, inst); }
static void SetSQ2Registers(uint16_t inst) { set_regs(0x04, inst); }
static void SetTRIRegisters(uint16_t inst) { set_regs(0x08, inst); }
static void SetNOISERegisters(uint16_t inst) { set_regs(0x0c, inst); }

/* TickRNG: a 16-bit LFSR at $BB (big-endian). */
static void TickRNG(void) {
    U7FF = ZB(0xb) & 2;
    const int c = ((ZB(0xc) & 2) ^ U7FF) != 0;
    const int c2 = ZB(0xb) & 1;
    ZB(0xb) = (uint8_t)((ZB(0xb) >> 1) | (c ? 0x80 : 0));
    ZB(0xc) = (uint8_t)((ZB(0xc) >> 1) | (c2 ? 0x80 : 0));
}

/* B28_00d3: the slot's frame divider; 1 when it wraps. */
static int sfx_tick(void) {
    const uint8_t x = ZB(0xd);
    U7DA(x)++;
    if (U7DA(x) != U7D5(x)) return 0;
    U7DA(x) = 0;
    return 1;
}

static void StoreCHANNELVariables(uint8_t x, uint8_t a) {
    U7DF(x) = a;
    U7E3(x) = a;
    U7E7(x) = a;
    U78A = a;
}

static void SetupCHANNEL(uint8_t x) {
    SACTIVE(x) = ZB(0xf);
    U7DA(x) = 0;
    StoreCHANNELVariables(x, 0);
}

/* SFX_SetupContinue: speed a, instrument for the slot's channel. */
static void SFX_SetupContinue(uint8_t a, uint16_t inst) {
    const uint8_t x = ZB(0xd);
    U7D5(x) = a;
    U7C7(x) = x;
    if ((inst & 0xff) != 0) {
        switch (x) {
        case 0: SetNOISERegisters(inst); break;
        case 1: SetSQ1Registers(inst); break;
        case 2: SetSQ2Registers(inst); break;
        case 3: SetTRIRegisters(inst); break;
        default: return;
        }
    }
    SetupCHANNEL(x);
}

/* SFX_ReadNybbleFromC1Table: nybble unk_7df of the table at $C100+lo. */
static uint8_t ReadNybble(uint8_t lo) {
    ZB(0) = lo;
    ZB(1) = 0xc1;
    const uint8_t i = U7DF(0);
    const uint8_t b = RD(0xc100 + lo + (i >> 1));
    ZB(4) = b;
    return (i & 1) ? (uint8_t)(b & 0x0f) : (uint8_t)(b >> 4);
}

/* ------------------------------------------------------------------ */
/* Noise effects (slot 0)                                              */

static void EndNoiseSFX(void) {
    SACTIVE(0) = 0;
    AW(NOISE, 0x10);
}
static void SFX_SetNoisePeriod(uint8_t a) { AW(NOISE + 2, a & 0x0f); }
static void SetNoisePeriodFromC1(uint8_t lo) { AW(NOISE + 2, ReadNybble(lo)); }
static void SetNoiseVolumeFromC1(uint8_t lo) {
    AW(NOISE, ReadNybble(lo) | 0x10);
    U7DF(0)++;
}

static void NoiseSFX_Bomb_SetUp(void) { SFX_SetupContinue(VER_JP ? 0x30 : 0x40, CPU_noi_instrument_bomb); }

/* Rumble (port option): with the sound it goes with, as it starts. */
static void noise_rumble(uint8_t id) {
    switch (id) {
    case 1: input_rumble(0.35f, 150); break; /* Hit */
    case 2: input_rumble(1.0f, 700); break; /* Bomb: landmine, explosions */
    case 5: input_rumble(0.9f, 400); break; /* Crit: SMAAAASH!! */
    case 6: input_rumble(0.25f, 200); break; /* EnemyKilled */
    case 7: input_rumble(0.4f, 70); break; /* Unk07: the house shaking */
    case 10: input_rumble(0.5f, 120); break; /* RocketLand: Giegue's shake */
    default: break;
    }
}

static void noise_setup(uint8_t id) {
    noise_rumble(id);
    switch (id) {
    case 1: SFX_SetupContinue(0x10, CPU_noi_instrument_bomb); break; /* Hit */
    case 2: NoiseSFX_Bomb_SetUp(); break;
    case 3: /* Thunder */
        SFX_SetupContinue(0x05, CPU_noi_instrument_thunder);
        U7DF(0) = RD(CPU_noi_instrument_thunder + 2);
        break;
    case 4: SFX_SetupContinue(0x03, CPU_noi_instrument_fire); break;
    case 5: SFX_SetupContinue(0x20, CPU_noi_instrument_bomb); break; /* Crit */
    case 6: /* EnemyKilled */
        SFX_SetupContinue(0x06, CPU_noi_instrument_enemyko);
        U7DF(0) = RD(CPU_noi_instrument_enemyko + 2);
        U7E3(0) = RD(CPU_noi_instrument_enemyko);
        break;
    case 7: /* Unk07 */
        SFX_SetupContinue(0x04, CPU_noi_instrument_stairs);
        SQUEUE(3) = 2; /* Triangle_Junk */
        SFX_SetNoisePeriod(ZB(0xb) & 0xf7);
        break;
    case 8: SFX_SetupContinue(0x0c, CPU_noi_instrument_stairs); break;
    case 9: SFX_SetupContinue(0x08, CPU_noi_instrument_rockettakeoff); break;
    case 10: SFX_SetupContinue(0x30, CPU_noi_instrument_rocketland); break;
    default: break;
    }
}

static void noise_continue(uint8_t id) {
    switch (id) {
    case 1: /* Hit */
        if (sfx_tick()) { EndNoiseSFX(); break; }
        SetNoisePeriodFromC1((uint8_t)CPU_B30_0181);
        SetNoiseVolumeFromC1((uint8_t)CPU_B30_0189);
        break;
    case 2: /* Bomb */
        if (sfx_tick()) { EndNoiseSFX(); break; }
        SetNoisePeriodFromC1((uint8_t)CPU_B30_01B1);
        SetNoiseVolumeFromC1((uint8_t)CPU_B30_01D1);
        break;
    case 3: /* Thunder */
        if (U7E7(0) != 2) {
            if (sfx_tick()) U7E7(0)++;
            break;
        }
        if (!sfx_tick()) {
            U7DF(0)++;
            AW(NOISE + 2, U7DF(0));
            break;
        }
        U7DF(0) = (uint8_t)(U7DF(0) - 3);
        if (++U7E3(0) == 0x0f) {
            ZB(0xf) = 2; /* B28_0436: continue as a bomb */
            NoiseSFX_Bomb_SetUp();
        }
        break;
    case 4: { /* Fire */
        if (!sfx_tick()) break;
        U7DF(0)++;
        const uint8_t a = (uint8_t)(U7DF(0) | 0x10);
        AW(NOISE, a);
        if (a == 0x10) EndNoiseSFX();
        break;
    }
    case 5: /* Crit */
        if (sfx_tick()) { EndNoiseSFX(); break; }
        SetNoisePeriodFromC1((uint8_t)CPU_B30_0191);
        SetNoiseVolumeFromC1((uint8_t)CPU_B30_01A1);
        break;
    case 6: { /* EnemyKilled */
        if (!sfx_tick()) break;
        U7DF(0)++;
        const uint8_t a = ++U7E3(0);
        if (a == 0x19) { EndNoiseSFX(); break; }
        AW(NOISE, a);
        AW(NOISE + 2, U7DF(0));
        break;
    }
    case 7: case 10: /* Unk07, RocketLand */
        if (sfx_tick()) EndNoiseSFX();
        break;
    case 8: /* Stairs */
        if (!sfx_tick()) break;
        SetNOISERegisters(CPU_noi_instrument_stairs);
        if (++U7DF(0) == 4) EndNoiseSFX();
        break;
    case 9: { /* Rocket */
        if (!sfx_tick()) break;
        const uint8_t a = U7DF(0)++;
        uint8_t v;
        if (VER_JP) { /* the period only, 16 steps */
            if (a == 0x10) EndNoiseSFX();
            else SFX_SetNoisePeriod(a);
            break;
        }
        if (a == 0x28) { EndNoiseSFX(); break; }
        if (a == 0x10) v = 0x33;
        else if (a == 0x18) v = 0x32;
        else if (a == 0x20) v = 0x31;
        else {
            if (a >= 0x10) break;
            SFX_SetNoisePeriod(a);
            break;
        }
        AW(NOISE, v);
        AW(NOISE + 2, 0x0f);
        break;
    }
    default: break;
    }
}

/* ------------------------------------------------------------------ */
/* Pulse group 0 (slot 1, the first pulse channel)                     */

static void EndPulseGroup0SFX(void) {
    AW(SQ1, 0x10);
    U7C8(0) = 0;
    SACTIVE(1) = 0;
    U78A++;
}

static void SQ1SFX_PKBeamValues(uint16_t inst) {
    SetSQ1Registers(inst);
    AW(SQ1 + 2, RD(CPU_PKBeam_Periods + (uint8_t)(U7E4 + SFXFC)));
    const uint8_t v = RD(CPU_PKBeam_Volumes + SFXFC);
    AW(SQ1, v);
    if (!v) { EndPulseGroup0SFX(); return; }
    SFXFC++;
}

static void XXStone_Common(void) {
    const uint8_t y = SFXFC & 7;
    const uint8_t x = (uint8_t)(SFXFC >> 3);
    SFXFC++;
    const uint8_t v = RD(CPU_XXStone_Volumes + x);
    if (!v) { EndPulseGroup0SFX(); return; }
    AW(SQ1, v);
    AW(SQ1 + 2, RD(CPU_XXStone_PeriodLowBytes + y));
    AW(SQ1 + 3, RD(CPU_sq1_instrument_xxstone + 3));
}

static void Canary_Pick(uint8_t a) {
    /* B28_0631 */
    uint8_t p;
    uint16_t inst;
    if (a & 1) { p = RD(CPU_B28_0148 + 2); inst = CPU_B28_0148; }
    else { p = RD(CPU_sq1_instrument_canarychirp + 2); inst = CPU_sq1_instrument_canarychirp; }
    SetSQ1Registers(inst);
    if (p) { U7E8 = p; return; }
    /* B28_0648 */
    if (U78B) { U78B = 0; SQUEUE(5) = 0x25; }
    EndPulseGroup0SFX();
}

static void pg0_setup(uint8_t id) {
    switch (id) {
    case 0x01: SFX_SetupContinue(0x08, CPU_sq1_instrument_enemyattack); break;
    case 0x02: SFX_SetupContinue(0x06, CPU_sq1_instrument_beam); U7E4 = 0x00; break;
    case 0x03: SFX_SetupContinue(0x06, CPU_sq1_instrument_statboost); U7E4 = 0x10; break;
    case 0x04: /* TakeDamage */
        SFX_SetupContinue(0x10, CPU_sq1_instrument_takedmg);
        input_rumble(0.6f, 300); /* port option */
        break;
    case 0x05: /* MenuBloop (US: not over Recovery) */
        if (SACTIVE(1) == 7 && !VER_JP) break;
        SFX_SetupContinue(0x03, CPU_sq1_instrument_menubloop);
        break;
    case 0x06: /* ItemDropGet */
        SFX_SetupContinue(0x04, CPU_sq1_instrument_itemget);
        SFXFC = RD(CPU_sq1_instrument_itemget + 2);
        break;
    case 0x07: SFX_SetupContinue(0x05, CPU_sq1_instrument_recovery); U7E4 = 0x08; break;
    case 0x11: U78B++; /* Laura, then the canary */
        /* fallthrough */
    case 0x08:
        SFX_SetupContinue(0x0f, CPU_sq1_instrument_canarychirp);
        U7E8 = RD(CPU_sq1_instrument_canarychirp + 2);
        break;
    case 0x09: SFX_SetupContinue(0x04, CPU_sq1_instrument_learnedpsi); break;
    case 0x0a: SFX_SetupContinue(0x04, CPU_sq1_instrument_playerattack); break;
    case 0x0b: /* Purchase: A is the routine's high byte (it is not loaded) */
        SFX_SetupContinue((uint8_t)(CPU_PulseGroup0SFX_Purchase_SetUp >> 8), CPU_sq1_instrument_buy);
        break;
    case 0x0c: SFX_SetupContinue(0x06, CPU_sq1_instrument_dodge); break;
    case 0x0d: SFX_SetupContinue(0x02, CPU_sq1_instrument_unused0D); break;
    case 0x0e: /* text printing */
        if (SACTIVE(1) == 7) break;
        SFX_SetupContinue(0x02, CPU_sq1_instrument_textprinting);
        break;
    case 0x0f: SFX_SetupContinue(0x0a, CPU_sq1_instrument_blindmiss); break;
    case 0x10: SFX_SetupContinue(0x10, CPU_sq1_instrument_magicant); U7E4 = 0x18; break;
    case 0x12: SFX_SetupContinue(0x03, CPU_sq1_instrument_xxstone); XXStone_Common(); break;
    default: break;
    }
}

static void pg0_continue(uint8_t id) {
    switch (id) {
    case 0x01: /* EnemyAttack */
        if (!sfx_tick()) {
            if (U7E8 != 2) { U7E8++; break; }
            U7E8 = 0;
            AW(SQ1 + 1, RD(CPU_B28_00fa + U7E4++));
            break;
        }
        U7E4 = 0;
        switch (SFXFC) {
        case 0: SetSQ1Registers(CPU_B28_0170); SFXFC++; break;
        case 1: SetSQ1Registers(CPU_B28_0174); SFXFC++; break;
        case 2: EndPulseGroup0SFX(); break;
        default: break;
        }
        break;
    case 0x02: if (sfx_tick()) SQ1SFX_PKBeamValues(CPU_sq1_instrument_beam); break;
    case 0x03: if (sfx_tick()) SQ1SFX_PKBeamValues(CPU_sq1_instrument_statboost); break;
    case 0x07: if (sfx_tick()) SQ1SFX_PKBeamValues(CPU_sq1_instrument_recovery); break;
    case 0x10: if (sfx_tick()) SQ1SFX_PKBeamValues(CPU_sq1_instrument_magicant); break;
    case 0x04: case 0x0d: case 0x0e: case 0x0f:
        if (sfx_tick()) EndPulseGroup0SFX();
        break;
    case 0x05: /* MenuBloop */
        if (!sfx_tick()) break;
        if (++SFXFC == 2) { EndPulseGroup0SFX(); break; }
        SetSQ1Registers(CPU_sq1_instrument_menubloop_echo);
        break;
    case 0x06: { /* ItemDropGet */
        if (!sfx_tick()) break;
        if (++U7E4 == 5) { EndPulseGroup0SFX(); break; }
        U7E8 = (uint8_t)(SFXFC >> 3);
        SFXFC = (uint8_t)(SFXFC - U7E8 - 1);
        AW(SQ1 + 2, SFXFC);
        AW(SQ1 + 3, 0x28);
        break;
    }
    case 0x08: case 0x11: { /* Canary, Laura */
        if (!sfx_tick()) {
            U7E8 = (uint8_t)(U7E8 - 2);
            AW(SQ1 + 2, U7E8);
            break;
        }
        const uint8_t a = ++U7E4;
        if (a == 0x08) { U7D6 = 2; Canary_Pick(2); break; }
        if (a == 0x24) {
            if (U78B) { U78B = 0; SQUEUE(5) = 0x25; }
            EndPulseGroup0SFX();
            break;
        }
        Canary_Pick(a);
        break;
    }
    case 0x09: { /* LearnedPSI */
        if (!sfx_tick()) break;
        const uint8_t v = RD(CPU_LearnedPSI_Periods + SFXFC++);
        if (!v) { EndPulseGroup0SFX(); break; }
        AW(SQ1 + 2, v);
        AW(SQ1 + 3, 0x88);
        break;
    }
    case 0x0a: /* PlayerAttack */
        if (!sfx_tick()) break;
        SFXFC++;
        if (SFXFC == 1) SetSQ1Registers(CPU_sq1_instrument_playerattack_cont);
        else if (SFXFC == 4) EndPulseGroup0SFX();
        break;
    case 0x0b: /* Purchase */
        if (U7E4) {
            if (++SFXFC == 0x16) EndPulseGroup0SFX();
            break;
        }
        AW(SQ1, RD(CPU_Purchase_Volumes + (SFXFC & 3)));
        if (++SFXFC == 8) {
            U7E4++;
            SetSQ1Registers(CPU_sq1_instrument_buy_cont);
        }
        break;
    case 0x0c: /* Dodge */
        if (!sfx_tick()) break;
        SFXFC++;
        if (SFXFC == 1) SetSQ1Registers(CPU_B28_0184);
        else if (SFXFC == 2) SetSQ1Registers(CPU_sq1_instrument_dodge_cont);
        else if (SFXFC == 3) EndPulseGroup0SFX();
        break;
    case 0x12: if (sfx_tick()) XXStone_Common(); break;
    default: break;
    }
}

/* ------------------------------------------------------------------ */
/* Pulse group 1 (slot 4, both pulse channels)                         */

static void B28_0840(void) {
    AW(SQ2, 0x10);
    U7C8(1) = 0;
    SACTIVE(2) = 0;
}

static void B28_04ef(uint8_t x, uint8_t a) {
    AW(SQ1 + x, a);
    AW(SQ2 + x, a);
}

static void B28_04dd(void) {
    EndPulseGroup0SFX();
    B28_0840();
    U78A++;
    SACTIVE(4) = 0;
    B28_04ef(1, 0x7f);
}

static void DoDoublePulseSFX(uint8_t a, uint16_t inst) {
    U7D9 = a;
    SetSQ2Registers(inst);
    SACTIVE(4) = ZB(0xf);
    U7C8(0) = 1;
    U7C8(1) = 2;
    U7DE = 0;
    SACTIVE(1) = 0;
    StoreCHANNELVariables(1, 0);
}

static void B28_057e(void) {
    const uint8_t y = (uint8_t)(++U7E4 & 7);
    const uint8_t d = RD(CPU_GiegueAttack_PeriodDifferences + y);
    AW(SQ1 + 2, (uint8_t)(d + RD(CPU_B28_0128 + 2)));
    AW(SQ2 + 2, (uint8_t)(d + RD(CPU_B28_012c + 2)));
}

static void pg1_setup(uint8_t id) {
    switch (id) {
    case 1: /* DimensionSlip */
        SetSQ1Registers(CPU_sq1_instrument_teleporting);
        DoDoublePulseSFX(0x0a, CPU_sq2_instrument_teleporting);
        SFXFC = RD(CPU_sq2_instrument_teleporting);
        break;
    case 2: /* Status */
        SetSQ1Registers(CPU_B28_012c);
        DoDoublePulseSFX(0x03, CPU_B28_0128);
        break;
    case 3: /* GiegueAttack */
        SetSQ1Registers(CPU_B28_0130);
        DoDoublePulseSFX(0x08, CPU_B28_0134);
        break;
    default: break;
    }
}

static void pg1_continue(uint8_t id) {
    switch (id) {
    case 1: { /* DimensionSlip */
        if (!sfx_tick()) {
            AW(SQ1 + 2, (U7DE & 1) ? 0x1a : 0x1b);
            break;
        }
        if (!U7E4 || !--SFXFC) SFXFC++;
        const uint8_t a = SFXFC;
        if (a == 0xb0) { B28_04dd(); break; }
        AW(SQ1, a);
        AW(SQ2, a);
        if (a == 0xbf) U7E4++;
        break;
    }
    case 2: case 3: { /* Status, GiegueAttack */
        B28_057e();
        if (!sfx_tick()) { B28_057e(); break; }
        const uint8_t a = ++SFXFC;
        if (a == 0x12) { B28_04dd(); break; }
        B28_04ef(0, a < 0x0e ? (uint8_t)(a | 0xb0) : 0xbe);
        break;
    }
    default: break;
    }
}

/* ------------------------------------------------------------------ */
/* Triangle effects (slot 3)                                           */

static void EndTriangleSFX(void) {
    AW(TRI, 0);
    U7C8(2) = 0;
    SACTIVE(3) = 0;
    AW(TRI + 3, 0x18);
}

static void tri_setup(uint8_t id) {
    switch (id) {
    case 1: /* Freeze */
        SFX_SetupContinue(0x04, CPU_B28_019c);
        U7E6 = 0x08;
        break;
    case 2: /* Unk02 */
        SFX_SetupContinue(0x04, CPU_B28_01a0);
        AW(TRI + 2, ZB(0xb));
        AW(TRI + 3, 0x0a);
        break;
    case 3: SFX_SetupContinue(0x03, CPU_B28_01a4); break; /* PlayerKilled */
    case 4: /* Equip */
        SFX_SetupContinue(0x08, CPU_B28_01a8);
        input_rumble(0.2f, 110); /* port option: a tap with each note */
        break;
    default: break;
    }
}

static void tri_continue(uint8_t id) {
    switch (id) {
    case 1: /* Freeze */
        if (!sfx_tick()) break;
        for (;;) {
            const uint8_t v = RD(CPU_Freeze_Periods + U7E2);
            if (v == 0) { U7E6++; U7E2++; continue; }
            if (v == 0xff) { EndTriangleSFX(); break; }
            U7E2++;
            AW(TRI + 2, v);
            AW(TRI + 3, U7E6);
            break;
        }
        break;
    case 2: if (sfx_tick()) EndTriangleSFX(); break;
    case 3: { /* PlayerKilled */
        if (!sfx_tick()) break;
        const uint8_t v = RD(CPU_PlayerKilled_Periods + U7E2++);
        if (!v) { EndTriangleSFX(); break; }
        AW(TRI + 2, v);
        AW(TRI + 3, RD(CPU_B28_01a4 + 3));
        break;
    }
    case 4: /* Equip */
        if (!sfx_tick()) break;
        if (++U7E2 == 2) { EndTriangleSFX(); break; }
        SetTRIRegisters(CPU_B28_01ac);
        input_rumble(0.2f, 110); /* port option */
        break;
    default: break;
    }
}

/* B28_01d3: start a queued effect in slot x, or continue the active one. */
static void handle_slot(uint8_t x, void (*setup)(uint8_t), void (*cont)(uint8_t), uint8_t max) {
    ZB(0xd) = x;
    uint8_t a = SQUEUE(x);
    int is_setup = 1;
    if (!a) {
        a = SACTIVE(x);
        if (!a) return;
        is_setup = 0;
    }
    ZB(0xf) = a;
    if (a > max) {
        static int warned;
        if (!warned++) fprintf(stderr, "[audio] effect %02X out of range in slot %d\n", a, x);
        return;
    }
    if (is_setup) setup(a);
    else cont(a);
}

/* ------------------------------------------------------------------ */
/* Music                                                               */

/* B28_02c6: silence the channels. */
static void B28_02c6(void) {
    AW(0x4011, 0);
    AW(SQ1, 0x10);
    AW(SQ2, 0x10);
    AW(NOISE, 0x10);
    AW(TRI, 0);
}

static void B28_029c(void) {
    B28_02c6();
    AW(0x4011, 0);
    ME_ENV0(2) = 0;
}

static void B28_02a8(void) {
    U7C8(0) = U7C8(1) = U7C8(2) = 0;
    CURRENT_MUSIC = 0;
    U78A = 0;
    for (int y = 0; y < 6; y++) SACTIVE(y) = 0;
}

/* B28_0299: stop everything. */
static void B28_0299(void) {
    B28_02a8();
    B28_029c();
}

/* B28_0248: the ocarina's melody list from the learned melodies. */
static void B28_0248(void) {
    ZB(0) = g_wram[RAM_learned_melodies - 0x6000];
    for (uint8_t y = 0; y < 0x10; y = (uint8_t)(y + 2)) {
        const int learned = ZB(0) & 1;
        ZB(0) >>= 1;
        const uint16_t p = learned ? cpu_read16((uint16_t)(CPU_B28_0238 + y)) : CPU_mus_ocarina_missing;
        g_ram[0x76e + y] = (uint8_t)p;
        g_ram[0x76f + y] = (uint8_t)(p >> 8);
    }
}

/* Load a song header into MusicHeader and point the channels at their
 * first phrases. */
static void B28_0aec(void) {
    B28_029c();
    SACTIVE(5) = ZB(0xf);
    uint16_t hdr;
    if (s_cr) {
        /* C_B28_0aec: the special header is song $33; the second ID list
         * indexes the one song table. */
        if (ZB(0xf) == 0x33) hdr = CPU_C_Path_To_Giegue_BGM_header;
        else if (ZB(0xf) >= 0x19) hdr = (uint16_t)(CPU_C_Music_Table + RD(CPU_C_Music_Table_2_Ids + MUSIC_ID));
        else hdr = (uint16_t)(CPU_C_Music_Table + RD(CPU_C_Music_Table_Ids + MUSIC_ID));
    } else if (ZB(0xf) == 0x32 && !VER_JP) hdr = CPU_Path_To_Giegue_BGM_header;
    else if (ZB(0xf) >= 0x19) hdr = (uint16_t)(CPU_Music_Table_2 + RD(CPU_Music_Table_2_Ids + MUSIC_ID));
    else hdr = (uint16_t)(CPU_Music_Table + RD(CPU_Music_Table_Ids + MUSIC_ID));
    for (int x = 0; x < 10; x++) g_ram[0x790 + x] = RD(hdr + x);
    for (int x = 0; x < 4; x++) MC_NLC(x) = 1;
    ZB(0xa) = 0;
    for (int y = 8; y; y--) g_ram[0x7a7 + y] = 0;
    for (uint8_t x = 0; x < 8; x = (uint8_t)(x + 2)) {
        ZB(6) = ME_DATAPTR(x);
        const uint8_t hi = ME_DATAPTR(x + 1);
        if (hi == 0xff) {
            ME_PHRASE(x) = 0xff;
            ME_PHRASE(x + 1) = 0xff;
            continue;
        }
        ZB(7) = hi;
        const uint16_t p = (uint16_t)(ZB(6) | (ZB(7) << 8));
        const uint8_t y = ME_PHRIDX(0);
        ME_PHRASE(x) = RD(p + y);
        ME_PHRASE(x + 1) = RD(p + (uint8_t)(y + 1));
    }
}

/* B28_0b70: give the pulse channels back to the music after an effect. */
static void B28_0b70(void) {
    if (!U78A) return;
    if (U78A != 1) {
        AW(SQ2 + 1, 0x7f);
        AW(SQ2 + 2, CURRPTR(4));
        AW(SQ2 + 3, CURRPTR(5));
    }
    AW(SQ1 + 1, 0x7f);
    AW(SQ1 + 2, CURRPTR(0));
    AW(SQ1 + 3, CURRPTR(1));
    U78A = 0;
}

static uint8_t ReadByte(uint8_t x) {
    const uint8_t y = MC_COUNTER(x)++;
    return RD((uint16_t)((ZB(6) | (ZB(7) << 8)) + y));
}

/* B28_0ba1: the pulse volume envelope. */
static void B28_0ba1(uint8_t x) {
    if (x >= 2) return;
    const uint8_t e = ME_ENV0(x) & 0x1f;
    if (!e) return;
    ZB(1) = e;
    uint8_t y;
    int advance = 1;
    if (U7C3(x) == 2) {
        y = 0x10;
    } else {
        const uint16_t tbl = cpu_read16((uint16_t)(TBL(Volume_Envelope_Table) + (e - 1) * 2));
        ZB(2) = (uint8_t)tbl;
        ZB(3) = (uint8_t)(tbl >> 8);
        uint8_t v = RD(tbl + (U7CD(x) >> 1));
        ZB(4) = v;
        if (v == 0xff) {
            y = ME_ENV1(x);
            if (!y) y = 0x10;
            advance = 0;
        } else if (v == 0xf0) {
            y = 0x10;
            advance = 0;
        } else {
            if (!(U7CD(x) & 1)) v = (uint8_t)(v >> 4);
            ZB(0) = v & 0x0f;
            y = (uint8_t)((ME_ENV1(x) & 0xf0) | ZB(0));
        }
    }
    if (advance) U7CD(x)++;
    if (U7C8(x)) return;
    AW(SQ1 + ZB(0xe), y);
}

/* B28_0a33: one step of a pitch envelope, added to the period low byte. */
static void B28_0a33(uint8_t x) {
    ZB(2) = U7D1(x);
    uint8_t y, a;
    int store_index = 1;
    switch (ZB(0)) {
    case 0xa0: /* envelope 5 */
        y = (ZB(2) == 0x2b) ? 0x21 : ZB(2);
        a = RD(TBL(Pitch_Envelope_5) + y);
        break;
    case 0x60: /* envelope 3 */
        a = 0xfe;
        store_index = 0;
        y = 0;
        break;
    case 0x40: /* envelope 2 */
        y = ZB(2);
        a = (y < 0x10) ? RD(TBL(Pitch_Envelope_2) + y) : 0xf6;
        store_index = 0;
        break;
    case 0x80: case 0xc0: /* envelopes 4 and 6 */
        y = (ZB(2) == 0x31) ? 0x27 : ZB(2);
        a = RD(TBL(Pitch_Envelope_4_6) + y);
        if (U7C3(x) == 0x46) a = 0;
        break;
    default: /* envelope 1 (and 7) */
        y = (ZB(2) == 0x0a) ? 0 : ZB(2);
        a = RD(TBL(Pitch_Envelope_1_7) + y);
        break;
    }
    if (store_index) U7D1(x) = y;
    if (U7C8(x)) return;
    AW(SQ1 + 2 + ZB(0xe), (uint8_t)(a + ZB(1)));
}

static void B28_09cc(uint8_t x) {
    if (SACTIVE(5) == 1) return;
    if (x == 3) return;
    const uint8_t e = ME_ENV0(x) & 0xe0;
    if (!e) return;
    ZB(0) = e;
    if (U7C3(x) != 2) {
        ZB(1) = CURRPTR(ZB(0xe));
        B28_0a33(x);
    }
    U7D1(x)++;
}

/* B28_0e3e: DMC kick or snare under a noise note. */
static void B28_0e3e(uint8_t y) {
    const uint8_t k = y & 0xc0;
    uint8_t len, start;
    if (k == 0x40) {
        len = (uint8_t)(((CPU_B30_0071 - CPU_sample_kick) - 1) / 16);
        start = (uint8_t)((CPU_sample_kick - 0xc000) / 64);
    } else if (k == 0x80) {
        len = (uint8_t)(((CPU_B30_0171 - CPU_sample_snare) - 1) / 16);
        start = (uint8_t)((CPU_sample_snare - 0xc000) / 64);
    } else {
        return;
    }
    ZB(1) = 0x0e;
    AW(0x4013, len);
    AW(0x4012, start);
    /* The game mutes the drums while a window is open (B30_0274 sets
     * disable_dmc), and Settings is one too; Settings > Audio > Drums in
     * menus keeps them playing. */
    if ((DISABLE_DMC || options_is_open()) && !g_config.menu_drums) return;
    AW(0x4010, ZB(1));
    AW(0x4015, 0x0f);
    AW(0x4011, 0);
    AW(0x4015, 0x1f);
}

static void B28_0e26(uint8_t y) {
    if (SACTIVE(0)) return;
    AW(NOISE, RD(TBL(Noise_Instruments) + y));
    AW(NOISE + 2, RD(TBL(Noise_Instruments) + y + 1));
    AW(NOISE + 3, RD(TBL(Noise_Instruments) + y + 2));
}

/* B28_0c7b: advance every channel by a frame. */
static void B28_0c7b(void) {
    B28_0b70();
    uint8_t x = 0;
    ZB(0xe) = 0;
    for (;;) {
        /* B28_0c95 */
        ZB(6) = ME_PHRASE(x * 2);
        ZB(7) = ME_PHRASE(x * 2 + 1);
        if (ME_PHRASE(x * 2 + 1) != 0xff) {
            if (--MC_NLC(x)) {
                B28_0ba1(x);
                B28_09cc(x);
            } else {
                U7CD(x) = 0;
                U7D1(x) = 0;
                for (;;) {
                    /* B28_0cb9 */
                    uint8_t a = ReadByte(x);
                    if (!a) {
                        /* B28_0c3a: next phrase */
                        uint8_t x2 = (uint8_t)(x * 2);
                        ZB(6) = ME_DATAPTR(x2);
                        ZB(7) = ME_DATAPTR(x2 + 1);
                        ME_PHRIDX(x) = (uint8_t)(ME_PHRIDX(x) + 2);
                        uint8_t y = ME_PHRIDX(x);
                        for (;;) {
                            /* B28_0c53 */
                            const uint16_t list = (uint16_t)(ZB(6) | (ZB(7) << 8));
                            ME_PHRASE(x2) = RD(list + y);
                            y++;
                            a = RD(list + y);
                            ME_PHRASE(x2 + 1) = a;
                            if (a == 0) { B28_0299(); return; }
                            if (a != 0xff) break;
                            /* DoLoop */
                            y++;
                            ME_DATAPTR(x2) = RD(list + y);
                            y++;
                            ME_DATAPTR(x2 + 1) = RD(list + y);
                            ZB(6) = ME_DATAPTR(x2);
                            ZB(7) = ME_DATAPTR(x2 + 1);
                            y = 0;
                            ME_PHRIDX(x) = 0;
                        }
                        MC_COUNTER(x) = 0;
                        MC_NLC(x) = 1;
                        goto again; /* B28_0c95 for this channel */
                    }
                    if (a == 0x9f) {
                        ME_ENV0(x) = ReadByte(x);
                        ME_ENV1(x) = ReadByte(x);
                        continue;
                    }
                    if (a == 0x9e) { ME_NLOFS = ReadByte(x); continue; }
                    if (a == 0x9c) { ME_TRANSPOSE = ReadByte(x); continue; }
                    uint8_t y = a;
                    if (a == 0xff) {
                        if (MC_LOOP(x)) {
                            MC_LOOP(x)--;
                            MC_COUNTER(x) = MC_LSOFS(x);
                            if (MC_COUNTER(x)) continue;
                            /* falls into the C0 handler with Y = $FF */
                        } else {
                            continue;
                        }
                    }
                    if ((y & 0xc0) == 0xc0) {
                        MC_LOOP(x) = (uint8_t)((y & 0x3f) - 1);
                        MC_LSOFS(x) = MC_COUNTER(x);
                        continue;
                    }
                    if ((y & 0xb0) == 0xb0) {
                        /* note length, then the note */
                        y = RD(TBL(Tempo_Lengths) + (uint8_t)((y & 0x0f) + ME_NLOFS));
                        MC_NEWNL(x) = y;
                        if (x == 2) {
                            /* B28_0ded: triangle linear counter from the length */
                            const uint8_t e = ME_ENV0(2);
                            uint8_t v;
                            if (e & 0x1f) {
                                v = e & 0x1f;
                            } else {
                                const uint8_t k = e & 0xc0;
                                if (k && k != 0xc0) v = 0xff;
                                else if (y) {
                                    v = (uint8_t)((uint8_t)(y - 1) << 2);
                                    if (v >= 0x3c) v = 0x3c;
                                } else {
                                    v = 0xff;
                                }
                            }
                            ME_ENV1(2) = v;
                        }
                        y = ReadByte(x);
                    }
                    /* B28_0d52: play note y */
                    U7C3(x) = y;
                    if (x == 3) {
                        B28_0e3e(y);
                        B28_0e26(y & 0x3f);
                    } else {
                        const uint8_t be = ZB(0xe);
                        uint8_t played = 0;
                        if (RD(TBL(B28_0fea) + 1 + y)) {
                            const uint8_t t = ME_TRANSPOSE;
                            if (t & 0x80) {
                                ZB(3) = t & 0x7f;
                                y = (uint8_t)(y - ZB(3) - 1);
                            } else {
                                y = (uint8_t)(y + t);
                            }
                            CURRPTR(be) = RD(TBL(B28_0fea) + 1 + y);
                            CURRPTR(be + 1) = (uint8_t)(RD(TBL(B28_0fea) + y) | 0x08);
                            played = CURRPTR(be + 1);
                        }
                        if (!played) ZB(0) = (x == 2) ? 0 : 0x10;
                        else ZB(0) = ME_ENV1(x);
                        /* B28_0da1 */
                        U7C8(x)--;
                        if (U7C8(x) == x) {
                            U7C8(x)++;
                        } else {
                            U7C8(x)++;
                            uint8_t v = ZB(0);
                            if (x != 2 && (ME_ENV0(x) & 0x1f) && ZB(0) != 0x10) {
                                v = ZB(0) & 0xf0;
                                if (!v) v = ZB(0);
                            }
                            AW(SQ1 + be, v);
                            AW(SQ1 + 1 + be, U7C0(x));
                            AW(SQ1 + 2 + be, CURRPTR(be));
                            AW(SQ1 + 3 + be, CURRPTR(be + 1));
                        }
                    }
                    /* B28_0dde */
                    MC_NLC(x) = MC_NEWNL(x);
                    break;
                }
            }
        }
        /* B28_0c88 */
        x++;
        if (x == 4) return;
        ZB(0xe) = (uint8_t)(ZB(0xe) + 4);
        continue;
    again:;
    }
}

static void B28_0946(uint8_t a) {
    ZB(0xf) = a;
    MUSIC_ID = (uint8_t)(a - 1);
}

static void start_song(void) {
    /* B28_094e */
    U7C0(0) = 0x7f;
    U7C0(1) = 0x7f;
    B28_0aec();
    B28_0c7b();
}

static int s_rumble_song;
void music_rumble_next_song(void) { s_rumble_song = 1; }

static void HandleMusic(void) {
    uint8_t a = SQUEUE(5);
    const uint8_t y = a;
    if (VER_JP ? a == 0xff : a >= 0x3f) { B28_0299(); return; }
    if (a == 1) {
        /* B28_0903: the ocarina */
        B28_0248();
        CURRENT_MUSIC = 1;
        B28_0946(1);
        start_song();
        return;
    }
    if (!a) {
        if (SACTIVE(5)) B28_0c7b();
        return;
    }
    CURRENT_MUSIC = a;
    /* Rumble (port option): a battle's song, which plays through the
     * swirl (B20_1641, 53 frames), and the level-up fanfare. */
    if (s_rumble_song) input_rumble(0.45f, 880);
    else if (a == 0x1f) input_rumble(0.3f, 250);
    s_rumble_song = 0;
    if (a >= 0x19) {
        ZB(0xf) = a;
        MUSIC_ID = (uint8_t)(a - 0x19);
        start_song();
        return;
    }
    /* Pollyanna becomes Bein' Friends with company. */
    if (a == 6) a = (g_wram[RAM_pc_count - 0x6000] == 1) ? y : 7;
    B28_0946(a);
    start_song();
}

/* ------------------------------------------------------------------ */
/* Entry points                                                        */

/* C_B28_0277: the credits engine's PLAY entry. */
static void CreditsMusic_Tick(void) {
    AW(0x4017, 0xc0);
    TickRNG();
    /* C_InsertLauraPreMelodyTweeting */
    if (SQUEUE(5) == 0x25) {
        B28_0299();
        SQUEUE(5) = 0;
        g_ram[RAM_soundqueue_pulseg0] = 0x11; /* PulseG0_Laura */
    }
    /* C_HandleMusic: no ocarina */
    uint8_t a = SQUEUE(5);
    const uint8_t y = a;
    if (a >= 0x3f) {
        B28_0299();
    } else if (!a) {
        if (SACTIVE(5)) B28_0c7b();
    } else {
        CURRENT_MUSIC = a;
        if (a >= 0x19) {
            ZB(0xf) = a;
            MUSIC_ID = (uint8_t)(a - 0x19);
        } else {
            if (a == 6) a = (g_wram[RAM_pc_count - 0x6000] == 1) ? y : 7;
            B28_0946(a);
        }
        start_song();
    }
    for (int x = 6; x; x--) g_ram[0x7ef + x] = 0;
}

void Music_Tick(void) {
    s_cr = !VER_JP && g_ram[RAM_current_banks + BANK_PRG8000] == BANK_CreditsMusic_Tick;
    if (s_cr) { CreditsMusic_Tick(); return; }
    AW(0x4017, 0xc0);
    TickRNG();
    /* InsertLauraPreMelodyTweeting (VER_JP): melody 2 starts with a tweet. */
    if (VER_JP && SQUEUE(5) == 0x25) {
        B28_0299();
        SQUEUE(5) = 0;
        g_ram[RAM_soundqueue_pulseg0] = 0x11; /* PulseG0_Laura */
    }
    handle_slot(0, noise_setup, noise_continue, 10);
    handle_slot(4, pg1_setup, pg1_continue, 3);
    handle_slot(3, tri_setup, tri_continue, 4);
    /* SFXTablePtrRead (VER_JP): no XX Stone, $12 does nothing. */
    if (!SACTIVE(4)) handle_slot(1, pg0_setup, pg0_continue, VER_JP ? 0x11 : 0x12);
    HandleMusic();
    for (int x = 6; x; x--) g_ram[0x7ef + x] = 0; /* clear the queues */
}

void Music_Init(void) {
    AW(0x4015, 0x0f);
    ZB(0xb) = 0x55;
    U786 = 0;
    U78B = 0;
    for (uint8_t y = 0; y < 20; y++) g_ram[0x76c + y] = RD(CPU_Ocarina_Missing_List + y);
    B28_0299();
}
