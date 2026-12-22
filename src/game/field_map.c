/* Map sectors, the map ring cache and field scrolling (constant.asm,
 * GetScreenMapData .. B30_155d). The ring cache at $6000-$65FF holds the
 * metatiles, palettes and object occupancy around the player; collision
 * reads it, so it is ported exactly. Writing the nametables is not ported:
 * the native renderer draws the field straight from the map. */
#include "game/port.h"
#include "mods/mods.h"
#include "game/field.h"
#include "game/visible_enemies.h"
#include "game/ui_layer.h"

uint8_t GetMetaSaveA(uint8_t a) {
    return g_wram[CPU_starting_sram - 0x6000 + (a & 0x3f)];
}

/* UNK_AC / UNK_AA must be set. Maps the sector's bank at $A000 and points
 * map_tmp_ptr at its 4-byte record. */
void GetCurrentSector(void) {
    const uint8_t ac1 = Z1(UNK_AC);
    Z(UNK_94) = (uint8_t)((ac1 >> 4) & 0x0e);
    BANK_SWAP(Z(UNK_94) | 1, BANK_PRGA000);
    const uint8_t hi = (uint8_t)(((ac1 >> 2) & 7) + 0xb8);
    Z(map_tmp_ptr) = Z1(UNK_AA) & 0xfc;
    Z1(map_tmp_ptr) = hi;
}

void GetCurrentSectorPalette(void) {
    GetCurrentSector();
    Z(map_current_palette) = ind_rd(RAM_map_tmp_ptr, 0) & 0x3f;
}

void SwapPatternTables(void) {
    Z1(UNK_AA) = (uint8_t)(Z1(player_x) + 2);
    {
        const uint16_t y = (uint16_t)(ZW(player_y) + 0x1c0);
        ZW_SET(UNK_AC, y);
    }
    GetCurrentSector();

    if ((ind_rd(RAM_map_tmp_ptr, 0) & 0x3f) != Z(map_current_palette)) {
        const uint8_t a = Z(map_meta_nulltilesetchr);
        BANK_SWAP(a, BANK_CHR1400);
        Z(map_tileset_2) = a;
        Z(map_tileset_2_lobits) = a & 3;
        return;
    }

    uint8_t a = Z(is_tank);
    int load_area_chr = 1;
    if (a) {
        if (!(a & 0x80)) {
            BANK_SWAP(a, BANK_CHR0800);
        } else {
            Z(is_tank) = a & 0x7f;
        }
        load_area_chr = 0;
    }
    if (load_area_chr) {
        const uint8_t area = ind_rd(RAM_map_tmp_ptr, 1) & 0x3f;
        Z(map_area) = area;
        a = fixed_rd((uint16_t)(CPU_AREA_CHR_TABLE + area));
        if (a) BANK_SWAP(a, BANK_CHR0800);
    }

    a = ind_rd(RAM_map_tmp_ptr, 2) & 0x3f;
    BANK_SWAP(a, BANK_CHR1000);
    Z(map_tileset_1) = a;
    Z(map_tileset_1_lobits) = a & 3;
    a = ind_rd(RAM_map_tmp_ptr, 3) & 0x3f;
    BANK_SWAP(a, BANK_CHR1400);
    Z(map_tileset_2) = a;
    Z(map_tileset_2_lobits) = a & 3;
}

/* B30_155d: ring index UNK_A1 and the ring pointers for UNK_AA/UNK_AC. */
void B30_155d(void) {
    uint8_t a3 = Z1(UNK_AA) & 7;
    uint8_t a = Z(UNK_AA);
    int c;
    c = a3 & 1; a3 >>= 1; a = (uint8_t)((a >> 1) | (c << 7));
    c = a3 & 1; a3 >>= 1; a = (uint8_t)((a >> 1) | (c << 7));
    a = (uint8_t)(a >> 2);
    uint8_t a1 = a | Z(UNK_AC);
    a = Z1(UNK_AC);
    c = a & 1; a >>= 1; a1 = (uint8_t)((a1 >> 1) | (c << 7));
    c = a & 1; a >>= 1; a1 = (uint8_t)((a1 >> 1) | (c << 7));
    Z(UNK_A1) = a1;
    Z(UNK_A2) = 0;
    Z(UNK_A4) = 0;
    Z(UNK_A6) = 0;
    a3 = (uint8_t)(a3 + 0x60);
    Z(UNK_A3) = a3;
    Z(UNK_A5) = (uint8_t)(a3 + 2);
    Z1(UNK_A6) = (uint8_t)(a3 + 4);
}

static void Draw_CurrentChunk_loop(int from_new_chunk);

/* Draw_NewChunk / Draw_CurrentChunk: write UNK_A8 cells of metatile,
 * palette and cleared occupancy into the ring, stepping by UNK_AE. */
void Draw_NewChunk(void) { Draw_CurrentChunk_loop(1); }

static void Draw_CurrentChunk_loop(int new_chunk) {
    for (;;) {
        if (new_chunk) {
            GetCurrentSector();
            uint8_t chunk;
            if ((ind_rd(RAM_map_tmp_ptr, 0) & 0x3f) != Z(map_current_palette)) {
                chunk = Z(map_meta_nullchunk);
            } else {
                BANK_SWAP(Z(UNK_94), BANK_PRG8000);
                Z(map_tmp_ptr) = Z1(UNK_AA);
                Z1(map_tmp_ptr) = (uint8_t)((Z1(UNK_AC) & 0x1f) + 0x80);
                chunk = ind_rd(RAM_map_tmp_ptr, 0);
                if (chunk & 0x80) chunk = GetMetaSaveA(chunk);
            }
            Z(UNK_97) = (uint8_t)((chunk & 0x40) << 1);
            Z(UNK_96) = (uint8_t)(Z(UNK_97) >> 2);
            const uint8_t lob = Z(UNK_96) ? Z(map_tileset_2_lobits) : Z(map_tileset_1_lobits);
            const uint8_t lo = (uint8_t)(chunk << 4);
            const uint8_t hi = (uint8_t)((lob << 2) | ((chunk >> 4) & 3));
            Z(map_tmp_ptr) = lo;
            Z(UNK_8A) = lo;
            Z1(map_tmp_ptr) = (uint8_t)(hi + 0x80 + Z(UNK_96));
            Z1(UNK_8A) = (uint8_t)(Z1(map_tmp_ptr) + 0x10);
            BANK_SWAP((Z(map_tileset_1) >> 1) | 1, BANK_PRG8000);
            BANK_SWAP((Z(map_tileset_2) >> 1) | 1, BANK_PRGA000);
        }

        /* Draw_CurrentChunk */
        const uint8_t cell = (uint8_t)(((Z(UNK_AA) >> 2) | Z(UNK_AC)) >> 4);
        const uint8_t tile = ind_rd(RAM_map_tmp_ptr, cell) ^ Z(UNK_97);
        ind_wr(RAM_UNK_A2, Z(UNK_A1), tile);
        const uint8_t p = ind_rd(RAM_UNK_8A, cell) & 0xc0;
        ind_wr(RAM_UNK_A4, Z(UNK_A1), (uint8_t)(p | (p >> 2) | (p >> 4) | (p >> 6)));
        ind_wr(RAM_UNK_A6, Z(UNK_A1), 0);
        Z(UNK_90) = p;

        if (--Z(UNK_A8) == 0) return;

        if (Z(UNK_AE)) {
            Z(UNK_A1)++;
            const unsigned sum = (unsigned)Z(UNK_AE) + Z(UNK_AA);
            Z(UNK_AA) = (uint8_t)sum;
            if (sum <= 0xff) { new_chunk = 0; continue; }
            Z1(UNK_AA)++;
            if (Z1(UNK_AA) & 3) { new_chunk = 1; continue; }
            Z(UNK_A1) = (uint8_t)(Z(UNK_A1) - 0x10);
            Z(UNK_A3) ^= 1;
            Z(UNK_A5) = (uint8_t)(Z(UNK_A3) + 2);
            Z1(UNK_A6) = (uint8_t)(Z(UNK_A5) + 2);
            new_chunk = 1;
            continue;
        }
        if (!Z1(UNK_AE)) return;
        Z(UNK_A1) = (uint8_t)(Z(UNK_A1) + 0x10);
        const unsigned sum = (unsigned)Z1(UNK_AE) + Z(UNK_AC);
        Z(UNK_AC) = (uint8_t)sum;
        if (sum <= 0xff) { new_chunk = 0; continue; }
        Z1(UNK_AC)++;
        new_chunk = 1;
    }
}

void B30_111d(void) {
    B30_155d();
    Draw_NewChunk();
}

/* Widescreen: extra map cells kept live on each side of the original
 * 256-pixel view. Set when a map is entered (GetScreenMapData) and fixed
 * until the next one, since the ring cache is built for it. 0 = original. */
uint8_t g_ws_extra_cells;
uint8_t g_ws_requested_cells;

/* B30_10c4: stream one edge of the ring for scroll direction (a & 6). */
static void B30_10c4(uint8_t a) {
    const uint16_t t = (uint16_t)(CPU_B30_10fd + ((a & 6) << 2));
    uint16_t dx = cpu_read16(t);
    uint8_t len = fixed_rd((uint16_t)(t + 6));
    const uint16_t e = (uint16_t)(g_ws_extra_cells * 0x40);
    if (e) {
        /* Rows start further left and are longer; columns sit further out. */
        if (len == 0x13) { dx = (uint16_t)(dx - e); len = (uint8_t)(len + 2 * g_ws_extra_cells); }
        else if (dx == 0x0440) dx = (uint16_t)(dx + e);
        else dx = (uint16_t)(dx - e);
    }
    ZW_SET(UNK_AA, (uint16_t)((ZW(player_x) & 0xffc0) + dx));
    ZW_SET(UNK_AC, (uint16_t)((ZW(player_y) & 0xffc0) + cpu_read16((uint16_t)(t + 2))));
    Z(UNK_AE) = fixed_rd((uint16_t)(t + 4));
    Z1(UNK_AE) = fixed_rd((uint16_t)(t + 5));
    Z(UNK_A8) = len;
    B30_111d();
}

void B30_10b1(void) {
    SwapPatternTables();
    const uint8_t a0 = Z(UNK_A0);
    if (a0 & 0x80) return;
    B30_10c4(a0);
    if (a0 & 1) B30_10c4((uint8_t)(((a0 >> 1) + 1) << 1));
}

/* B30_109e: field scroll target from player_x. */
void B30_109e(void) {
    uint8_t nt = Z1(player_x) & 7;
    uint8_t a = Z(player_x) & 0xc0;
    int c;
    c = nt & 1; nt >>= 1; a = (uint8_t)((a >> 1) | (c << 7));
    c = nt & 1; nt >>= 1; a = (uint8_t)((a >> 1) | (c << 7));
    g_ram[RAM_UNK_1c + 2] = nt;
    Z(UNK_1c) = a;
}

/* B30_105e: move the player one step in direction UNK_A0 and advance the
 * vertical scroll target. */
void B30_105e(void) {
    const uint8_t a0 = Z(UNK_A0);
    if (a0 & 0x80) return;
    const uint16_t t = (uint16_t)(CPU_xy_unknown + (uint8_t)(a0 << 3));
    ZW_SET(player_x, ZW(player_x) + cpu_read16(t));
    ZW_SET(player_y, ZW(player_y) + cpu_read16((uint16_t)(t + 2)));
    const uint8_t dy = fixed_rd((uint16_t)(t + 2));
    if (dy) {
        uint8_t v = g_ram[RAM_UNK_1c + 1];
        unsigned s;
        if (dy & 0x80) {
            s = (unsigned)v + 0xf0;
            v = (uint8_t)s;
            if (s <= 0xff) v = (uint8_t)(v + 0xf0);
        } else {
            s = (unsigned)v + 0x20;
            v = (uint8_t)s;
            if (s <= 0xff) v = (uint8_t)(v + 0xf0);
        }
        g_ram[RAM_UNK_1c + 1] = v;
    }
    B30_109e();
}

void GetScreenMapData(void) {
    g_ws_extra_cells = g_ws_requested_cells > 6 ? 6 : g_ws_requested_cells;
    InitPartyObjects();
    BANK_SWAP(0x14, BANK_PRG8000); /* .BANK(Map_Palettes) */
    const uint16_t pal = (uint16_t)(CPU_Map_Palettes + (Z(map_current_palette) & 0x3f) * 16);
    ZW_SET(map_tmp_ptr, pal);
    PpuSync();
    for (int y = 15; y >= 0; y--) {
        uint8_t v = cpu_read((uint16_t)(pal + y));
        if (v & 0x80) v = GetMetaSaveA(v);
        g_ram[RAM_palette_queue + y] = v;
    }
    for (int y = 15; y >= 0; y--)
        g_ram[RAM_palette_queue + 0x10 + y] = fixed_rd((uint16_t)(CPU_Field_Sprite_Palette + y));
    Z(map_meta_nulltilesetchr) = g_ram[RAM_palette_queue + 0x0c];
    Z(map_meta_nullchunk) = g_ram[RAM_palette_queue + 0x0e];
    g_ram[RAM_palette_queue + 0x0c] = 0x0f;
    g_ram[RAM_palette_queue + 0x0e] = 0x30;
    SwapPatternTables();

    ZW_SET(UNK_AC, ZW(player_y) & 0xffc0);
    ZW_SET(UNK_AE, 0x0040);
    Z(UNK_9B) = 0x10;
    for (;;) {
        ZW_SET(UNK_AA, (uint16_t)((ZW(player_x) & 0xffc0) - 0x40 - g_ws_extra_cells * 0x40));
        Z(UNK_A8) = (uint8_t)(0x13 + 2 * g_ws_extra_cells);
        B30_111d();
        if (--Z(UNK_9B) == 0) break;
        ZW_SET(UNK_AC, ZW(UNK_AC) + 0x40);
    }
    B30_109e();
    /* An empty NMI queue with a one-frame timer. */
    g_ram[RAM_nmi_queue] = 0;
    g_ram[RAM_nmi_queue + 1] = 64;
    g_ram[RAM_nmi_queue + 4 + 64] = 0;
    Z(nmi_data_offset) = 0;
    Z(new_animation_timer) = 0x80;
    /* @B30_0f92 tail: reset the vertical scroll target and initialise
     * every object of the area (this also clears door/stairs touches). */
    Z1(UNK_1c) = 0;
    B30_1d72();
}

/* STORE_COORDINATES: present the field at the stored scroll target. The
 * original redraws the visible nametable over 15 frames; here the field is
 * drawn natively, so those frames only clear anything the UI drew. */
void STORE_COORDINATES(void) {
    PpuSync();
    const uint8_t sx = Z(UNK_1c) | 8;
    const uint8_t sy = g_ram[RAM_UNK_1c + 1];
    Z(ram_PPUCTRL) = (uint8_t)((Z(ram_PPUCTRL) & 0xfc) | g_ram[RAM_UNK_1c + 2]);
    Z(scroll_x) = sx;
    Z(scroll_y) = sy;
    Z1(UNK_98) = sy;
    ZW_SET(UNK_AC, (uint16_t)((ZW(player_y) & 0xffc0) + 0x380));
    ui_layer_clear();

    Z(UNK_9B) = 0x0f;
    for (;;) {
        PpuSync();
        g_ram[RAM_nmi_queue] = 0;
        Z(nmi_data_offset) = 0;
        Z(new_animation_timer) = 0x80;
        if (--Z(UNK_9B) == 0) break;
        /* SUPRESS_INPUT: wait out any raster split before continuing. */
        while (g_ram[RT_ON() ? RAM_new_animation_timer : RAM_irq_latch]) sched_wait_frame();
        g_ram[RAM_palette_backup + 0x1e + (uint8_t)(Z(UNK_9B) << 1)] = 0x25;
        ZW_SET(UNK_AC, ZW(UNK_AC) - 0x40);
    }
    PpuSync();
    SwapPatternTables();
    g_ram[RAM_nmi_queue] = 4; /* UPDATE_PALETTE */
    g_ram[RAM_nmi_queue + 1] = 0;
    Z(nmi_data_offset) = 0;
    Z(new_animation_timer) = 0x80;
    Z(UNK_A0) = 0x88;
    Z(irq_count) = 0;
    Z(pad1_forced) = 0;
}

/* B30_1232 / B30_121c stream a row or column of nametable for the step.
 * Natively drawn, so they only keep the original's wait. Returns the NMI
 * queue end offset (empty). */
uint8_t B30_1232(void) {
    while (Z(new_animation_timer)) sched_wait_frame();
    return 0;
}
uint8_t B30_121c(void) { return B30_1232(); }
