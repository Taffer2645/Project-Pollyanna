#pragma once
/* Sound queue values (ram.asm). */
enum {
    Noise_Hit = 1, Noise_Bomb, Noise_Thunder, Noise_Fire, Noise_Crit, Noise_EnemyKilled,
    Noise_Junk, Noise_Stairs, Noise_Rocket, Noise_RocketLand,
};
enum {
    PulseG0_EnemyAttack = 1, PulseG0_Beam, PulseG0_StatBoost, PulseG0_TakeDamage,
    PulseG0_MenuBloop, PulseG0_ItemDropGet, PulseG0_Recovery, PulseG0_Canary,
    PulseG0_LearnedPSI, PulseG0_PlayerAttack, PulseG0_Purchase, PulseG0_Dodge,
    PulseG0_Unk, PulseG0_LowMenuBloop, PulseG0_Miss, PulseG0_MagicantWarp,
    PulseG0_Laura, PulseG0_XXStone,
};
enum { Triangle_Freeze = 1, Triangle_Junk, Triangle_PlayerKilled, Triangle_Equip };
enum { PulseG1_DimensionSlip = 1, PulseG1_Status, PulseG1_GiegueAttack };
enum { Track_LevelUp = 0x1f, Track_Clear = 0xff };
