#include "engine/nmi.h"
#include "rom/rom.h"
#include "engine/hw.h"
#include "engine/sched.h"
#include "platform/config.h"
#include "engine/callbacks.h"
#include "mods/mods.h"
#include "audio/music.h"
#include "audio/apu.h"
#include "game/margin_npcs.h"
#include "game/run.h"
#include "game/field.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

NativeSprite g_native_sprites[MAX_NATIVE_SPRITES];
int g_native_sprite_count;
NativeSprite g_native_sprites_shown[MAX_NATIVE_SPRITES];
int g_native_sprites_shown_count;
uint8_t g_nmi_pad1, g_nmi_pad2;

#define R(name) g_ram[RAM_##name]
#define SO(off, field) g_ram[RAM_SPRITE_OBJECTS + (uint8_t)(off) + (field)]
enum { SO_COUNT_FLAGS = 0, SO_OAM_SLOT = 1, SO_X = 2, SO_Y = 3, SO_XVEL = 4, SO_YVEL = 5, SO_DEF = 6 };
#define OAM(i) g_ram[RAM_shadow_oam + (uint8_t)(i)]

/* NMI scratch in UNK_C0..$CF (constant.asm .defines). */
#define obj_count            g_ram[0xC0]
#define spritetiles_attr     g_ram[0xC1]
#define oam_offset_scratch   g_ram[0xC2]
#define spritedef_palettes   g_ram[0xC3]
#define wip_velx             g_ram[0xC8]
#define wip_value_x2         g_ram[0xC9]
#define wip_vely             g_ram[0xCA]
#define wip_value_y2         g_ram[0xCB]
#define current_sprite       g_ram[0xCC]
#define adder                g_ram[0xCD]
#define UNK_CE               g_ram[0xCE]
#define UNK_CF               g_ram[0xCF]

/* ------------------------------------------------------------------ */
/* Game-side waits                                                     */

void WaitNMI(void) { sched_wait_frame(); }

void PpuSync(void) {
    while (R(new_animation_timer) | R(current_animation_timer)) sched_wait_frame();
}

void WaitXFrames(uint8_t x) {
    while (x) { sched_wait_frame(); x--; }
}

void WaitXFrames_Min1(uint8_t x) {
    do { sched_wait_frame(); x--; } while (x);
}

/* ------------------------------------------------------------------ */
/* OAM                                                                 */

void ClearOam(uint8_t x) {
    do { OAM(x) = 0xf0; x = (uint8_t)(x + 4); } while (x);
}

void ClearSprites(void) {
    PpuSync();
    R(oam_and_300_clear_flag) = (uint8_t)((R(oam_and_300_clear_flag) >> 1) | 0x80);
    uint8_t x = 0;
    do {
        g_ram[RAM_SPRITE_OBJECTS + x] = 0;
        OAM(x) = 0xf0;
        x = (uint8_t)(x + 4);
        OAM(x) = 0xf0;
        x = (uint8_t)(x + 4);
    } while (x);
    R(oam_and_300_clear_flag) = (uint8_t)(R(oam_and_300_clear_flag) << 1);
    /* The off-screen pieces kept for the widescreen margins go too. */
    g_native_sprite_count = 0;
}

static void FlickerSpritesInSet2(void) {
    R(oam_and_300_clear_flag) ^= 0x40;
    uint8_t y = 0xfc, x = R(oam_set2_start);
    if (!x) return;
    while (x < y) {
        for (int i = 0; i < 4; i++) {
            const uint8_t t = OAM(x + i);
            OAM(x + i) = OAM(y + i);
            OAM(y + i) = t;
        }
        x = (uint8_t)(x + 4);
        y = (uint8_t)(y - 4);
    }
    obj_count = y;
}

static int fold9(int v) {
    v &= 0x1ff;
    return v >= 384 ? v - 512 : v;
}

/* SpriteObjectsToOam ($FAxx). */
/* The slot owners of the sprite list SpriteObjectsToOam turned into OAM;
 * they go with that OAM when it is copied to the PPU. */
static uint8_t s_slot_obj_built[32];
static int16_t s_slot_pos_built[32][2];
static uint8_t s_slot_has_built[32];
int16_t g_sprite_slot_pos[32][2];
uint8_t g_sprite_slot_has_pos[32];

static void SpriteObjectsToOam(void) {
    memcpy(s_slot_obj_built, g_sprite_slot_obj_next, sizeof(s_slot_obj_built));
    memset(s_slot_has_built, 0, sizeof(s_slot_has_built));
    bank_swap(0x15, BANK_PRG8000); /* .BANK(SPRITES) */
    UNK_CE = 0;
    UNK_CF = 0;
    const uint8_t frames = R(frameskip_this_frame);

    if (R(UNK_E7) & 0x40) {
        /* Camera shake: shift_x/shift_y form a pointer to x/y pairs. */
        const uint16_t ptr = (uint16_t)(R(shift_x) | (R(shift_y) << 8));
        uint8_t y = 0;
        for (int k = 0; k <= frames; k++) {
            UNK_CE = (uint8_t)(UNK_CE + cpu_read((uint16_t)(ptr + y))); y++;
            UNK_CF = (uint8_t)(UNK_CF + cpu_read((uint16_t)(ptr + y))); y++;
        }
        const uint16_t np = (uint16_t)(ptr + y);
        R(shift_x) = (uint8_t)np;
        R(shift_y) = (uint8_t)(np >> 8);
    } else {
        for (int k = 0; k <= frames; k++) {
            UNK_CE = (uint8_t)(UNK_CE + R(shift_x));
            UNK_CF = (uint8_t)(UNK_CF + R(shift_y));
        }
    }

    {   /* scroll_x and the nametable bit */
        const unsigned sum = (unsigned)R(scroll_x) + UNK_CE;
        const int carry = sum > 0xff;
        R(scroll_x) = (uint8_t)sum;
        if ((UNK_CE & 0x80) ? !carry : carry) R(ram_PPUCTRL) ^= 1;
    }
    {   /* scroll_y wraps at 240 */
        unsigned a;
        int carry;
        if (UNK_CF & 0x80) {
            a = (unsigned)UNK_CF + R(scroll_y);
            carry = a > 0xff;
        } else {
            a = (unsigned)UNK_CF + 0x10u + R(scroll_y);
            carry = a > 0xff;
        }
        a &= 0xff;
        if (!carry) a = (a + 0xf0) & 0xff;
        R(scroll_y) = (uint8_t)a;
    }

    R(oam_and_300_clear_flag) = (uint8_t)((R(oam_and_300_clear_flag) & 0x3f) ^ 0x20);
    current_sprite = 0;
    R(oam_set2_start) = 0;
    adder = 8;
    g_native_sprite_count = 0;

    uint8_t x = 16; /* first 4 OAM entries are reserved */
    int oam_full = 0;
    for (;;) {
        const uint8_t so = current_sprite;
        uint8_t count = SO(so, SO_COUNT_FLAGS) & 0x3f;
        if (count) {
            obj_count = count;
            oam_offset_scratch = x;
            const uint8_t slot_flags = SO(so, SO_OAM_SLOT) & 0xc0;
            SO(so, SO_OAM_SLOT) = (uint8_t)(slot_flags | (x >> 2));
            wip_velx = (uint8_t)(0 - UNK_CE);
            wip_vely = (uint8_t)(0 - UNK_CF);
            /* Running: Fixed: slowed NPCs move at walking pace. */
            const uint8_t sframes =
                (g_run_fixed_active && ((g_run_slow_sprites >> (so >> 3)) & 1)) ? 0 : frames;

            if (slot_flags & 0x40) {
                uint16_t ptr = (uint16_t)(SO(so, SO_XVEL) | (SO(so, SO_YVEL) << 8));
                uint8_t y = 0;
                for (int k = 0; k <= sframes; k++) {
                    wip_velx = (uint8_t)(wip_velx + cpu_read((uint16_t)(ptr + y))); y++;
                    wip_vely = (uint8_t)(wip_vely + cpu_read((uint16_t)(ptr + y))); y++;
                }
                ptr = (uint16_t)(ptr + y);
                SO(so, SO_XVEL) = (uint8_t)ptr;
                SO(so, SO_YVEL) = (uint8_t)(ptr >> 8);
            } else {
                for (int k = 0; k <= sframes; k++) {
                    wip_velx = (uint8_t)(wip_velx + SO(so, SO_XVEL));
                    wip_vely = (uint8_t)(wip_vely + SO(so, SO_YVEL));
                }
            }

            {   /* X position; crossing the 0/255 edge toggles the off-screen flag */
                const int neg = wip_velx & 0x80;
                const unsigned sum = (unsigned)wip_velx + SO(so, SO_X);
                const int carry = sum > 0xff;
                SO(so, SO_X) = wip_velx = (uint8_t)sum;
                if (neg ? !carry : carry) SO(so, SO_COUNT_FLAGS) ^= 0x80;
            }
            {
                const int neg = wip_vely & 0x80;
                const unsigned sum = (unsigned)wip_vely + SO(so, SO_Y);
                const int carry = sum > 0xff;
                SO(so, SO_Y) = wip_vely = (uint8_t)sum;
                if (neg ? !carry : carry) SO(so, SO_OAM_SLOT) ^= 0x80;
            }
            wip_value_x2 = SO(so, SO_COUNT_FLAGS) & 0x80;
            wip_value_y2 = SO(so, SO_OAM_SLOT) & 0x80;
            s_slot_pos_built[so >> 3][0] = (int16_t)(SO(so, SO_X) + (wip_value_x2 ? 256 : 0));
            s_slot_pos_built[so >> 3][1] = (int16_t)(SO(so, SO_Y) + (wip_value_y2 ? 256 : 0));
            s_slot_has_built[so >> 3] = 1;

            const uint16_t def = (uint16_t)(SO(so, SO_DEF) | (SO(so, SO_DEF + 1) << 8));
            const uint16_t tiles = cpu_read16(def);
            const uint8_t base_tile = cpu_read((uint16_t)(def + 2));
            spritedef_palettes = cpu_read((uint16_t)(def + 3));
            const int obj_x9 = wip_velx + (wip_value_x2 ? 256 : 0);
            const int obj_y9 = wip_vely + (wip_value_y2 ? 256 : 0);

            uint8_t y = 0;
            do {
                const uint8_t dx = cpu_read((uint16_t)(tiles + y));
                const uint8_t dy = cpu_read((uint16_t)(tiles + y + 1));
                const uint8_t rattr = cpu_read((uint16_t)(tiles + y + 2));
                const uint8_t rtile = cpu_read((uint16_t)(tiles + y + 3));
                uint8_t pal = spritedef_palettes;
                if (rattr & 1) pal >>= 2;
                if (rattr & 2) pal >>= 4;
                const uint8_t attr = (uint8_t)((rattr & 0xfc) | (pal & 3));
                const uint8_t tile = (uint8_t)(((attr & 0x10) ? base_tile : 0) + rtile);

                if (g_native_sprite_count < MAX_NATIVE_SPRITES) {
                    NativeSprite *n = &g_native_sprites[g_native_sprite_count++];
                    n->x = (int16_t)fold9(obj_x9 + dx);
                    n->y = (int16_t)fold9(obj_y9 + dy);
                    n->tile = tile;
                    n->attr = attr;
                    n->object = (uint8_t)(so >> 3);
                }

                if (!oam_full) {
                    unsigned sum = (unsigned)dx + wip_velx;
                    uint8_t a = (uint8_t)sum;
                    int off;
                    OAM(x + 3) = a;
                    a = (uint8_t)(((sum > 0xff) << 7) | (a >> 1));
                    if ((a ^ wip_value_x2) & 0x80) {
                        off = 1;
                    } else {
                        sum = (unsigned)dy + wip_vely;
                        a = (uint8_t)sum;
                        OAM(x + 0) = a;
                        a = (uint8_t)(((sum > 0xff) << 7) | (a >> 1));
                        a ^= wip_value_y2;
                        if (!(a & 0x80)) off = !(a < 0xf0);
                        else off = !(a >= 0xf9);
                    }
                    if (!off) {
                        spritetiles_attr = (uint8_t)(rattr & 0xfc);
                        OAM(x + 2) = attr;
                        OAM(x + 1) = tile;
                        x = (uint8_t)(x + 4);
                        if (!x) oam_full = 1; /* ClearOam_rts: OAM is full */
                    }
                }
                y = (uint8_t)(y + 4);
            } while (--obj_count);
        }

        /* Next SpriteObject: forwards through set 1, then set 2 in an
         * order that alternates each frame (flicker). */
        if (adder & 0x80) {
            current_sprite = (uint8_t)(current_sprite + adder);
            if (current_sprite < R(sprite_object_set2_start)) break;
        } else {
            current_sprite = (uint8_t)(current_sprite + adder);
            if (current_sprite == 0) break;
            if (current_sprite == R(sprite_object_set2_start)) {
                R(oam_set2_start) = x;
                if (!(R(oam_and_300_clear_flag) & 0x20)) {
                    current_sprite = 0xf8;
                    adder = 0xf8;
                }
            }
        }
    }
    if (!oam_full) ClearOam(x);
}

/* ------------------------------------------------------------------ */
/* NMI command queue                                                   */

#define Q(i) g_ram[RAM_nmi_queue + (uint8_t)(i)]

static uint8_t NMI_WritePPUBytes(uint8_t y) {
    y++;
    uint8_t count = Q(y);
    y++;
    const uint8_t hi = Q(y);
    y++;
    ppu_set_addr((uint16_t)((hi << 8) | Q(y)));
    y++;
    for (unsigned i = 0; i < count; i++) { ppu_write(Q(y)); y++; }
    g_ram[0xC3] = (uint8_t)(count >> 3); /* ppu_byte_count scratch */
    return y;
}

static uint8_t nmi_process_commands(uint8_t y) {
    for (;;) {
        const uint8_t cmd = Q(y);
        if (cmd == 0) { R(new_animation_timer) = 0; return y; }
        if (cmd & 0x80) {
            Q(y) = cmd & 0x7f;
            if (!Q(y)) R(new_animation_timer) = 0;
            return y;
        }
        switch (cmd) {
        case 1: y++; break;
        case 2: y++; y = (uint8_t)(y + Q(y) + 1); break;
        case 3: y++; y = Q(y); break;
        case 4:
            ppu_set_addr(0x3f00);
            for (int i = 0; i < 32; i++) ppu_write(g_ram[RAM_palette_queue + i]);
            ppu_set_addr(0);
            y++;
            break;
        case 5:
            do { y = NMI_WritePPUBytes(y); } while (Q(y) == 5);
            break;
        case 6:
            g_hw.ppu_ctrl = R(ram_PPUCTRL) | 4;
            do { y = NMI_WritePPUBytes(y); } while (Q(y) == 6);
            g_hw.ppu_ctrl = R(ram_PPUCTRL);
            break;
        case 7: {
            y++;
            uint8_t n = Q(y);
            y++;
            do {
                ppu_set_addr((uint16_t)((Q(y) << 8) | Q(y + 1)));
                ppu_write(Q(y + 2));
                y = (uint8_t)(y + 3);
            } while (--n);
        } break;
        case 8: {
            y++;
            uint8_t n = Q(y);
            y++;
            ppu_set_addr((uint16_t)((Q(y) << 8) | Q(y + 1)));
            y = (uint8_t)(y + 2);
            const uint8_t v = Q(y);
            y++;
            do { ppu_write(v); } while (--n);
        } break;
        case 9: {
            y++;
            uint8_t n = Q(y);
            y++;
            ppu_set_addr((uint16_t)((Q(y) << 8) | Q(y + 1)));
            y = (uint8_t)(y + 2);
            (void)ppu_read();
            do { Q(y) = ppu_read(); y++; } while (--n);
        } break;
        case 10: { /* NMI_PPUReadText (US) */
            const uint8_t mode = R(bankswitch_mode);
            const uint8_t save18 = g_ram[RAM_current_banks + BANK_CHR1800];
            const uint8_t save1c = g_ram[RAM_current_banks + BANK_CHR1C00];
            y++;
            const uint8_t bank = Q(y);
            bank_swap(bank, BANK_CHR1800);
            bank_swap((uint8_t)(bank + 1), BANK_CHR1C00);
            y++;
            ppu_set_addr((uint16_t)((Q(y) << 8) | Q(y + 1)));
            y = (uint8_t)(y + 2);
            (void)ppu_read();
            /* MOTHER Restored reads $50 bytes (longer lines). */
            const int n = mod_on(MOD_RESTORED_TRANSLATION) ? 0x50 : 0x40;
            for (int i = 0; i < n; i++) g_ram[RAM_text_data_buffer + i] = ppu_read();
            bank_swap(save1c, BANK_CHR1C00);
            bank_swap(save18, BANK_CHR1800);
            R(bankswitch_mode) = mode;
        } break;
        default:
            fprintf(stderr, "[nmi] bad command %02X at %02X\n", cmd, y);
            R(new_animation_timer) = 0;
            return y;
        }
    }
}

/* ------------------------------------------------------------------ */
/* Raster interrupts                                                   */

IrqSplit g_irq_splits[IRQ_MAX_SPLITS];
IrqSplit g_irq_span;
int g_irq_split_count;
static int32_t s_irq_vaddr = -1;
void irq_write_ppuaddr(uint16_t v) { s_irq_vaddr = v & 0x7fff; }
uint8_t g_frame_chr[6];
int g_music_hold;
int g_fast_forward;
uint32_t g_real_quarters;

/* The frame's IRQ handlers (IrqHandler / GotoIRQPointer), run in order as
 * the scanlines they were scheduled for pass. Each handler may change CHR
 * banks and the MMC3 latch; the renderer applies the banks from the
 * recorded scanline on. The first IRQ takes effect irq_count lines into
 * the frame, each later one (latch + 1) lines after the previous. */
static void run_irq_chain(void) {
    memcpy(g_frame_chr, g_hw.bank, sizeof(g_frame_chr));
    g_irq_split_count = 0;
    if (!R(irq_latch)) return;
    int line = R(irq_latch);
    for (int guard = 0; guard < 32; guard++) {
        const uint8_t x = R(irq_index);
        const uint16_t target = (uint16_t)((g_ram[RAM_irq_pointers + x] | (g_ram[RAM_irq_pointers + x + 1] << 8)) + 1);
        const uint8_t mode = R(bankswitch_mode);
        g_irq_span.span_n = 0;
        call_routine(target);
        R(bankswitch_mode) = mode;
        if (g_irq_split_count < IRQ_MAX_SPLITS) {
            IrqSplit *sp = &g_irq_splits[g_irq_split_count++];
            *sp = g_irq_span;
            sp->scanline = line;
            for (int i = 0; i < 6; i++) sp->chr[i] = g_hw.bank[i];
            sp->vaddr = s_irq_vaddr;
        }
        s_irq_vaddr = -1;
        const uint8_t nx = (uint8_t)(x + 2);
        R(irq_index) = nx;
        if (!g_ram[RAM_irq_pointers + nx + 1]) { R(irq_latch) = 0; return; }
        line += g_hw.irq_reload + 1;
        if (line >= 240) { R(irq_latch) = 0; return; }
    }
    R(irq_latch) = 0;
}

static void ReadPads(void) {
    const uint8_t now[2] = { g_nmi_pad1, g_nmi_pad2 };
    for (int x = 1; x >= 0; x--) {
        const uint8_t hold = g_ram[RAM_pad1_hold + x];
        g_ram[RAM_pad1_press + x] = (uint8_t)((now[x] ^ hold) & now[x]);
        g_ram[RAM_pad1_hold + x] = now[x];
    }
    g_run_presses |= g_ram[RAM_pad1_press] & 0x70; /* Run button: Toggle (run.h) */
}

static void TickDadCallTimer(void) {
    if (R(pad1_press)) {
        R(dad_call_input_timer) = 0;
    } else if (R(dad_call_input_timer) >= 42) {
        return;
    }
    if (++g_ram[RAM_dad_call_timer]) return;
    R(dad_call_input_timer)++;
    if (++g_ram[RAM_dad_call_timer + 1]) return;
    g_ram[RAM_dad_call_timer + 2]++;
}

static void BankswitchMusic(void) {
    /* VER_JP: always .BANK(Music_Tick); US: music_bank (the credits move it). */
    bank_swap(VER_JP ? BANK_Music_Tick : R(music_bank), BANK_PRG8000);
    bank_swap(0x1d, BANK_PRGA000); /* .BANK(Music_Tick)+1 */
}

/* The NMI's music step on its own (BankswitchMusic, Music_Tick, banks put
 * back), for while the port's Settings pause the game: the music and the
 * menus' sound effects play on, nothing else runs. */
void nmi_music_only(void) {
    const uint8_t mode = R(bankswitch_mode);
    const uint8_t prg8 = g_ram[RAM_current_banks + BANK_PRG8000];
    const uint8_t prga = g_ram[RAM_current_banks + BANK_PRGA000];
    BankswitchMusic();
    Music_Tick();
    bank_swap(prga, BANK_PRGA000);
    bank_swap(prg8, BANK_PRG8000);
    R(bankswitch_mode) = mode;
}

void nmi_handler(void) {
    apu_trace_frame();
    g_margin_frame++;
    memcpy(g_hw.oam, &g_ram[RAM_shadow_oam], 256);
    memcpy(g_native_sprites_shown, g_native_sprites, sizeof(NativeSprite) * (size_t)g_native_sprite_count);
    g_native_sprites_shown_count = g_native_sprite_count;
    memcpy(g_sprite_slot_obj, s_slot_obj_built, sizeof(g_sprite_slot_obj));
    memcpy(g_sprite_slot_pos, s_slot_pos_built, sizeof(g_sprite_slot_pos));
    memcpy(g_sprite_slot_has_pos, s_slot_has_built, sizeof(g_sprite_slot_has_pos));

    uint8_t y = R(nmi_data_offset);
    int process;
    if (R(current_animation_timer)) {
        process = R(new_animation_timer) != 0;
    } else if (R(new_animation_timer)) {
        R(current_animation_timer) = R(new_animation_timer) & 0x7f;
        process = 1;
    } else {
        process = 0;
    }
    if (process) y = nmi_process_commands(y);

    /* NMI_Schedule_IRQs: the raster split list starts over this frame. */
    if (R(irq_count)) {
        g_hw.irq_reload = R(irq_count);
        R(irq_latch) = R(irq_count);
        R(irq_index) = 0;
    }
    g_hw.scroll_x = R(scroll_x);
    g_hw.scroll_y = R(scroll_y);
    g_hw.ppu_ctrl = R(ram_PPUCTRL);
    g_hw.ppu_mask = R(ram_PPUMASK);
    R(nmi_data_offset) = y;

    const uint8_t mode = R(bankswitch_mode);
    const uint8_t prg8 = g_ram[RAM_current_banks + BANK_PRG8000];
    const uint8_t prga = g_ram[RAM_current_banks + BANK_PRGA000];

    if (R(melody_timer) && !VER_JP) {
        /* The melody shimmer (US only): the map's tile banks cycle every 2 frames;
         * Reduce flashing (port option): every 32 frames. */
        const uint8_t b = (uint8_t)(((R(melody_timer) >> (g_config.reduce_flashing ? 5 : 1)) & 3) | 0x44);
        bank_swap(b, BANK_CHR1000);
        bank_swap(b, BANK_CHR1400);
        R(melody_timer)--;
    }
    /* Fast-forward (port): the sound driver runs once per real frame, not
     * per game frame, so the sound keeps its speed and pitch. */
    if (!g_music_hold) {
        BankswitchMusic();
        Music_Tick();
    }

    if (!(R(oam_and_300_clear_flag) & 0x80)) {
        R(frameskip_this_frame) = R(UNK_E7) & 0x3f;
        if (!R(current_animation_timer)) {
            FlickerSpritesInSet2();
        } else {
            const uint8_t cur = R(current_animation_timer);
            const uint8_t fs = R(frameskip_this_frame);
            if (cur < (unsigned)fs + 1) {
                R(frameskip_this_frame) = (uint8_t)(cur - 1);
                R(current_animation_timer) = 0;
            } else {
                R(current_animation_timer) = (uint8_t)(cur - fs - 1);
            }
            SpriteObjectsToOam();
        }
    }

    bank_swap(prga, BANK_PRGA000);
    bank_swap(prg8, BANK_PRG8000);
    R(bankswitch_mode) = mode;

    ReadPads();
    R(pad1_forced) |= R(pad1_press);
    R(pad2_forced) |= R(pad2_press);
    TickDadCallTimer();

    if (R(post_nmi_callback))
        call_routine((uint16_t)(g_ram[RAM_post_nmi_callback + 1] | (g_ram[RAM_post_nmi_callback + 2] << 8)));

    run_irq_chain();
}

/* Waste12Cycles: the US menu "IRQ" (a timing filler). */
void Waste12Cycles(void) { g_ram[0x100] = 0x0f; }
