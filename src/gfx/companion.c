/* The second screen (companion.h): Map, State and Goods pages, drawn by
 * the port with the Settings screen's window tiles and font. It reads
 * the game's RAM and ROM between frames (the game thread is stopped
 * then, engine/sched.h) and changes nothing in the game itself: an item
 * action is handed to the game (overworld.h GoodsRequest), which runs it. */
#include "gfx/companion.h"
#include "gfx/render.h"
#include "gfx/options_menu.h"
#include "gfx/world_map.h"
#include "engine/nmi.h"
#include "engine/hw.h"
#include "platform/input.h"
#include "game/menu.h"
#include "game/port.h"
#include "game/overworld.h"
#include "rom/rom.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define WRAMB(a) g_wram[(a) - 0x6000]

enum { TAB_H = 24, SLIDER_W = 24, PAGES = 3, MEMBER_W = 17 /* tiles */, ROW_H = 12 };
enum { PAGE_MAP, PAGE_STATE, PAGE_GOODS };

static int s_w = 427, s_h = 240; /* the last size drawn */
static int s_page;

/* Map view: centre (map pixels), screen pixels per map pixel, and
 * whether it follows the party. */
static float s_cx, s_cy, s_scale = 2.0f;
static int s_follow = 1;
/* The pointer: what it went down on, where, and the view then. */
enum { HOLD_NONE, HOLD_MAP, HOLD_SLIDER, HOLD_TAP };
static int s_hold, s_moved;
static float s_down_x, s_down_y, s_down_cx, s_down_cy;

/* State and Goods: the first member shown when not all fit; Goods' chosen
 * item (member id, item) and its actions window; a line of feedback. */
static int s_first;
static uint8_t s_sel_id, s_sel_item;
static int s_sel_slot = -1;
static int s_waiting;
static char s_note[40];
static uint32_t s_note_at;

void companion_set_page(int page) { s_page = page < 0 || page >= PAGES ? 0 : page; s_sel_slot = -1; }

static void note(const char *s) {
    snprintf(s_note, sizeof(s_note), "%s", s);
    s_note_at = REAL_FRAMES();
}

/* ------------------------------------------------------------------ */
/* The party                                                            */

static uint16_t member_data(uint8_t id) { return (uint16_t)(CPU_party_data - 0x40 + id * 0x40); }
static uint8_t mb(uint8_t id, int off) { return WRAMB((uint16_t)(member_data(id) + off)); }
static unsigned mw(uint8_t id, int off) { return mb(id, off) | (unsigned)mb(id, off + 1) << 8; }

/* The members the Goods and State commands list (GetXCharacter: ids
 * 1-5, in party order). */
static int members(uint8_t ids[4]) {
    int n = 0;
    for (int x = 0; x < 4; x++) {
        const uint8_t id = WRAMB((uint16_t)(CPU_party_members + x));
        if (id && id < 6) ids[n++] = id;
    }
    return n;
}

static int in_game(void) {
    uint8_t ids[4];
    return !g_main_menu && members(ids) > 0;
}

/* B30_1b40: the EXP a level ends at, (level+2)(level+1)^2 times the
 * member's CharacterRates exp byte, over 256 (24 bits each step, as
 * Mult24x8). */
static uint32_t exp_for_next(uint8_t id, uint8_t level) {
    uint32_t v = (uint32_t)(level + 2) * (uint32_t)(level + 1);
    v = (v * (uint32_t)(level + 1)) & 0xffffff;
    const uint8_t rate = prg8(BANK_CharacterRates, CPU_CharacterRates + id * 8u);
    return (uint32_t)(((uint64_t)v * rate) >> 8) & 0xffffff;
}

/* ------------------------------------------------------------------ */
/* Drawing                                                              */

static void fill(int x, int y, int w, int h, uint8_t colour) {
    const uint32_t c = g_nes_rgb[colour];
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++)
            if (i >= 0 && j >= 0 && i < g_dst.w && j < g_dst.h) g_dst.px[j * g_dst.w + i] = c;
}

static void text_right(int x_end, int y, const char *s) { options_ui_raw(x_end - (int)strlen(s) * 8, y, s); }

static void tab_rect(int i, int *x, int *w) {
    const int tw = (s_w / 8) / PAGES;
    *x = i * tw * 8;
    *w = i == PAGES - 1 ? s_w / 8 - tw * (PAGES - 1) : tw;
}

static const char *const k_tab[PAGES] = { "Map", "State", "Goods" };

static void draw_tabs(void) {
    for (int i = 0; i < PAGES; i++) {
        int x, w;
        tab_rect(i, &x, &w);
        options_ui_window(x, 0, w, 3);
        const int cells = options_ui_cells(k_tab[i]);
        const int tx = x + (w * 8 - cells * 8) / 2;
        options_ui_text(tx, 8, k_tab[i]);
        if (i == s_page) options_ui_tile(tx - 12, 8, 0xe0); /* the cursor */
    }
}

static void message_window(const char *s) {
    const int cells = options_ui_cells(s), w = cells + 4;
    const int x = (s_w - w * 8) / 2, y = TAB_H + (s_h - TAB_H - 40) / 2;
    options_ui_window(x, y, w, 5);
    options_ui_text(x + 16, y + 16, s);
}

/* --- Map --- */

static void map_area(int *x, int *y, int *w, int *h) {
    *x = 0;
    *y = TAB_H;
    *w = s_w - SLIDER_W;
    *h = s_h - TAB_H;
}

static float min_scale(void) {
    int mw, mh, ax, ay, aw, ah;
    world_map_size(&mw, &mh);
    map_area(&ax, &ay, &aw, &ah);
    float s = mw > 0 && mh > 0 ? fminf((float)aw / mw, (float)ah / mh) : 1.0f;
    if (s > 1.0f) s = 1.0f;
    if (s < 1.0f / 16) s = 1.0f / 16;
    return s;
}
static const float k_max_scale = 8.0f; /* 2 screen pixels per game pixel */

static void clamp_scale(void) {
    const float lo = min_scale();
    if (s_scale < lo) s_scale = lo;
    if (s_scale > k_max_scale) s_scale = k_max_scale;
}

/* Slider position 0 (whole map) .. 1 (closest). */
static float slider_t(void) {
    const float lo = min_scale();
    return k_max_scale > lo ? logf(s_scale / lo) / logf(k_max_scale / lo) : 1.0f;
}
static void slider_track(int *top, int *bottom) {
    *top = TAB_H + 24;
    *bottom = s_h - 32;
}

static void clamp_view(void) {
    int mw, mh, ax, ay, aw, ah;
    world_map_size(&mw, &mh);
    map_area(&ax, &ay, &aw, &ah);
    const float vw = aw / s_scale, vh = ah / s_scale;
    if (mw <= vw) s_cx = mw / 2.0f;
    else s_cx = fminf(fmaxf(s_cx, vw / 2), mw - vw / 2);
    if (mh <= vh) s_cy = mh / 2.0f;
    else s_cy = fminf(fmaxf(s_cy, vh / 2), mh - vh / 2);
}

static void zoom_at(float factor, float x, float y) {
    int ax, ay, aw, ah;
    map_area(&ax, &ay, &aw, &ah);
    const float old = s_scale;
    s_scale *= factor;
    clamp_scale();
    if (!s_follow) {
        /* Keep the map under the pointer where it is. */
        const float dx = x - (ax + aw / 2), dy = y - (ay + ah / 2);
        s_cx += dx / old - dx / s_scale;
        s_cy += dy / old - dy / s_scale;
    }
}

static int follow_button(int *x, int *y, int *w) {
    *w = options_ui_cells("Follow") + 3;
    *x = 4;
    *y = s_h - 28;
    return !s_follow;
}

static void draw_map(void) {
    const int have = world_map_track();
    if (have <= 0) {
        message_window(have < 0 ? "Drawing the map" : in_game() ? "No map here" : "No game yet");
        return;
    }
    /* A new place: follow the party, at the game's size where the place
     * fits (a house), else at half of it. */
    static int s_gen = -1;
    if (s_gen != world_map_generation()) {
        s_gen = world_map_generation();
        int mw, mh, ax, ay, aw, ah;
        world_map_size(&mw, &mh);
        map_area(&ax, &ay, &aw, &ah);
        const float fit = mw > 0 && mh > 0 ? fminf((float)aw / mw, (float)ah / mh) : 2.0f;
        s_scale = fminf(4.0f, fmaxf(2.0f, fit));
        s_follow = 1;
    }
    clamp_scale();
    if (s_follow) {
        world_map_party(&s_cx, &s_cy);
    }
    clamp_view();
    int ax, ay, aw, ah;
    map_area(&ax, &ay, &aw, &ah);
    world_map_draw_view(ax, ay, aw, ah, s_cx, s_cy, s_scale);
    /* The zoom slider: + at the top, - at the bottom, the knob between. */
    const int sx = s_w - SLIDER_W;
    options_ui_window(sx, TAB_H, 3, (s_h - TAB_H) / 8);
    options_ui_raw(sx + 8, TAB_H + 8, "+");
    options_ui_raw(sx + 8, s_h - 16 - (s_h - TAB_H) % 8, "-");
    int top, bottom;
    slider_track(&top, &bottom);
    fill(sx + 11, top, 2, bottom - top, 0x00);
    const int ky = bottom - (int)(slider_t() * (bottom - top));
    fill(sx + 6, ky - 3, 12, 6, 0x0f);
    fill(sx + 7, ky - 2, 10, 4, 0x30);
    int fx, fy, fw;
    if (follow_button(&fx, &fy, &fw)) {
        options_ui_window(fx, fy, fw, 3);
        options_ui_text(fx + 12, fy + 8, "Follow");
    }
}

/* --- State and Goods: one window per member --- */

static int columns(int n) {
    int c = s_w / (MEMBER_W * 8 + 4);
    if (c < 1) c = 1;
    return c < n ? c : n;
}

/* The members shown, their windows' left edges and the paging buttons. */
static int layout(uint8_t ids[4], int *n_shown, int xs[4], int *paging) {
    const int n = members(ids);
    const int c = columns(n);
    if (s_first > n - c) s_first = n - c;
    if (s_first < 0) s_first = 0;
    const int total = c * MEMBER_W * 8 + (c - 1) * 4, x0 = (s_w - total) / 2;
    for (int i = 0; i < c; i++) xs[i] = x0 + i * (MEMBER_W * 8 + 4);
    *n_shown = c;
    *paging = c < n;
    return n;
}

static void draw_paging(void) {
    options_ui_window(0, s_h - 24, 7, 3);
    options_ui_text(8, s_h - 16, "Prev");
    options_ui_window(s_w - 56, s_h - 24, 7, 3);
    options_ui_text(s_w - 48, s_h - 16, "Next");
}

static void draw_name(int x, int y, uint8_t id) {
    uint8_t name[9] = { 0 };
    for (int k = 0; k < 8; k++) name[k] = mb(id, 0x38 + k);
    options_draw_game_text(x, y, name, 8);
}

/* battle_status_string_lut: the highest status bit set names it. */
static void draw_status(int x, int y, uint8_t id) {
    const uint8_t st = mb(id, 1);
    for (int b = 7; b >= 0; b--) {
        if (!(st >> b & 1)) continue;
        const unsigned p = prg8(BANK_battle_status_string_lut, CPU_battle_status_string_lut + b * 2u) |
                           (unsigned)prg8(BANK_battle_status_string_lut, CPU_battle_status_string_lut + b * 2u + 1) << 8;
        uint8_t s[9] = { 0 };
        for (int k = 0; k < 8; k++) s[k] = prg8(BANK_STATUS_FAINTD, p + (unsigned)k);
        options_draw_game_text(x, y, s, 8);
        return;
    }
    options_ui_text(x, y, "Normal");
}

/* The eight melodies, as the game's State window shows them
 * (CommandState): a note for each learned (learned_melodies, bit 0 the
 * first), a dot for the rest. Along the bottom, between Prev and Next. */
static void draw_melodies(void) {
    const uint8_t bits = g_wram[RAM_learned_melodies - 0x6000];
    const char *label = "Melodies";
    const int cells = options_ui_cells(label), ww = cells + 1 + 8 + 2;
    const int x = (s_w - ww * 8) / 2, y = s_h - 24;
    options_ui_window(x, y, ww, 3);
    options_ui_text(x + 8, y + 8, label);
    for (int i = 0; i < 8; i++) {
        const int on = bits >> i & 1;
        /* music_note : dot_tile (us/fontmap.asm $96/$A5, jp $77/$70) */
        if (VER_JP) options_ui_melody(x + (cells + 2 + i) * 8, y + 8, on);
        else options_ui_tile(x + (cells + 2 + i) * 8, y + 8, on ? 0x96 : 0xa5);
    }
}

static void draw_state(void) {
    if (!in_game()) { message_window("No game yet"); return; }
    uint8_t ids[4];
    int shown, xs[4], paging;
    layout(ids, &shown, xs, &paging);
    const int h = 16 + 13 * ROW_H + 4;
    const int y0 = TAB_H + 2;
    for (int i = 0; i < shown; i++) {
        const uint8_t id = ids[s_first + i];
        const int x = xs[i], xr = x + (MEMBER_W - 1) * 8, xl = x + 8;
        options_ui_window(x, y0, MEMBER_W, (h + 7) / 8);
        draw_name(xl + 8, y0, id);
        char v[24];
        int y = y0 + 12;
        const uint8_t level = mb(id, 0x10);
        const uint32_t exp = mb(id, 0x11) | (uint32_t)mb(id, 0x12) << 8 | (uint32_t)mb(id, 0x13) << 16;
        static const struct { const char *label; int off, word; } k_rows[] = {
            { "Offense", 0x07, 1 }, { "Defense", 0x09, 1 }, { "Fight", 0x0b, 0 }, { "Speed", 0x0c, 0 },
            { "Wisdom", 0x0d, 0 }, { "Strength", 0x0e, 0 }, { "Force", 0x0f, 0 },
        };
        options_ui_text(xl, y, "Lvl"); snprintf(v, sizeof(v), "%u", level); text_right(xr, y, v); y += ROW_H;
        options_ui_text(xl, y, "HP"); snprintf(v, sizeof(v), "%u/%u", mw(id, 0x14), mw(id, 0x03)); text_right(xr, y, v); y += ROW_H;
        options_ui_text(xl, y, "PP"); snprintf(v, sizeof(v), "%u/%u", mw(id, 0x16), mw(id, 0x05)); text_right(xr, y, v); y += ROW_H;
        for (size_t r = 0; r < sizeof(k_rows) / sizeof(k_rows[0]); r++) {
            options_ui_text(xl, y, k_rows[r].label);
            snprintf(v, sizeof(v), "%u", k_rows[r].word ? mw(id, k_rows[r].off) : mb(id, k_rows[r].off));
            text_right(xr, y, v);
            y += ROW_H;
        }
        options_ui_text(xl, y, "Exp"); snprintf(v, sizeof(v), "%lu", (unsigned long)exp); text_right(xr, y, v); y += ROW_H;
        /* TryLevelUp stops at 99. */
        options_ui_text(xl, y, "Next level");
        if (level >= 99) snprintf(v, sizeof(v), "-");
        else {
            const uint32_t need = exp_for_next(id, level);
            snprintf(v, sizeof(v), "%lu", (unsigned long)(need > exp ? need - exp : 0));
        }
        text_right(xr, y, v);
        y += ROW_H;
        draw_status(xl, y, id);
    }
    draw_melodies();
    if (paging) draw_paging();
}

static const char *const k_actions[5] = { "Use", "Eat", "Give", "Drop", "Look" };

/* Goods: rows 0-7 the items, 9-12 what is worn (weapon, coin, ring,
 * pendant: +$28). */
static int goods_row_y(int y0, int row) { return y0 + 12 + row * ROW_H; }

static void actions_rect(int *x, int *y, int *w, int *h) {
    *w = 8;
    *h = 2 + 5 * 2;
    *x = s_w - *w * 8 - 4;
    *y = TAB_H + 4;
}

/* The money in hand (save_meta wallet_money), as the Cash window has it:
 * along the bottom, between Prev and Next. */
static void draw_cash(void) {
    const uint8_t *m = &g_wram[CPU_wallet_money - 0x6000];
    const unsigned cash = m[0] | (unsigned)m[1] << 8;
    char v[16];
    if (VER_JP) snprintf(v, sizeof(v), "%u", cash);
    else snprintf(v, sizeof(v), "$%u", cash);
    const char *label = "Cash";
    const int cells = options_ui_cells(label), vc = (int)strlen(v), ww = cells + 2 + vc + 2;
    const int x = (s_w - ww * 8) / 2, y = s_h - 24;
    options_ui_window(x, y, ww, 3);
    options_ui_text(x + 8, y + 8, label);
    options_ui_raw(x + (cells + 3) * 8, y + 8, v);
}

static void draw_goods(void) {
    if (!in_game()) { message_window("No game yet"); return; }
    uint8_t ids[4];
    int shown, xs[4], paging;
    layout(ids, &shown, xs, &paging);
    const int y0 = TAB_H + 2, h = 16 + 13 * ROW_H + 4;
    for (int i = 0; i < shown; i++) {
        const uint8_t id = ids[s_first + i];
        const int x = xs[i], xl = x + 16;
        options_ui_window(x, y0, MEMBER_W, (h + 7) / 8);
        draw_name(x + 16, y0, id);
        for (int r = 0; r < 8; r++) {
            const uint8_t item = mb(id, 0x20 + r);
            if (item) options_ui_item_name(xl, goods_row_y(y0, r), item, MEMBER_W - 3);
            if (item && id == s_sel_id && r == s_sel_slot) options_ui_tile(x + 8, goods_row_y(y0, r), 0xe0);
        }
        options_ui_text(x + 8, goods_row_y(y0, 8) + 2, "Equipped");
        for (int r = 0; r < 4; r++) {
            const uint8_t item = mb(id, 0x28 + r);
            if (item) options_ui_item_name(xl, goods_row_y(y0, 9 + r), item, MEMBER_W - 3);
        }
    }
    draw_cash();
    if (paging) draw_paging();
    /* The chosen item's actions (those the Goods menu would allow). */
    if (s_sel_slot >= 0) {
        int ax, ay, aw, ah;
        actions_rect(&ax, &ay, &aw, &ah);
        options_ui_window(ax, ay, aw, ah);
        const int allowed = GoodsActionsAllowed(s_sel_id, s_sel_item);
        for (int a = 0; a < 5; a++)
            if (allowed >> a & 1) options_ui_text(ax + 16, ay + 8 + a * 16, k_actions[a]);
    }
}

void companion_draw(uint32_t *px, int w, int h) {
    s_w = w < 160 ? 160 : w;
    s_h = h < 160 ? 160 : h;
    const DrawTarget saved = g_dst;
    g_dst = (DrawTarget){ px, w, h };
    fill(0, 0, w, h, 0x0f);
    options_ui_flavour_begin();
    /* An action handed to the game: what came of it. */
    if (s_waiting) {
        GoodsRequestPending(); /* drops one not taken in time */
        const int r = GoodsRequestResult();
        if (r) {
            s_waiting = 0;
            if (r == 2) note("Can't do that now");
        }
    }
    switch (s_page) {
    case PAGE_MAP: draw_map(); break;
    case PAGE_STATE: draw_state(); break;
    default: draw_goods(); break;
    }
    draw_tabs();
    if (s_note[0] && REAL_FRAMES() - s_note_at < 150) {
        const int cells = options_ui_cells(s_note), ww = cells + 4;
        const int x = (w - ww * 8) / 2, y = h - 28;
        options_ui_window(x, y, ww, 3);
        options_ui_text(x + 16, y + 8, s_note);
    } else {
        s_note[0] = 0;
    }
    /* An item used from here: its windows (the message, Who?) show here,
     * not over the game; a tap goes on, as A does. */
    options_ui_flavour_end();
    render_second_windows(px, w, h, TAB_H);
    g_dst = saved;
}

/* ------------------------------------------------------------------ */
/* Input                                                                */

static int inside(float x, float y, int rx, int ry, int rw, int rh) {
    return x >= rx && y >= ry && x < rx + rw && y < ry + rh;
}

static void tap_state_goods(float x, float y) {
    uint8_t ids[4];
    int shown, xs[4], paging;
    const int n = layout(ids, &shown, xs, &paging);
    if (paging && inside(x, y, 0, s_h - 24, 56, 24)) { s_first--; s_sel_slot = -1; return; }
    if (paging && inside(x, y, s_w - 56, s_h - 24, 56, 24)) { s_first++; s_sel_slot = -1; return; }
    if (s_page != PAGE_GOODS) return;
    if (s_sel_slot >= 0) {
        int ax, ay, aw, ah;
        actions_rect(&ax, &ay, &aw, &ah);
        if (inside(x, y, ax, ay, aw * 8, ah * 8)) {
            const int a = (int)(y - ay - 4) / 16;
            if (a >= 0 && a < 5 && (GoodsActionsAllowed(s_sel_id, s_sel_item) >> a & 1)) {
                GoodsRequest(s_sel_id, s_sel_item, (uint8_t)a);
                GoodsRequestResult(); /* forget an earlier one's */
                s_waiting = 1;
                s_sel_slot = -1;
            }
            return;
        }
    }
    const int y0 = TAB_H + 2;
    for (int i = 0; i < shown && s_first + i < n; i++) {
        if (x < xs[i] || x >= xs[i] + MEMBER_W * 8) continue;
        const int r = (int)(y - goods_row_y(y0, 0) + 2) / ROW_H;
        const uint8_t id = ids[s_first + i];
        if (r >= 0 && r < 8 && mb(id, 0x20 + r)) {
            if (s_sel_slot == r && s_sel_id == id) { s_sel_slot = -1; return; }
            s_sel_id = id;
            s_sel_slot = r;
            s_sel_item = mb(id, 0x20 + r);
            return;
        }
    }
    s_sel_slot = -1;
}

static void slider_set(float y) {
    int top, bottom;
    slider_track(&top, &bottom);
    float t = (bottom - y) / (float)(bottom - top);
    t = fminf(fmaxf(t, 0.0f), 1.0f);
    const float lo = min_scale();
    s_scale = lo * powf(k_max_scale / lo, t);
}

static int s_dirty = 1;
int companion_wants_frame(uint32_t frame) {
    const int want = s_page == PAGE_MAP || g_hw.divert || s_dirty || s_note[0] || frame % 3 == 0;
    if (want) s_dirty = 0;
    return want;
}

void companion_pointer(int what, float x, float y) {
    s_dirty = 1;
    if (g_hw.divert) {
        /* An item's windows here: a choice tapped (Who?), else A. */
        if (what == COMPANION_DOWN) {
            int ox, oy;
            render_second_offset(&ox, &oy);
            if (!menu_tap((int)x - ox, (int)y - oy)) input_tap_a();
        }
        return;
    }
    if (what == COMPANION_DOWN) {
        s_down_x = x;
        s_down_y = y;
        s_moved = 0;
        s_hold = HOLD_TAP;
        if (y < TAB_H) {
            for (int i = 0; i < PAGES; i++) {
                int tx, tw;
                tab_rect(i, &tx, &tw);
                if (x >= tx && x < tx + tw * 8) companion_set_page(i);
            }
            s_hold = HOLD_NONE;
            return;
        }
        if (s_page == PAGE_MAP && world_map_track() > 0) {
            int fx, fy, fw;
            if (follow_button(&fx, &fy, &fw) && inside(x, y, fx, fy, fw * 8, 24)) {
                s_follow = 1;
                s_hold = HOLD_NONE;
                return;
            }
            if (x >= s_w - SLIDER_W) {
                if (y < TAB_H + 20) { zoom_at(2.0f, s_w / 2.0f, s_h / 2.0f); s_hold = HOLD_NONE; }
                else if (y > s_h - 28) { zoom_at(0.5f, s_w / 2.0f, s_h / 2.0f); s_hold = HOLD_NONE; }
                else { s_hold = HOLD_SLIDER; slider_set(y); }
                return;
            }
            s_hold = HOLD_MAP;
            s_down_cx = s_cx;
            s_down_cy = s_cy;
        }
        return;
    }
    if (what == COMPANION_MOVE) {
        if (s_hold == HOLD_NONE) return;
        if (fabsf(x - s_down_x) > 4 || fabsf(y - s_down_y) > 4) s_moved = 1;
        if (s_hold == HOLD_SLIDER) slider_set(y);
        else if (s_hold == HOLD_MAP && s_moved) {
            s_follow = 0;
            s_cx = s_down_cx - (x - s_down_x) / s_scale;
            s_cy = s_down_cy - (y - s_down_y) / s_scale;
            clamp_view();
        }
        return;
    }
    /* Up: a tap if it didn't move. */
    if (!s_moved && (s_hold == HOLD_TAP || s_hold == HOLD_MAP) && s_page != PAGE_MAP) tap_state_goods(s_down_x, s_down_y);
    s_hold = HOLD_NONE;
}

void companion_wheel(float x, float y, float dy) {
    s_dirty = 1;
    if (s_page != PAGE_MAP || world_map_track() <= 0) return;
    zoom_at(powf(1.25f, dy), x, y);
}
