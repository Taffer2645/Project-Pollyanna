#include "gfx/render.h"
#include "gfx/options_menu.h"
#include "mods/scripting.h"
#include "game/visible_enemies.h"
#include "game/field.h"
#include "platform/video.h"
#include "gfx/smooth.h"
#include "game/map.h"
#include "game/state.h"
#include "game/ui_layer.h"
#include "game/margin_npcs.h"
#include "game/menu.h"
#include "game/field.h"
#include "engine/hw.h"
#include "engine/nmi.h"
#include "rom/rom.h"
#include "platform/config.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

Framebuffer g_fb;
DrawTarget g_dst;

/* 1 where the background drew a non-zero colour (for sprite priority). */
static uint8_t s_bg_opaque[FB_MAX_W * FB_H];

/* Smooth motion: two recorded frames (see smooth.h). */
int g_smooth_capture;
static SmFrame s_sm[2];
static int s_sm_cur;        /* the latest recorded frame */
static SmFrame *s_rec;      /* being recorded, or NULL */
static uint8_t s_layer_op[SM_FIELD_W * SM_FIELD_H];
static int s_nt_cells;      /* window cells drawn over the field */

const SmFrame *smooth_cur(void) { return &s_sm[s_sm_cur]; }
const SmFrame *smooth_prev(void) { return &s_sm[s_sm_cur ^ 1]; }
unsigned g_sm_stats[SMS_COUNT];
void smooth_invalidate(void) {
    if (s_sm[s_sm_cur].ok) g_sm_stats[SMS_OVERLAY]++;
    s_sm[s_sm_cur].ok = 0;
}

/* Where the field is drawn: the frame, or the smooth-motion layer. */
static uint32_t *s_t_px;
static uint8_t *s_t_op;
static int s_t_w, s_t_h, s_t_stride;

static void target_frame(void) {
    s_t_px = g_fb.px; s_t_op = s_bg_opaque;
    s_t_w = g_fb.w; s_t_h = g_fb.h; s_t_stride = g_fb.w;
}

static void target_layer(SmFrame *f) {
    s_t_px = f->field; s_t_op = s_layer_op;
    s_t_w = g_fb.w + 2 * SM_MARGIN; s_t_h = FB_H + 2 * SM_MARGIN; s_t_stride = SM_FIELD_W;
}

static uint32_t pal_rgb(int idx) {
    idx &= 31;
    if ((idx & 3) == 0) idx = 0; /* colour 0 of every palette is the backdrop */
    /* PPUMASK bit 0: greyscale (the PPU keeps only the colour's row). */
    const uint8_t c = (uint8_t)(g_hw.palette[idx] & ((g_hw.ppu_mask & 1) ? 0x30 : 0x3f));
    return g_nes_rgb[c];
}

static void draw_bg_tile_bytes(const uint8_t *lo, const uint8_t *hi, int pal, int sx, int sy,
                               int clip_x0, int clip_x1) {
    uint32_t c[4] = { pal_rgb(0), pal_rgb(pal * 4 + 1), pal_rgb(pal * 4 + 2), pal_rgb(pal * 4 + 3) };
    for (int row = 0; row < 8; row++) {
        const int y = sy + row;
        if (y < 0 || y >= s_t_h) continue;
        uint32_t *dst = &s_t_px[y * s_t_stride];
        uint8_t *op = &s_t_op[y * s_t_stride];
        for (int col = 0; col < 8; col++) {
            const int x = sx + col;
            if (x < clip_x0 || x >= clip_x1) continue;
            const int b = 7 - col;
            const int ci = ((lo[row] >> b) & 1) | (((hi[row] >> b) & 1) << 1);
            dst[x] = c[ci];
            op[x] = ci != 0;
        }
    }
}

static void fill_black(int sx, int sy) {
    for (int y = sy < 0 ? 0 : sy; y < sy + 8 && y < s_t_h; y++)
        for (int x = sx < 0 ? 0 : sx; x < sx + 8 && x < s_t_w; x++) {
            s_t_px[y * s_t_stride + x] = g_nes_rgb[0x0f];
            s_t_op[y * s_t_stride + x] = 0;
        }
}

/* The margins around a sector with no null chunk continue the sector,
 * a grid of 32x32 tiles. Each margin row is the sector's row wrapped
 * around, kept whole: a tile the sector always follows with the same tile
 * (the left half of the Queen Mary stage's pillars) brings that tile, and
 * a tile always preceded by one tile is not shown without it (the most
 * common tile after its neighbour takes its place). The left margin is
 * the same, mirrored. */
#define SEAM_COLS 64
typedef struct {
    uint16_t key[32][32];                      /* tile | slot << 6 | palette << 7 */
    uint16_t side[2][32][SEAM_COLS];           /* the source (row << 5 | column) of each margin tile */
} SectorSeam;

static void seam_build(SectorSeam *g, uint16_t sx0, uint16_t sy0) {
    for (int r = 0; r < 32; r++)
        for (int c = 0; c < 32; c++) {
            const MapTile t = map_tile_at((uint16_t)(sx0 + c * 32), (uint16_t)(sy0 + r * 32));
            g->key[r][c] = (uint16_t)(t.tile | t.slot << 6 | t.palette << 7);
        }
    for (int dir = 0; dir < 2; dir++) {
        /* dir 0: the right margin, 1: the left. The neighbour that follows
         * (in the margin's direction) and precedes each tile: 0xffff none
         * yet, 0xfffe more than one. */
        static uint16_t next[512], prev[512];
        memset(next, 0xff, sizeof next);
        memset(prev, 0xff, sizeof prev);
        for (int r = 0; r < 32; r++)
            for (int c = 0; c < 31; c++) {
                const uint16_t a = g->key[r][dir ? c + 1 : c], b = g->key[r][dir ? c : c + 1];
                next[a] = next[a] == 0xffff || next[a] == b ? b : 0xfffe;
                prev[b] = prev[b] == 0xffff || prev[b] == a ? a : 0xfffe;
            }
        for (int r = 0; r < 32; r++) {
            int lr = r, lc = dir ? 0 : 31; /* the source of the tile before */
            for (int m = 0; m < SEAM_COLS; m++) {
                const uint16_t lk = g->key[lr][lc];
                int sr = r, sc = dir ? 31 - (m & 31) : (m & 31); /* the row wrapped around */
                const uint16_t k = g->key[sr][sc];
                if (next[lk] < 0xfffe && next[lk] != k) {
                    /* Complete the tile before: an occurrence of it with
                     * its successor, in this row first. */
                    for (int i = 0, found = 0; i < 32 && !found; i++)
                        for (int c = 0; c < 32 && !found; c++)
                            if (g->key[(r + i) & 31][c] == next[lk]) { sr = (r + i) & 31; sc = c; found = 1; }
                } else if (prev[k] < 0xfffe && prev[k] != lk) {
                    /* Not half of something: the commonest tile after the
                     * tile before, in this row. */
                    int best = -1, bn = 0;
                    for (int c = 0; c < 31; c++) {
                        const int a = dir ? c + 1 : c, b = dir ? c : c + 1;
                        if (g->key[r][a] != lk || (prev[g->key[r][b]] < 0xfffe && g->key[r][b] != next[lk])) continue;
                        int n = 0;
                        for (int d = 0; d < 31; d++)
                            n += g->key[r][dir ? d + 1 : d] == lk && g->key[r][dir ? d : d + 1] == g->key[r][b];
                        if (n > bn) { bn = n; best = b; }
                    }
                    if (best >= 0) sc = best;
                }
                g->side[dir][r][m] = (uint16_t)(sr << 5 | sc);
                lr = sr; lc = sc;
            }
        }
    }
}

static uint16_t edge_row(uint16_t w, uint16_t s0) {
    const int d = (int16_t)(uint16_t)(w - s0);
    if (d < 0) return (uint16_t)(s0 + (d & 0xff));
    if (d >= 0x400) return (uint16_t)(s0 + 0x300 + (d & 0xff));
    return w;
}

/* ------------------------------------------------------------------ */
/* Field                                                               */

static int wrapped_delta(int actual, int expected, int mod) {
    int d = actual - expected;
    while (d >= mod / 2) d -= mod;
    while (d < -mod / 2) d += mod;
    return d;
}

/* World position of the top-left of the 256-wide view. The game scrolls
 * the nametable toward the field target ($1C-$1E) over each step; the
 * distance still to go is the camera's offset from the player position. */
static int field_camera(uint16_t *cam_x, uint16_t *cam_y) {
    const int expected_x = (g_ram[RAM_UNK_1c] | 0x08) | ((g_ram[RAM_UNK_1c + 2] & 1) << 8);
    const int expected_y = g_ram[RAM_UNK_1c + 1] % 240;
    const int actual_x = g_hw.scroll_x | ((g_hw.ppu_ctrl & 1) << 8);
    const int actual_y = g_hw.scroll_y % 240;
    const int dx = wrapped_delta(actual_x, expected_x, 512);
    const int dy = wrapped_delta(actual_y, expected_y, 240);
    if (dx < -64 || dx > 64 || dy < -64 || dy > 64) return 0;
    *cam_x = (uint16_t)(rd16(RAM_player_x) + 0x20 + dx * 4);
    *cam_y = (uint16_t)(rd16(RAM_player_y) + dy * 4);
    return 1;
}

static void render_field(uint16_t cam_x, uint16_t cam_y) {
    const int ox = (cam_x & 31) >> 2, oy = (cam_y & 31) >> 2;
    const uint16_t tx0 = (uint16_t)(cam_x & ~31u), ty0 = (uint16_t)(cam_y & ~31u);
    const uint8_t ts1 = g_ram[RAM_map_tileset_1] & 0x3f, ts2 = g_ram[RAM_map_tileset_2] & 0x3f;
    const int melody = !VER_JP && g_ram[RAM_melody_timer] != 0; /* MOTHER has no shimmer */
    /* A sector alone with its palette, whose null tileset is bank 0 (the
     * Queen Mary stage): the NES view never passes its edges, and its
     * null chunk is a checkerboard, so the widened margins continue the
     * sector (seam_build) instead, as the whirlpool and Giegue scenes
     * repeat theirs (or are black, with the scene margins setting). */
    const uint8_t cur_pal = g_ram[Z_map_current_palette] & 0x3f;
    const uint16_t sx0 = (uint16_t)((cam_x + s_t_w * 2) & 0xfc00u), sy0 = (uint16_t)((cam_y + s_t_h * 2) & 0xfc00u);
    const int no_null = (g_ram[Z_map_meta_nulltileset] & 0x3f) == 0 && map_sector_at(sx0, sy0).palette == cur_pal &&
                        map_sector_at((uint16_t)(sx0 - 0x400), sy0).palette != cur_pal &&
                        map_sector_at((uint16_t)(sx0 + 0x400), sy0).palette != cur_pal &&
                        map_sector_at(sx0, (uint16_t)(sy0 - 0x400)).palette != cur_pal &&
                        map_sector_at(sx0, (uint16_t)(sy0 + 0x400)).palette != cur_pal;
    static SectorSeam seam;
    int seam_ok = 0;
    for (int ty = 0; ty * 8 - oy < s_t_h; ty++) {
        for (int tx = 0; tx * 8 - ox < s_t_w; tx++) {
            const uint16_t wx = (uint16_t)(tx0 + tx * 32), wy = (uint16_t)(ty0 + ty * 32);
            MapTile t;
            if (no_null && map_sector_at(wx, wy).palette != cur_pal) {
                if (!g_config.scene_margins_extend) {
                    fill_black(tx * 8 - ox, ty * 8 - oy);
                    continue;
                }
                if (!seam_ok) {
                    seam_build(&seam, sx0, sy0);
                    seam_ok = 1;
                }
                const uint16_t ey = edge_row(wy, sy0);
                const int dx = (int16_t)(uint16_t)(wx - sx0) >> 5;
                const int m = dx < 0 ? -dx - 1 : dx - 32;
                if (dx < 0 || dx >= 32) {
                    const int at = m < SEAM_COLS ? seam.side[dx < 0][(ey - sy0) >> 5 & 31][m] : 0;
                    t = map_tile_at((uint16_t)(sx0 + (at & 31) * 32), (uint16_t)(sy0 + (at >> 5) * 32));
                } else
                    t = map_tile_at(wx, ey);
            } else
                t = map_tile_at(wx, wy);
            /* Tiles of the area on screen use the live banks, so effects
             * that swap them (the melody shimmer) show. While a melody
             * plays, every tile does: on the NES all of the screen's tiles
             * use those two banks, so the shimmer covers it all, the
             * neighbouring sectors and the black around a room too. */
            uint8_t bank = t.chr_bank;
            if (melody) bank = g_hw.bank[t.slot ? BANK_CHR1400 : BANK_CHR1000];
            else if (bank == ts1) bank = g_hw.bank[BANK_CHR1000];
            else if (bank == ts2) bank = g_hw.bank[BANK_CHR1400];
            const uint8_t *chr = chr_tile(bank, t.tile);
            draw_bg_tile_bytes(chr, chr + 8, t.palette, tx * 8 - ox, ty * 8 - oy, 0, s_t_w);
        }
    }
}

/* ------------------------------------------------------------------ */
/* Nametable layer (windows, text, full-screen pictures)               */

/* Banks in effect on scanline y: the frame's starting banks, then each
 * raster split from its scanline on. */
static void banks_for_line(int y, uint8_t out[6]) {
    memcpy(out, g_frame_chr, 6);
    for (int i = 0; i < g_irq_split_count; i++)
        if (g_irq_splits[i].scanline <= y) memcpy(out, g_irq_splits[i].chr, 6);
}

/* Window flavours (an option, EarthBound's): the inside of the game's
 * text windows in a colour instead of black. A window is found by its
 * frame tiles (k_frame: the US font's corners $DB $DD $FB $FD, sides
 * $DE $DF, top and bottom $DC $FC; MOTHER (Japan)'s $80 $82 $83 $85,
 * $BE $BF, $81 $84). Cells
 * between a left and a right side, and the frame tiles' inner side, take
 * the colour; the backdrop elsewhere (battles, the field) stays black.
 * Each colour is an NES one, so the palette and colour filter apply. */
enum { F_TL, F_TOP, F_TR, F_L, F_R, F_BL, F_BOT, F_BR };
static const uint8_t k_frame[2][8] = { { 0xdb, 0xdc, 0xdd, 0xde, 0xdf, 0xfb, 0xfc, 0xfd },
                                       { 0x80, 0x81, 0x82, 0xbe, 0xbf, 0x83, 0x84, 0x85 } };
#define FR(k) k_frame[VER_JP ? 1 : 0][k]
static const uint8_t k_flavour_nes[WINDOW_FLAVOUR_COUNT] = { 0x0f, 0x1c, 0x15, 0x18, 0x08 };

/* Whether a side or edge tile really is a window frame's line (not a
 * letter that shares the code): a side's rows are all the same and not
 * empty; a top or bottom edge has only empty and solid rows. */
static int frame_shape(uint8_t tile, uint16_t addr) {
    uint8_t r[8];
    for (int i = 0; i < 8; i++) r[i] = chr_read((uint16_t)(addr + i)) | chr_read((uint16_t)(addr + 8 + i));
    if (tile == FR(F_L) || tile == FR(F_R)) {
        for (int i = 1; i < 8; i++) if (r[i] != r[0]) return 0;
        return r[0] != 0;
    }
    if (tile == FR(F_TOP) || tile == FR(F_BOT)) {
        int solid = 0;
        for (int i = 0; i < 8; i++) {
            if (r[i] == 0xff) solid = 1;
            else if (r[i]) return 0;
        }
        return solid;
    }
    return 1;
}

/* For a frame tile, whether pixel (c, fine_y) is on its inner side: the
 * frame's line lies between it and the outside (to its left for a left
 * side, above it for a top, both for a corner, so a rounded corner's curve
 * is followed). -1 when the tile is not part of a frame. */
static int frame_inner(uint8_t tile, uint16_t addr, int c, int fine_y) {
    int left = 0, right = 0, top = 0, bottom = 0;
    if (tile == FR(F_TL)) top = left = 1;
    else if (tile == FR(F_TOP)) top = 1;
    else if (tile == FR(F_TR)) top = right = 1;
    else if (tile == FR(F_L)) left = 1;
    else if (tile == FR(F_R)) right = 1;
    else if (tile == FR(F_BL)) bottom = left = 1;
    else if (tile == FR(F_BOT)) bottom = 1;
    else if (tile == FR(F_BR)) bottom = right = 1;
    else return -1;
    const uint8_t row = chr_read((uint16_t)(addr + fine_y)) | chr_read((uint16_t)(addr + 8 + fine_y));
    if ((left || right) && !(row & (left ? (uint8_t)(0xff00 >> c) : (uint8_t)(0xff >> (c + 1)))))
        return 0; /* no line beside it on the outer side */
    if (top || bottom) {
        int hit = 0;
        for (int r = top ? 0 : fine_y + 1; r < (top ? fine_y : 8) && !hit; r++)
            hit = ((chr_read((uint16_t)(addr + r)) | chr_read((uint16_t)(addr + 8 + r))) >> (7 - c)) & 1;
        if (!hit) return 0;
    }
    return 1;
}

/* The window flavour's colour, for the port's own windows (Settings);
 * 0 with Plain. */
uint32_t render_flavour_rgb(void) {
    const int f = g_config.window_flavour;
    return f > 0 && f < WINDOW_FLAVOUR_COUNT ? g_nes_rgb[k_flavour_nes[f] & 0x3f] : 0;
}

/* The top and bottom edge's line rows in their tiles, for titles. */
static int s_line_ver = -1, s_line_top = 7, s_line_bot = 0;
/* Whether a tile in a window's edge holds text: something drawn on the
 * window's side of the edge's line (a letter, the cursor), not just the
 * line's end. */
static int title_tile_used(uint16_t bg_base, uint8_t tile, int top) {
    for (int r = 0; r < 8; r++) {
        if (top ? r <= s_line_top : r >= s_line_bot) continue;
        const uint16_t a = (uint16_t)(bg_base + tile * 16 + r);
        if (chr_read(a) | chr_read((uint16_t)(a + 8))) return 1;
    }
    return 0;
}
static int render_title_inside(int top, int fine_y) { return top ? fine_y > s_line_top : fine_y < s_line_bot; }

/* The PPU background, a scanline at a time: scroll, both mirroring modes
 * and the CHR banks the frame's IRQs set. With only_written, cells the
 * game never drew stay transparent (the field shows through). */
static void render_nametables(int off, int only_written) {
    const uint16_t bg_base = (g_hw.ppu_ctrl & 0x10) ? 0x1000 : 0x0000;
    uint8_t live[6];
    memcpy(live, g_hw.bank, 6);
    for (int y = 0; y < 240 && y < g_fb.h; y++) {
        uint8_t banks[6];
        banks_for_line(y, banks);
        memcpy(g_hw.bank, banks, 6);
        int base_x = g_hw.scroll_x | ((g_hw.ppu_ctrl & 1) << 8);
        int wy = g_hw.scroll_y + y;
        int nt_y = (g_hw.ppu_ctrl >> 1) & 1;
        /* A PPUADDR write from an IRQ restarts the picture at that VRAM
         * address (coarse X/Y, nametable, fine Y); fine X stays. */
        for (int i = g_irq_split_count - 1; i >= 0; i--) {
            const IrqSplit *sp = &g_irq_splits[i];
            if (sp->scanline > y || sp->vaddr < 0) continue;
            const int v = sp->vaddr;
            base_x = ((v & 31) << 3) | (g_hw.scroll_x & 7) | (((v >> 10) & 1) << 8);
            nt_y = (v >> 11) & 1;
            wy = (((v >> 5) & 31) << 3) + ((v >> 12) & 7) + (y - sp->scanline);
            if (wy >= 240) { wy -= 240; nt_y ^= 1; }
            goto have_scroll;
        }
        if (g_hw.scroll_y < 240) {
            if (wy >= 240) { wy -= 240; nt_y ^= 1; }
        } else {
            wy &= 0xff; /* scrolled into the attribute rows */
        }
    have_scroll:;
        /* MOTHER (Japan)'s menu letters: tile slots read CHR $1400 from
         * another bank on the lines after a split (engine/irq_jp.c). */
        const IrqSplit *span = NULL;
        for (int i = g_irq_split_count - 1; i >= 0; i--) {
            const IrqSplit *sp = &g_irq_splits[i];
            if (sp->scanline >= y) continue;
            if (sp->span_n && y <= sp->scanline + sp->span_lines) span = sp;
            break;
        }
        const uint8_t bank1400 = banks[BANK_CHR1400];
        const int row = wy >> 3, fine_y = wy & 7;
        const int flavour = g_config.window_flavour;
        const uint32_t flavour_rgb = g_nes_rgb[k_flavour_nes[flavour] & 0x3f];
        /* The row's cells that are a window's (role: 1 fill, 2 frame), from
         * whole spans only: a left side to a right side, or a top or bottom
         * edge corner to corner. Lone frame-like tiles (letters in
         * pictures that share the codes) stay as they are. */
        uint8_t role[34] = { 0 };
        if (flavour) {
            uint8_t tl[34];
            const int x0 = -(base_x & 7);
            int n = 0;
            for (int x = x0; x < 256 && n < 34; x += 8, n++) {
                const int wx = (base_x + x) & 511;
                const int nt = nt_y * 2 + (wx >> 8);
                const unsigned idx = nt_index((uint16_t)(0x2000 + nt * 0x400 + (row & 31) * 32 + ((wx & 255) >> 3)));
                tl[n] = only_written && !g_hw.vram_written[idx] ? 0 : g_hw.vram[idx];
            }
            for (int i = 0; i < n; i++) {
                const uint8_t open = tl[i];
                const uint8_t close = open == FR(F_L) ? FR(F_R) : open == FR(F_TL) ? FR(F_TR) : open == FR(F_BL) ? FR(F_BR) : 0;
                if (!close) continue;
                /* the left side (or the edge's first line tile) must look like one */
                if (open == FR(F_L) ? !frame_shape(FR(F_L), (uint16_t)(bg_base + FR(F_L) * 16))
                                 : !(i + 1 < n && frame_shape(tl[i + 1] == FR(F_TOP) || tl[i + 1] == FR(F_BOT) ? tl[i + 1] : FR(F_TOP),
                                                              (uint16_t)(bg_base + (open == FR(F_TL) ? FR(F_TOP) : FR(F_BOT)) * 16))))
                    continue;
                int j = i + 1;
                while (j < n && tl[j] != close && tl[j] != FR(F_L) && tl[j] != FR(F_TL) && tl[j] != FR(F_BL)) j++;
                /* another window drawn over this one ends it where it starts */
                const int cut = j < n && tl[j] != close;
                if (j >= n || (cut && j < i + 2)) continue;
                /* an edge needs its line between the corners */
                if (open != FR(F_L)) {
                    const uint8_t mid = open == FR(F_TL) ? FR(F_TOP) : FR(F_BOT);
                    int ok = j > i + 1;
                    for (int k = i + 1; k < j && ok; k++) ok = tl[k] == mid || open == FR(F_TL); /* a top edge may carry a title */
                    if (!ok) continue;
                }
                role[i] = 2;
                if (!cut) role[j] = 2;
                /* in a top or bottom edge, a title's tiles (3: top, 4: bottom) */
                for (int k = i + 1; k < j; k++)
                    role[k] = open == FR(F_L) ? 1 : tl[k] == FR(F_TOP) || tl[k] == FR(F_BOT) ? 2 : open == FR(F_TL) ? 3 : 4;
                i = cut ? j - 1 : j;
            }
            /* A window whose left side is under another one drawn over it:
             * from a right side (or right corner) not yet taken, back to
             * where that other window ends. */
            for (int j = n - 1; j > 0; j--) {
                const uint8_t close = tl[j];
                if (role[j] || (close != FR(F_R) && close != FR(F_TR) && close != FR(F_BR))) continue;
                if (close == FR(F_R) && !frame_shape(FR(F_R), (uint16_t)(bg_base + FR(F_R) * 16))) continue;
                int i = j - 1;
                while (i >= 0 && !role[i] && tl[i] != FR(F_L) && tl[i] != FR(F_TL) && tl[i] != FR(F_BL) &&
                       tl[i] != FR(F_R) && tl[i] != FR(F_TR) && tl[i] != FR(F_BR))
                    i--;
                /* only up to a window (taken cells, or another's right side) */
                if (i < 0 || (!role[i] && tl[i] != FR(F_R) && tl[i] != FR(F_TR) && tl[i] != FR(F_BR)) || i >= j - 1) continue;
                role[j] = 2;
                for (int k = i + 1; k < j; k++)
                    role[k] = close == FR(F_R) ? 1 : tl[k] == FR(F_TOP) || tl[k] == FR(F_BOT) ? 2 : close == FR(F_TR) ? 3 : 4;
                j = i + 1;
            }
        }
        uint32_t *dst = &g_fb.px[y * g_fb.w + off];
        uint8_t *op = &s_bg_opaque[y * g_fb.w + off];
        for (int x = -(base_x & 7); x < 256; x += 8) {
            const int wx = (base_x + x) & 511;
            const int nt = nt_y * 2 + (wx >> 8);
            const int col = (wx & 255) >> 3;
            const uint16_t ntaddr = (uint16_t)(0x2000 + nt * 0x400);
            const unsigned idx = nt_index((uint16_t)(ntaddr + (row & 31) * 32 + col));
            if (only_written && !g_hw.vram_written[idx]) continue;
            if (only_written) s_nt_cells++;
            const uint8_t tile = g_hw.vram[idx];
            const uint8_t attr = g_hw.vram[nt_index((uint16_t)(ntaddr + 0x3c0 + ((row >> 2) & 7) * 8 + (col >> 2)))];
            const int pal = (attr >> (((row & 2) << 1) | (col & 2))) & 3;
            if (span) {
                const int k = (x + (base_x & 7)) >> 3; /* the fetch slot */
                int in = 0;
                for (int i = 0; i < span->span_n; i++) in |= k >= span->span_k0[i] && k <= span->span_k1[i];
                g_hw.bank[BANK_CHR1400] = in ? span->span_bank : bank1400;
            }
            const uint8_t lo = chr_read((uint16_t)(bg_base + tile * 16 + fine_y));
            const uint8_t hi = chr_read((uint16_t)(bg_base + tile * 16 + 8 + fine_y));
            /* Window flavour: what this cell is to a window. */
            const int cell = (x + (base_x & 7)) >> 3; /* skipped cells keep the count */
            const int r_ = cell < 34 ? role[cell] : 0;
            const int fill = r_ == 1, frame = r_ == 2;
            /* a title on an edge: coloured on the window's side of the line */
            if (r_ >= 3 && flavour) {
                if (s_line_ver != (VER_JP ? 1 : 0)) {
                    int line_top = -1, line_bot = -1;
                    for (int r = 0; r < 8; r++) {
                        const uint16_t at = (uint16_t)(bg_base + FR(F_TOP) * 16 + r), ab = (uint16_t)(bg_base + FR(F_BOT) * 16 + r);
                        if (chr_read(at) | chr_read((uint16_t)(at + 8))) line_top = r;
                        if (line_bot < 0 && (chr_read(ab) | chr_read((uint16_t)(ab + 8)))) line_bot = r;
                    }
                    s_line_ver = VER_JP ? 1 : 0;
                    s_line_top = line_top;
                    s_line_bot = line_bot;
                }
            }
            for (int c = 0; c < 8; c++) {
                const int px = x + c;
                if (px < 0 || px >= 256) continue;
                const int b = 7 - c;
                const int ci = ((lo >> b) & 1) | (((hi >> b) & 1) << 1);
                int tint = 0;
                if (!ci && flavour) {
                    tint = fill || (frame > 0 && frame_inner(tile, (uint16_t)(bg_base + tile * 16), c, fine_y) > 0);
                    /* a title's letters keep their black tile; its blank cells
                     * take the colour on the window's side of the line */
                    if (r_ == 3 || r_ == 4) tint = !(lo | hi) && !title_tile_used(bg_base, tile, r_ == 3) && render_title_inside(r_ == 3, fine_y);
                }
                dst[px] = ci ? pal_rgb(pal * 4 + ci) : tint ? flavour_rgb : pal_rgb(0);
                op[px] = ci != 0 || tint;
            }
        }
    }
    memcpy(g_hw.bank, live, 6);
}

/* ------------------------------------------------------------------ */
/* Sprites                                                             */

/* An NPC graphics page for CHR $0800 while drawing another area's NPC
 * (sprite_pages_for_objects, margin NPCs); 0 = the frame's own. */
static uint8_t s_page_override;

/* A sprite row's two pattern bytes, through the CHR banks in effect on
 * screen line y: with the game's raster splits (windows open), the banks
 * change down the screen, and a sprite above a split read through the
 * window's banks lost rows (Ninten's head under the message window). */
static void sprite_row(uint8_t tile, int r, int y, uint8_t *lo, uint8_t *hi) {
    const uint16_t base = (g_hw.ppu_ctrl & 0x08) ? 0x1000 : 0x0000;
    uint8_t keep[6];
    if (g_irq_split_count) {
        memcpy(keep, g_hw.bank, 6);
        banks_for_line(y < 0 ? 0 : y, g_hw.bank);
        if (s_page_override) g_hw.bank[BANK_CHR0800] = s_page_override;
    }
    *lo = chr_read((uint16_t)(base + tile * 16 + r));
    *hi = chr_read((uint16_t)(base + tile * 16 + 8 + r));
    if (g_irq_split_count) memcpy(g_hw.bank, keep, 6);
}

static void draw_sprite(int x, int y, uint8_t tile, uint8_t attr) {
    const int pal = 4 + (attr & 3);
    for (int row = 0; row < 8; row++) {
        const int yy = y + row;
        if (yy < 0 || yy >= g_fb.h) continue;
        const int r = (attr & 0x80) ? 7 - row : row;
        uint8_t lo, hi;
        sprite_row(tile, r, yy, &lo, &hi);
        for (int col = 0; col < 8; col++) {
            const int xx = x + col;
            if (xx < 0 || xx >= g_fb.w) continue;
            const int b = (attr & 0x40) ? col : 7 - col;
            const int ci = ((lo >> b) & 1) | (((hi >> b) & 1) << 1);
            if (!ci) continue;
            if ((attr & 0x20) && s_bg_opaque[yy * g_fb.w + xx]) continue;
            g_fb.px[yy * g_fb.w + xx] = pal_rgb(pal * 4 + ci);
        }
    }
}

/* Widescreen: each map area has its own NPC graphics page (CHR $0800,
 * AREA_CHR_TABLE), swapped in as the player walks into the area. At 4:3 an
 * NPC of the previous area is asleep and off screen by then; in the wider
 * view it can still be seen, so it is drawn with its own area's page. */
static uint8_t s_slot_page[32]; /* per SpriteObject: page, 0 = live banks */
static uint8_t s_slot_hidden[32];
static uint8_t s_slot_obj[32];  /* per SpriteObject: object index + 1 (smooth motion) */

/* Smooth motion: record a sprite piece as 8x8 pixels (the live banks). */
static void record_piece(int x, int y, uint8_t tile, uint8_t attr, uint8_t id) {
    if (!s_rec) return;
    if (s_rec->n >= SM_MAX_PIECES) { s_rec->ok = 0; return; }
    SmPiece *p = &s_rec->p[s_rec->n];
    uint8_t ord = 0;
    if (id)
        for (int i = s_rec->n - 1; i >= 0; i--) if (s_rec->p[i].id == id) { ord = (uint8_t)(s_rec->p[i].ord + 1); break; }
    p->x = (int16_t)x; p->y = (int16_t)y; p->id = id; p->ord = ord;
    p->behind = (attr & 0x20) != 0;
    const int pal = 4 + (attr & 3);
    for (int row = 0; row < 8; row++) {
        const int r = (attr & 0x80) ? 7 - row : row;
        uint8_t lo, hi;
        sprite_row(tile, r, y + row, &lo, &hi);
        for (int col = 0; col < 8; col++) {
            const int b = (attr & 0x40) ? col : 7 - col;
            const int ci = ((lo >> b) & 1) | (((hi >> b) & 1) << 1);
            p->px[row * 8 + col] = ci ? pal_rgb(pal * 4 + ci) : 0;
        }
    }
    s_rec->n++;
}

/* Widescreen: other maps sit next to this one in the world and are drawn
 * black (their sectors have another palette). The NES never showed their
 * NPCs; in the wider view they would float in the black, so they are hidden. */
int field_point_blanked(uint16_t ox, uint16_t oy) {
    /* An object's map position (its sprite is placed at -$40, -$A4). */
    const MapSector s = map_sector_at((uint16_t)(ox - 0x20), (uint16_t)(oy - 0x80));
    return s.palette != (g_ram[RAM_map_current_palette] & 0x3f);
}

static void sprite_pages_for_objects(void) {
    memset(s_slot_page, 0, sizeof(s_slot_page));
    memset(s_slot_hidden, 0, sizeof(s_slot_hidden));
    memset(s_slot_obj, 0, sizeof(s_slot_obj));
    if (!g_field_visible) return;
    const uint8_t area = g_ram[RAM_map_area];
    /* The objects whose sprites the drawn sprite list holds (taken with it
     * by the NMI); doors and stairs have none. */
    for (int slot = 0; slot < 32; slot++) {
        const int i = g_sprite_slot_obj[slot] - 1;
        if (i < 0 || i >= 44) continue;
        const uint8_t *o = &g_wram[RAM_object_memory - 0x6000 + i * 32];
        if (!o[0]) continue;
        s_slot_obj[slot] = (uint8_t)(i + 1);
        if (s_rec) s_rec->party[i + 1] = o[1] == 0xff;
        if (s_rec && g_sprite_slot_has_pos[slot]) {
            s_rec->has_anchor[i + 1] = 1;
            s_rec->ax[i + 1] = g_sprite_slot_pos[slot][0];
            s_rec->ay[i + 1] = g_sprite_slot_pos[slot][1];
        }
        if (o[1] != 0xff && field_point_blanked((uint16_t)(o[4] | (o[5] << 8)), (uint16_t)(o[6] | (o[7] << 8))))
            s_slot_hidden[slot] = 1;
        const uint8_t oa = o[1];
        if (oa == 0xff || oa == area || oa >= 0x40) continue;
        const uint8_t page = cpu_read((uint16_t)(CPU_AREA_CHR_TABLE + oa));
        if (page) s_slot_page[slot] = page;
    }
}

static void draw_sprite_for(int x, int y, uint8_t tile, uint8_t attr, uint8_t slot) {
    if (slot < 32 && s_slot_hidden[slot]) return;
    const uint8_t page = slot < 32 ? s_slot_page[slot] : 0;
    const uint8_t id = slot < 32 ? s_slot_obj[slot] : 0;
    if (!page) { draw_sprite(x, y, tile, attr); record_piece(x, y, tile, attr, id); return; }
    const uint8_t live = g_hw.bank[BANK_CHR0800];
    g_hw.bank[BANK_CHR0800] = page;
    s_page_override = page;
    draw_sprite(x, y, tile, attr);
    record_piece(x, y, tile, attr, id);
    g_hw.bank[BANK_CHR0800] = live;
    s_page_override = 0;
}

/* NPCs of neighbouring areas (margin_npcs.c), under the real sprites. */
static void render_margin_npcs(int off, uint16_t cx, uint16_t cy) {
    static MarginPiece p[256];
    const int n = margin_npcs_pieces(p, 256, cx, cy);
    for (int i = n - 1; i >= 0; i--) {
        const uint8_t live = g_hw.bank[BANK_CHR0800];
        if (p[i].page) g_hw.bank[BANK_CHR0800] = p[i].page;
        s_page_override = p[i].page;
        draw_sprite(off + p[i].x, p[i].y + 1, p[i].tile, p[i].attr);
        record_piece(off + p[i].x, p[i].y + 1, p[i].tile, p[i].attr, p[i].id);
        g_hw.bank[BANK_CHR0800] = live;
        s_page_override = 0;
    }
}

/* The SpriteObject an OAM entry came from (matched against this frame's
 * native pieces), or $FF. */
static uint8_t oam_slot(const uint8_t *o) {
    for (int i = 0; i < g_native_sprites_shown_count; i++) {
        const NativeSprite *s = &g_native_sprites_shown[i];
        if ((s->x & 0xff) == o[3] && (s->y & 0xff) == o[0] && s->tile == o[1] && s->attr == o[2])
            return s->object;
    }
    return 0xff;
}

/* Visible enemies: the party blinks after a battle (a sprite slot whose
 * object is one of the party's, objects 0-3). */
static int party_piece_hidden(int slot) {
    if (!visible_enemies_party_hidden() || slot < 0 || slot >= 32) return 0;
    const int obj = g_sprite_slot_obj_next[slot];
    return obj >= 1 && obj <= 4;
}

static void render_sprites(int off, int field) {
    if (!(g_hw.ppu_mask & 0x10)) return;
    sprite_pages_for_objects();
    /* Pieces the NES could not show go under everything in OAM:
     * - off its 256 pixels, in the wide margins;
     * - on the field, hanging over the top edge. The PPU cannot draw a
     *   sprite above line 0, so the game parks such a piece at OAM Y
     *   $F2-$FF (SpriteObjectsToOam keeps it when its Y is -14..-1) and it stays
     *   hidden until it is wholly on screen. A TV's overscan hid the top
     *   lines; shown here, NPCs walking in from the top were drawn a strip
     *   at a time. Their visible rows are drawn instead. */
    /* Sprite flicker: Removed. The game turns its second set of objects
     * around every frame (FlickerSpritesInSet2, and the reversed pass in
     * SpriteObjectsToOam), so overlapping sprites take turns on top, and
     * past 64 pieces the NES drops some. Here every piece of every object
     * is drawn, lower objects on top and each object's first piece on top,
     * the same every frame; OAM then adds only what no object made. */
    const int stable = g_config.no_flicker && g_native_sprites_shown_count > 0;
    if (stable) {
        /* An object the game shows has a piece in OAM. One with none is
         * hidden (the State screen and other full windows clear OAM over
         * the field): it stays hidden here too, unless OAM is full and the
         * NES only had no room for it. */
        uint8_t in_oam[256] = { 0 };
        static uint8_t piece_in_oam[512];
        const int pieces = g_native_sprites_shown_count < 512 ? g_native_sprites_shown_count : 512;
        memset(piece_in_oam, 0, (size_t)pieces);
        int used = 0;
        for (int i = 0; i < 64; i++) {
            const uint8_t *o = &g_hw.oam[i * 4];
            if (o[0] >= 0xef) continue;
            used++;
            in_oam[oam_slot(o)] = 1;
            for (int k = 0; k < pieces; k++) {
                const NativeSprite *s = &g_native_sprites_shown[k];
                if ((s->x & 0xff) == o[3] && (s->y & 0xff) == o[0] && s->tile == o[1] && s->attr == o[2]) {
                    piece_in_oam[k] = 1;
                    break;
                }
            }
        }
        for (int obj = 31; obj >= 0; obj--)
            for (int i = g_native_sprites_shown_count - 1; i >= 0; i--) {
                const NativeSprite *s = &g_native_sprites_shown[i];
                if (s->object != obj) continue;
                const int on_x = s->x >= 0 && s->x < 256;
                if (on_x ? s->y < (field ? -14 : 0) || s->y >= 0xef : off <= 0) continue;
                if (on_x && !in_oam[obj] && used < 60) continue;
                /* A window hides the pieces under it (HideSpritesForMenu
                 * parks them off screen) and leaves the rest of the
                 * object: with room in OAM, nothing was dropped, so a
                 * piece missing from it is one the game hid. */
                if (on_x && s->y >= 0 && used < 60 && i < pieces && !piece_in_oam[i]) continue;
                if (party_piece_hidden(obj)) continue;
                draw_sprite_for(off + s->x, s->y + 1, s->tile, s->attr, s->object);
            }
    }
    for (int i = g_native_sprites_shown_count - 1; i >= 0 && !stable; i--) {
        const NativeSprite *s = &g_native_sprites_shown[i];
        const int on_x = s->x >= 0 && s->x < 256;
        if (on_x ? !(field && s->y >= -14 && s->y < 0) : off <= 0) continue;
        if (party_piece_hidden(s->object)) continue;
        draw_sprite_for(off + s->x, s->y + 1, s->tile, s->attr, s->object);
    }
    /* OAM, lowest index on top. All 64 entries, no per-line limit. */
    for (int i = 63; i >= 0; i--) {
        const uint8_t *o = &g_hw.oam[i * 4];
        if (o[0] >= 0xef) continue;
        const uint8_t slot = oam_slot(o);
        if (stable && slot != 0xff) continue;
        if (slot != 0xff && party_piece_hidden(slot)) continue;
        draw_sprite_for(off + o[3], o[0] + 1, o[1], o[2], slot);
    }
}

/* The battle swirl, drawn natively at any width (see ui_layer.h).
 *
 * The NES version blacks out 8x8 cells in the order of Battle_circle: a
 * disc grows from the screen centre while the edge closes in from the
 * corners, both circles about the centre, and they meet in a ring. Here
 * the same two circles are measured from the ROM data (radius covered
 * after each entry) and the outer one starts from the corners of the
 * actual screen, so the effect fills any aspect ratio in the same time. */
static float s_swirl_rin[256], s_swirl_rout[256], s_swirl_meet;
static int s_swirl_n = -1;

static float cell_dist(int h, int l) {
    const float fh = h + 0.5f, fl = l + 0.5f;
    return sqrtf(fh * fh + fl * fl);
}

static void swirl_tables(void) {
    if (s_swirl_n >= 0) return;
    uint8_t e[256];
    int n = 0;
    while (n < 255 && (e[n] = rom_at(ROM_Battle_circle + n)) != 0xff) n++;
    /* Each cell's radius, and the radius where the two fronts meet: the
     * cells filled last. */
    float last = 0;
    for (int k = 0; k < n; k++) last = cell_dist(e[k] >> 4, e[k] & 15) > last && k >= n - 4 ? cell_dist(e[k] >> 4, e[k] & 15) : last;
    s_swirl_meet = last;
    float rin = 0, rout = cell_dist(15, 15) + 0.01f;
    for (int k = 0; k < n; k++) {
        for (int q = 0; q < 2; q++) {
            const int h = q ? (e[k] & 15) : (e[k] >> 4), l = q ? (e[k] >> 4) : (e[k] & 15);
            const float d = cell_dist(h, l);
            if (d <= s_swirl_meet) { if (d > rin) rin = d; }
            else if (d < rout) rout = d;
        }
        s_swirl_rin[k + 1] = rin;
        s_swirl_rout[k + 1] = rout;
    }
    s_swirl_rin[0] = 0;
    s_swirl_rout[0] = cell_dist(15, 15) + 0.01f;
    s_swirl_n = n;
}

static void render_swirl(int off) {
    if (g_swirl_progress < 0) return;
    swirl_tables();
    const uint32_t black = pal_rgb(0);
    const int k = g_swirl_progress > s_swirl_n ? s_swirl_n : g_swirl_progress;
    const int done = g_swirl_progress >= s_swirl_n;
    /* Visible enemies: green (the party first) or red (the enemies
     * first) swirls, EarthBound's {28,5,12} and {0,31,31} at 5/8
     * strength, until the screen is covered. The normal swirl stays black. */
    const int party = g_battle_initiative == INITIATIVE_PARTY, foes = g_battle_initiative == INITIATIVE_ENEMIES;
    const int tint = !done && visible_enemies_on() && (party || foes);
    const int sub_r = party ? 28 * 5 : 0;
    const int sub_g = party ? 5 * 5 : 31 * 5;
    const int sub_b = party ? 12 * 5 : 31 * 5;
    /* Cells around the 4:3 view's centre (between columns 15|16, rows
     * 14|15), extended over the whole framebuffer. */
    const int c0 = -((off + 7) / 8), c1 = 32 + (off + 7) / 8;
    const float d0 = cell_dist(15, 15);
    const float dw = cell_dist(c1 - 16 > 15 ? c1 - 16 : 15, 15);
    const float rin = s_swirl_rin[k];
    const float rout = s_swirl_meet + (s_swirl_rout[k] - s_swirl_meet) * (dw - s_swirl_meet) / (d0 - s_swirl_meet);
    for (int r = 0; r < 30; r++) {
        const int l = (r <= 14) ? 14 - r : r - 15;
        for (int c = c0; c < c1; c++) {
            const int h = (c <= 15) ? 15 - c : c - 16;
            const float d = cell_dist(h, l);
            if (!done && d > rin && d < rout) continue;
            const int x0 = off + c * 8, y0 = r * 8;
            for (int y = y0; y < y0 + 8 && y < g_fb.h; y++) {
                for (int x = x0; x < x0 + 8; x++) {
                    if (x < 0 || x >= g_fb.w) continue;
                    if (tint) {
                        /* EarthBound's swirls subtract a colour (5-bit
                         * BGR, BATTLE_SWIRL_SEQUENCE) from the picture. */
                        const uint32_t c = g_fb.px[y * g_fb.w + x];
                        const int cr = (int)((c >> 16) & 255) - sub_r, cg = (int)((c >> 8) & 255) - sub_g, cb = (int)(c & 255) - sub_b;
                        g_fb.px[y * g_fb.w + x] = 0xff000000u | (uint32_t)((cr < 0 ? 0 : cr) << 16) | (uint32_t)((cg < 0 ? 0 : cg) << 8) | (uint32_t)(cb < 0 ? 0 : cb);
                        continue;
                    }
                    g_fb.px[y * g_fb.w + x] = black;
                    s_bg_opaque[y * g_fb.w + x] = 0;
                }
            }
        }
    }
}

/* Repeat each line's outermost `period` pixels of the 256-wide picture
 * across the margins (the left strip starts after any clipped pixels);
 * 256: the whole picture, wrapped around. */
static void extend_scene(int off, int period, int left0) {
    if (period > 256 - left0) period = 256 - left0;
    for (int y = 0; y < g_fb.h; y++) {
        uint32_t *row = &g_fb.px[y * g_fb.w];
        const int p = y < g_scene_fill_from ? 1 : period;
        for (int x = 0; x < g_fb.w; x++) {
            const int m = x - off; /* position relative to the picture */
            int src;
            if (m < left0) src = left0 + (((m - left0) % p) + p) % p;
            else if (m >= 256) src = 256 - p + ((m - 256) % p);
            else continue;
            row[x] = row[off + src];
        }
    }
}

/* The most common n-pixel strip of a line of the 256-wide picture, from
 * `first` on: how many times it occurs (0: none), where (at), and how many
 * strips there are (total). */
static int dominant_strip(const uint32_t *row, int off, int first, int n, int *at, int *total) {
    uint32_t hash[32];
    int count[32], pos[32], strips = 0, best = -1;
    *total = 0;
    for (int x = first; x + n <= 256; x += n) {
        uint32_t h = 2166136261u;
        for (int i = 0; i < n; i++) h = (h ^ row[off + x + i]) * 16777619u;
        int k = 0;
        while (k < strips && hash[k] != h) k++;
        if (k == strips) { hash[k] = h; count[k] = 0; pos[k] = x; strips++; }
        if (++count[k] > (best < 0 ? 0 : count[best])) best = k;
        (*total)++;
    }
    if (best < 0) return 0;
    *at = pos[best];
    return count[best];
}

/* Repeat, line by line, the picture's most common n-pixel strip of that
 * line (aligned to the scroll) across the margins: a regular background
 * such as graph paper, without the things drawn on it, and with each
 * line matching the centre (rows the scroll wraps included). */
static void tile_scene(int off, int n, int left0) {
    if (n > 32) return;
    const int px0 = (n - (g_hw.scroll_x % n)) % n;
    const int first = left0 + ((px0 - left0) % n + n) % n;
    /* A mod can replace the background with a picture (MOTHER 25th
     * Anniversary Edition's town map is a painted landscape): when under
     * half of the picture's strips are its lines' usual strip, it is not a
     * regular pattern, and the margins keep the backdrop instead. The
     * original's graph paper is about 77% one strip, that map 19%. */
    int dom = 0, all = 0;
    for (int y = 0; y < g_fb.h && y < 240; y++) {
        int at, total;
        dom += dominant_strip(&g_fb.px[y * g_fb.w], off, first, n, &at, &total);
        all += total;
    }
    if (dom * 2 < all) return;
    for (int y = 0; y < g_fb.h && y < 240; y++) {
        uint32_t *row = &g_fb.px[y * g_fb.w];
        int at, total;
        if (!dominant_strip(row, off, first, n, &at, &total)) continue;
        uint32_t strip[32];
        for (int i = 0; i < n; i++) strip[i] = row[off + at + i];
        for (int x = 0; x < g_fb.w; x++) {
            const int m = x - off;
            if (m >= left0 && m < 256) continue;
            row[x] = strip[(((m - px0) % n) + n) % n];
        }
    }
}

/* Where the field was in the last frame drawn (tap to walk). */
static int s_view_ok;
static double s_view_x0, s_view_y0;
static uint16_t s_cam_x, s_cam_y;
int render_field_view(double *x0, double *y0) {
    *x0 = s_view_x0;
    *y0 = s_view_y0;
    return s_view_ok;
}
int render_field_camera(uint16_t *cx, uint16_t *cy) {
    *cx = s_cam_x;
    *cy = s_cam_y;
    return s_view_ok;
}

void render_game_frame(void) {
    const int off = (g_fb.w - 256) / 2;
    s_view_ok = 0;
    const uint32_t backdrop = pal_rgb(0);
    for (int i = 0; i < g_fb.w * g_fb.h; i++) g_fb.px[i] = backdrop;
    memset(s_bg_opaque, 0, sizeof(s_bg_opaque));
    target_frame();
    s_nt_cells = 0;
    s_rec = NULL;
    if (g_smooth_capture) {
        s_rec = &s_sm[s_sm_cur ^ 1];
        s_rec->ok = 0;
        s_rec->n = 0;
        memset(s_rec->has_anchor, 0, sizeof(s_rec->has_anchor));
        memset(s_rec->party, 0, sizeof(s_rec->party));
        s_rec->w = g_fb.w;
        s_rec->backdrop = backdrop;
    }
    int layered = 0, field = 0;

    /* Debug: M1_CAMERA_TRACE=path logs each rendered frame's field camera
     * (pixels) or "-" without one; tests/camera_cadence.py reads it. */
    static FILE *s_cam_trace;
    static int s_cam_trace_open;
    static unsigned s_cam_frame;
    if (!s_cam_trace_open) {
        s_cam_trace_open = 1;
        if (getenv("M1_CAMERA_TRACE")) s_cam_trace = fopen(getenv("M1_CAMERA_TRACE"), "w");
    }
    if (s_cam_trace) {
        uint16_t tx, ty;
        if ((g_hw.ppu_mask & 0x08) && g_field_visible && field_camera(&tx, &ty))
            fprintf(s_cam_trace, "%u %.2f %.2f\n", s_cam_frame, tx / 4.0f, ty / 4.0f);
        else
            fprintf(s_cam_trace, "%u -\n", s_cam_frame);
        s_cam_frame++;
    }

    if (g_hw.ppu_mask & 0x08) {
        uint16_t cx, cy;
        if (g_field_visible && field_camera(&cx, &cy)) {
            field = 1;
            s_view_ok = 1;
            s_view_x0 = cx / 4.0 - off;
            s_view_y0 = cy / 4.0;
            s_cam_x = cx;
            s_cam_y = cy;
            render_field((uint16_t)(cx - off * 4), cy);
            if (s_rec) {
                /* The field again, with a border, alpha 0 where the backdrop
                 * shows (sprites behind the background show there). */
                target_layer(s_rec);
                memset(s_layer_op, 0, sizeof(s_layer_op));
                render_field((uint16_t)(cx - (off + SM_MARGIN) * 4), (uint16_t)(cy - SM_MARGIN * 4));
                for (int y = 0; y < s_t_h; y++)
                    for (int x = 0; x < s_t_w; x++)
                        if (!s_layer_op[y * SM_FIELD_W + x]) s_rec->field[y * SM_FIELD_W + x] = 0;
                target_frame();
                s_rec->vx = (uint16_t)(cx - off * 4);
                s_rec->vy = cy;
                layered = 1;
            }
            visible_enemies_draw(off, cx, cy); /* over the field, under windows */
            scripting_draw(off, cx, cy); /* mod actors: the same */
            /* During the swirl its nametable cells are replaced by the
             * full-width version. */
            if (g_swirl_progress < 0) render_nametables(off, 1);
            render_margin_npcs(off, cx, cy);
            render_swirl(off);
            visible_enemies_draw_front(off, cx, cy);
        } else {
            render_nametables(off, 0);
            /* PPUMASK bit 1 clear: the PPU hides the background's leftmost
             * 8 pixels (scenes streaming tiles in at the left edge). */
            const int clip = !(g_hw.ppu_mask & 0x02);
            if (clip)
                for (int y = 0; y < g_fb.h; y++)
                    for (int x = 0; x < 8; x++) {
                        g_fb.px[y * g_fb.w + off + x] = backdrop;
                        s_bg_opaque[y * g_fb.w + off + x] = 0;
                    }
            if (g_scene_fill && off > 0 && (g_config.scene_margins_extend || g_scene_fill_always)) {
                /* The intro's lines start 8 pixels in (left0 8). */
                if (g_scene_fill > 0) extend_scene(off, g_scene_fill, clip || g_scene_fill_always ? 8 : 0);
                else tile_scene(off, -g_scene_fill, clip ? 8 : 0);
            }
        }
    }
    render_sprites(off, field);
    if (s_rec) {
        /* Only the plain field and sprites can be moved apart. */
        s_rec->ok = layered && s_nt_cells == 0 && g_swirl_progress < 0 && (g_hw.ppu_mask & 0x18) == 0x18 &&
                    s_rec->n < SM_MAX_PIECES;
        g_sm_stats[SMS_FRAMES]++;
        if (!layered) g_sm_stats[SMS_NOFIELD]++;
        else if (s_nt_cells) g_sm_stats[SMS_WINDOW]++;
        else if (g_swirl_progress >= 0) g_sm_stats[SMS_SWIRL]++;
        else if ((g_hw.ppu_mask & 0x18) != 0x18) g_sm_stats[SMS_MASK]++;
        else if (s_rec->n >= SM_MAX_PIECES) g_sm_stats[SMS_PIECES]++;
        s_rec->gen = s_sm[s_sm_cur].gen + 1;
        s_sm_cur ^= 1;
        s_rec = NULL;
    }
}

/* ------------------------------------------------------------------ */
/* The second screen's windows                                          */

static int s_sec_ox, s_sec_oy;
void render_second_offset(int *ox, int *oy) { *ox = s_sec_ox; *oy = s_sec_oy; }

int render_ui_at(int x, int y) {
    if (x < 0 || y < 0 || x >= 256 || y >= 240) return 0;
    const int base_x = g_hw.scroll_x | ((g_hw.ppu_ctrl & 1) << 8);
    int wy = g_hw.scroll_y + y, nty = (g_hw.ppu_ctrl >> 1) & 1;
    if (g_hw.scroll_y < 240) { if (wy >= 240) { wy -= 240; nty ^= 1; } } else wy &= 0xff;
    const int wx = (base_x + x) & 511, nt = nty * 2 + (wx >> 8);
    const unsigned idx = nt_index((uint16_t)(0x2000 + nt * 0x400 + ((wy >> 3) & 31) * 32 + ((wx & 255) >> 3)));
    return (g_hw.divert ? g_hw.vram2_written : g_hw.vram_written)[idx];
}

int render_second_windows(uint32_t *px, int w, int h, int top) {
    if (!g_hw.divert || !g_hw.divert_shown) return 0;
    /* The setup's windows (the names) where a menu in them waits: Who?. */
    int my0 = 1, my1 = 0;
    menu_rows(&my0, &my1);
#define SHOWN(idx, sy) (g_hw.vram2_written[idx] || (g_hw.vram2_hidden[idx] && ((sy) >> 3) >= my0 && ((sy) >> 3) <= my1))
    const uint16_t bg_base = (g_hw.ppu_ctrl & 0x10) ? 0x1000 : 0x0000;
    const int base_x = g_hw.scroll_x | ((g_hw.ppu_ctrl & 1) << 8);
    /* The screen's cells (33 x 31 with the fine scroll) the action drew,
     * where they are on the game's screen. */
#define CELL_AT(sx, sy, idx_out, ntaddr_out, row_out, col_out) do { \
        int wy_ = g_hw.scroll_y + (sy), nty_ = (g_hw.ppu_ctrl >> 1) & 1; \
        if (g_hw.scroll_y < 240) { if (wy_ >= 240) { wy_ -= 240; nty_ ^= 1; } } else wy_ &= 0xff; \
        const int wx_ = (base_x + (sx)) & 511, nt_ = nty_ * 2 + (wx_ >> 8); \
        row_out = wy_ >> 3; col_out = (wx_ & 255) >> 3; \
        ntaddr_out = (uint16_t)(0x2000 + nt_ * 0x400); \
        idx_out = nt_index((uint16_t)(ntaddr_out + (row_out & 31) * 32 + col_out)); \
    } while (0)
    int x0 = 256, y0 = 240, x1 = -1, y1 = -1;
    for (int y = 0; y < 240; y += 8)
        for (int x = 0; x < 256; x += 8) {
            unsigned idx; uint16_t nta; int row, col;
            CELL_AT(x, y, idx, nta, row, col);
            (void)nta; (void)row; (void)col;
            if (!SHOWN(idx, y)) continue;
            if (x < x0) x0 = x;
            if (y < y0) y0 = y;
            if (x + 8 > x1) x1 = x + 8;
            if (y + 8 > y1) y1 = y + 8;
        }
    if (x1 < 0) return 0;
    /* Snap to the cells (the fine scroll). */
    x0 -= (base_x & 7); x1 += 8 - (base_x & 7);
    if (x0 < 0) x0 = 0;
    if (x1 > 256) x1 = 256;
    /* The page under it, darkened. */
    for (int i = 0; i < w * h; i++) px[i] = ((px[i] >> 1) & 0x7f7f7fu) | 0xff000000u;
    const int bw = x1 - x0, bh = y1 - y0;
    const int ox = (w - bw) / 2 - x0, oy = top + (h - top - bh) / 2 - y0;
    s_sec_ox = ox;
    s_sec_oy = oy;
    uint8_t live[6];
    memcpy(live, g_hw.bank, 6);
    memcpy(g_hw.bank, g_frame_chr, 6);
    for (int y = y0; y < y1; y++) {
        const int py = oy + y;
        if (py < 0 || py >= h) continue;
        const int fine_y = (g_hw.scroll_y + y) & 7;
        for (int x = x0; x < x1; x++) {
            const int pxx = ox + x;
            if (pxx < 0 || pxx >= w) continue;
            unsigned idx; uint16_t nta; int row, col;
            CELL_AT(x, y, idx, nta, row, col);
            if (!SHOWN(idx, y)) continue;
            const uint8_t tile = g_hw.vram2[idx];
            const uint8_t attr = g_hw.vram2[nt_index((uint16_t)(nta + 0x3c0 + ((row >> 2) & 7) * 8 + (col >> 2)))];
            const int pal = (attr >> (((row & 2) << 1) | (col & 2))) & 3;
            const int b = 7 - ((base_x + x) & 7);
            const uint8_t lo = chr_read((uint16_t)(bg_base + tile * 16 + fine_y));
            const uint8_t hi = chr_read((uint16_t)(bg_base + tile * 16 + 8 + fine_y));
            const int ci = ((lo >> b) & 1) | (((hi >> b) & 1) << 1);
            px[py * w + pxx] = ci ? pal_rgb(pal * 4 + ci) : pal_rgb(0);
        }
    }
#undef SHOWN
#undef CELL_AT
    memcpy(g_hw.bank, live, 6);
    /* The window flavour, as on the game's screen (on the second screen's
     * buffer, companion.c's draw target). */
    if (g_config.window_flavour) {
        options_ui_flavour_begin();
        options_ui_flavour_box(ox + x0, oy + y0, bw, bh);
        options_ui_flavour_end();
    }
    return 1;
}
