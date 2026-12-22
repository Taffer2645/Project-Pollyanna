/* On-screen touch controls (port only; see touch.h). */
#include "platform/touch.h"
#include "platform/input.h"
#include "platform/config.h"
#include "platform/video.h"
#include "game/tap_walk.h"
#include "gfx/render.h"
#include "gfx/options_menu.h"
#include <math.h>

/* C_MENU opens Settings; C_CMD is the game's command window (A on the
 * field, B in a menu). */
enum { C_NONE, C_DPAD, C_A, C_B, C_START, C_SELECT, C_TALK, C_TURBO, C_MENU, C_CMD, C_COUNT };

typedef struct { float x, y, w, h; int round; } Shape; /* centre, size */

#define MAX_FINGERS 10
/* The finger walking the party (tap to walk), not on a control. */
static SDL_FingerID s_walk_finger;
static int s_walk_on, s_mouse_walk;
/* Played by taps or the mouse (tap to walk): MENU, SETTINGS and TURBO
 * show on their own, as nothing else opens the menus or speeds up. */
static int s_pointer;
static struct { SDL_FingerID id; float x, y; int on, ctl; } s_finger[MAX_FINGERS];
#ifdef SDL_PLATFORM_ANDROID
static int s_visible = 1;
#else
static int s_visible;
#endif
static int s_turbo, s_w, s_h;
static Shape s_shape[C_COUNT];

static void layout(int w, int h) {
    s_w = w; s_h = h;
    const float u = (float)(w < h ? w : h), m = 0.05f * u;
    const float r = 0.2f * u, b = 0.085f * u;
    const float pw = 0.15f * u, ph = 0.06f * u;
    s_shape[C_DPAD]   = (Shape){ m + r, h - m - r, 2 * r, 2 * r, 1 };
    s_shape[C_A]      = (Shape){ w - m - b, h - m - b * 3.2f, 2 * b, 2 * b, 1 };
    s_shape[C_B]      = (Shape){ w - m - b * 3.4f, h - m - b * 1.2f, 2 * b, 2 * b, 1 };
    s_shape[C_TALK]   = (Shape){ w - m - b * 3.6f, h - m - b * 4.4f, 1.4f * b, 1.4f * b, 1 };
    s_shape[C_SELECT] = (Shape){ w * 0.5f - 0.1f * u, h - m * 0.6f - ph * 0.5f, pw, ph, 0 };
    s_shape[C_START]  = (Shape){ w * 0.5f + 0.1f * u, h - m * 0.6f - ph * 0.5f, pw, ph, 0 };
    s_shape[C_CMD]    = (Shape){ m + pw * 0.5f, m + ph * 0.5f, pw, ph, 0 };
    s_shape[C_MENU]   = (Shape){ m + pw * 1.25f + pw * 0.7f, m + ph * 0.5f, pw * 1.4f, ph, 0 };
    s_shape[C_TURBO]  = (Shape){ w - m - pw * 0.5f, m + ph * 0.5f, pw, ph, 0 };
}

static int shown(int c) { return c != C_TALK || g_config.talk_button; }
static int mini_control(int c) { return c == C_CMD || c == C_MENU || c == C_TURBO; }

/* MENU: the command window on the field (A), out of a menu elsewhere (B). */
static void command_button(void) {
    double x0, y0;
    if (g_walk_ready && render_field_view(&x0, &y0)) input_tap_a();
    else input_tap_b();
}

/* SETTINGS and TURBO pressed while only those show. */
static void mini_press(int c) {
    if (c == C_CMD) command_button();
    else if (c == C_TURBO) s_turbo = !s_turbo;
    else if (c == C_MENU) { if (options_is_open()) options_update(PAD_B); else options_open(); }
}

/* The control under a point (pixels); hit areas reach a bit past the art. */
static int hit(float x, float y) {
    int best = C_NONE;
    float best_d = 1e9f;
    for (int c = C_DPAD; c < C_COUNT; c++) {
        const Shape *s = &s_shape[c];
        if (!shown(c)) continue;
        const float dx = x - s->x, dy = y - s->y;
        float d;
        if (s->round) {
            d = sqrtf(dx * dx + dy * dy) / (s->w * 0.5f);
            if (d > (c == C_DPAD ? 1.5f : 1.35f)) continue;
        } else {
            const float ax = fabsf(dx) / (s->w * 0.5f), ay = fabsf(dy) / (s->h * 0.5f);
            if (ax > 1.3f || ay > 1.6f) continue;
            d = ax > ay ? ax : ay;
        }
        if (d < best_d) { best_d = d; best = c; }
    }
    return best;
}

static int finger_slot(SDL_FingerID id, int add) {
    for (int i = 0; i < MAX_FINGERS; i++)
        if (s_finger[i].on && s_finger[i].id == id) return i;
    if (add)
        for (int i = 0; i < MAX_FINGERS; i++)
            if (!s_finger[i].on) return i;
    return -1;
}

static void hide(void) {
    s_pointer = 0;
    if (g_config.touch_controls == TOUCH_ON) return; /* always shown */
    s_visible = 0;
    s_turbo = 0;
    for (int i = 0; i < MAX_FINGERS; i++) s_finger[i].on = 0;
}

/* A finger (or the mouse) at x, y in the output's pixels. */
static void press(SDL_FingerID id, int down, float x, float y) {
    s_visible = 1;
    const int i = finger_slot(id, down);
    if (i < 0) return;
    if (down) {
        s_finger[i].on = 1;
        s_finger[i].id = id;
        s_finger[i].ctl = hit(x, y);
        if (s_finger[i].ctl == C_TURBO) s_turbo = !s_turbo;
        if (s_finger[i].ctl == C_CMD) command_button();
    } else if (s_finger[i].ctl != C_DPAD && s_finger[i].ctl != C_TURBO) {
        /* A thumb can slide between the buttons; the D-pad keeps the
         * finger that started on it wherever it goes. */
        const int c = hit(x, y);
        s_finger[i].ctl = c == C_DPAD || c == C_TURBO ? C_NONE : c;
    }
    s_finger[i].x = x;
    s_finger[i].y = y;
}

static void release(SDL_FingerID id) {
    const int i = finger_slot(id, 0);
    if (i >= 0) s_finger[i].on = 0;
}

/* Tap to walk: a point in the game's window (its coordinates) to the
 * picture. */
static void walk_at(int what, float wx, float wy) {
    float fx, fy;
    const int on = video_point_to_fb(wx, wy, &fx, &fy);
    if (what == TAP_UP) { tap_walk_pointer(TAP_UP, fx, fy); return; }
    if (on) tap_walk_pointer(what, fx, fy);
}

static int game_window(SDL_WindowID id) {
    SDL_Window *w = video_window();
    return w && id == SDL_GetWindowID(w);
}

void touch_handle_event(const SDL_Event *e) {
    /* The mouse: click to walk (or A in a window), right click B. Touches
     * passed on as mouse clicks are handled as touches below. */
    switch (e->type) {
    case SDL_EVENT_MOUSE_BUTTON_DOWN: case SDL_EVENT_MOUSE_BUTTON_UP:
        if (e->button.which == SDL_TOUCH_MOUSEID || !game_window(e->button.windowID)) return;
        if (e->button.button == SDL_BUTTON_RIGHT) {
            if (e->type == SDL_EVENT_MOUSE_BUTTON_DOWN) input_tap_b();
            return;
        }
        if (e->button.button != SDL_BUTTON_LEFT) return;
        if (e->type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
            SDL_ShowCursor();
            /* MENU, SETTINGS, TURBO along the top (once the mouse plays). */
            int ww = 0, wh = 0;
            SDL_GetWindowSize(video_window(), &ww, &wh);
            if (s_pointer && ww > 0 && wh > 0 && s_w > 0) {
                const int c = hit(e->button.x / ww * s_w, e->button.y / wh * s_h);
                if (mini_control(c)) { mini_press(c); return; }
            }
            s_pointer = 1;
        }
        s_mouse_walk = e->type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        walk_at(s_mouse_walk ? TAP_DOWN : TAP_UP, e->button.x, e->button.y);
        return;
    case SDL_EVENT_MOUSE_MOTION:
        if (e->motion.which == SDL_TOUCH_MOUSEID || !game_window(e->motion.windowID)) return;
        SDL_ShowCursor(); /* (the game hides it; keys hide it again) */
        if (s_mouse_walk) walk_at(TAP_MOVE, e->motion.x, e->motion.y);
        return;
    default:
        break;
    }
    if (g_config.touch_controls == TOUCH_OFF && s_visible) hide();
    switch (e->type) {
    case SDL_EVENT_KEY_DOWN:
        /* Android's Back key opens Settings; it isn't a keyboard. */
        if (e->key.scancode != SDL_SCANCODE_AC_BACK) { hide(); SDL_HideCursor(); }
        return;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        hide();
        return;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        if (e->gaxis.value > 16000 || e->gaxis.value < -16000) hide();
        return;
    case SDL_EVENT_FINGER_DOWN: case SDL_EVENT_FINGER_MOTION: {
        if (!game_window(e->tfinger.windowID)) return;
        const float x = e->tfinger.x * (float)s_w, y = e->tfinger.y * (float)s_h;
        int ww = 0, wh = 0;
        SDL_GetWindowSize(video_window(), &ww, &wh);
        /* Only MENU, SETTINGS and TURBO showing (controls off, or hidden
         * while tapping to walk): those. */
        if (e->type == SDL_EVENT_FINGER_DOWN && (!s_visible || g_config.touch_controls == TOUCH_OFF) && s_pointer) {
            const int c = hit(x, y);
            if (mini_control(c)) { mini_press(c); return; }
        }
        /* Not on a control (or with them off): the party walks there. */
        if (e->type == SDL_EVENT_FINGER_DOWN && (g_config.touch_controls == TOUCH_OFF || !s_visible || hit(x, y) == C_NONE)) {
            if (g_config.touch_controls != TOUCH_OFF) s_visible = 1;
            s_pointer = 1;
            s_walk_finger = e->tfinger.fingerID;
            s_walk_on = 1;
            walk_at(TAP_DOWN, e->tfinger.x * ww, e->tfinger.y * wh);
            return;
        }
        if (s_walk_on && e->tfinger.fingerID == s_walk_finger) {
            walk_at(TAP_MOVE, e->tfinger.x * ww, e->tfinger.y * wh);
            return;
        }
        if (g_config.touch_controls == TOUCH_OFF) return;
        press(e->tfinger.fingerID, e->type == SDL_EVENT_FINGER_DOWN, x, y);
        return;
    }
    case SDL_EVENT_FINGER_UP: case SDL_EVENT_FINGER_CANCELED:
        if (s_walk_on && e->tfinger.fingerID == s_walk_finger) {
            s_walk_on = 0;
            tap_walk_pointer(TAP_UP, 0, 0);
            return;
        }
        release(e->tfinger.fingerID);
        return;
    default:
        return;
    }
}

static uint8_t dpad_dirs(float x, float y) {
    const Shape *s = &s_shape[C_DPAD];
    const float dx = x - s->x, dy = y - s->y, d = sqrtf(dx * dx + dy * dy);
    if (d < s->w * 0.5f * 0.25f) return 0; /* the middle is neutral */
    /* Eight 45-degree sectors: a direction counts within 67.5 degrees. */
    const float nx = dx / d, ny = dy / d, k = 0.3827f; /* sin 22.5 */
    uint8_t p = 0;
    if (ny < -k) p |= PAD_UP;
    if (ny > k) p |= PAD_DOWN;
    if (nx < -k) p |= PAD_LEFT;
    if (nx > k) p |= PAD_RIGHT;
    return p;
}

void touch_state(uint8_t *pad, uint32_t *actions) {
    uint8_t p = 0;
    uint32_t a = 0;
    if (g_config.touch_controls == TOUCH_ON) s_visible = 1;
    if (s_visible && g_config.touch_controls != TOUCH_OFF) {
        for (int i = 0; i < MAX_FINGERS; i++) {
            if (!s_finger[i].on) continue;
            switch (s_finger[i].ctl) {
            case C_DPAD: p |= dpad_dirs(s_finger[i].x, s_finger[i].y); break;
            case C_A: p |= PAD_A; break;
            case C_B: p |= PAD_B; break;
            case C_START: p |= PAD_START; break;
            case C_SELECT: p |= PAD_SELECT; break;
            case C_TALK: a |= ACT_TALK; break;
            case C_MENU: a |= ACT_OPTIONS; break;
            default: break;
            }
        }
    }
    if (s_turbo && (s_visible || s_pointer)) a |= ACT_FAST_FORWARD;
    *pad = p;
    *actions = a;
}

/* ---- Drawing -------------------------------------------------------- */

static void fill_circle(SDL_Renderer *r, float cx, float cy, float rad, SDL_FColor col) {
    enum { N = 40 };
    SDL_Vertex v[N + 1];
    int idx[N * 3];
    v[0] = (SDL_Vertex){ { cx, cy }, col, { 0, 0 } };
    for (int i = 0; i < N; i++) {
        const float t = (float)i * 6.2831853f / N;
        v[i + 1] = (SDL_Vertex){ { cx + rad * cosf(t), cy + rad * sinf(t) }, col, { 0, 0 } };
        idx[i * 3] = 0;
        idx[i * 3 + 1] = i + 1;
        idx[i * 3 + 2] = (i + 1) % N + 1;
    }
    SDL_RenderGeometry(r, NULL, v, N + 1, idx, N * 3);
}

static void fill_rect(SDL_Renderer *r, float x, float y, float w, float h, SDL_FColor col) {
    SDL_SetRenderDrawColorFloat(r, col.r, col.g, col.b, col.a);
    const SDL_FRect f = { x, y, w, h };
    SDL_RenderFillRect(r, &f);
}

static void label(SDL_Renderer *r, const Shape *s, const char *text, float scale) {
    const float tw = (float)SDL_strlen(text) * 8.0f * scale;
    const float x = (s->x - tw * 0.5f) / scale, y = (s->y - 4.0f * scale) / scale;
    SDL_SetRenderScale(r, scale, scale);
    /* A dark shadow keeps it readable on light ground (grass, snow). */
    SDL_SetRenderDrawColorFloat(r, 0, 0, 0, 0.5f);
    SDL_RenderDebugText(r, x + 1, y + 1, text);
    SDL_SetRenderDrawColorFloat(r, 1, 1, 1, 0.85f);
    SDL_RenderDebugText(r, x, y, text);
    SDL_SetRenderScale(r, 1, 1);
}

void touch_draw(SDL_Renderer *r, int w, int h) {
    if (w != s_w || h != s_h) layout(w, h);
    /* Debug: M1_TOUCH=1 shows them on a desktop too. */
    static int forced = -1;
    if (forced < 0) forced = SDL_getenv("M1_TOUCH") != NULL;
    if (g_config.touch_controls == TOUCH_ON) s_visible = 1;
    const int full = (s_visible && g_config.touch_controls != TOUCH_OFF) || forced;
    if (!full && !s_pointer) return;
    uint8_t pad;
    uint32_t act;
    touch_state(&pad, &act);
    int held[C_COUNT] = { 0 };
    for (int i = 0; i < MAX_FINGERS; i++)
        if (s_finger[i].on) held[s_finger[i].ctl] = 1;
    held[C_TURBO] = s_turbo;

    const SDL_FColor base = { 1, 1, 1, 0.2f }, lit = { 1, 1, 1, 0.45f };
    /* With only the top buttons showing, faint while a window is open
     * (they sit over the top of the game's windows). */
    double fx0, fy0;
    const int faint = !full && !(g_walk_ready && render_field_view(&fx0, &fy0));
    const SDL_FColor top = { 1, 1, 1, faint ? 0.08f : 0.2f };
    /* Under each control a dark edge, so it shows on light ground too. */
    const SDL_FColor edge = { 0, 0, 0, 0.3f };
    const float u = (float)(w < h ? w : h), e = u * 0.006f + 1;
    float ts = floorf(u * 0.028f / 8.0f);
    if (ts < 1) ts = 1;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);

    if (full) {
        /* The D-pad: a faint disc with a cross, the held arms lit. */
        const Shape *d = &s_shape[C_DPAD];
        const float dr = d->w * 0.5f, arm = dr * 0.62f, half = arm * 0.5f;
        fill_circle(r, d->x, d->y, dr, (SDL_FColor){ 0, 0, 0, 0.12f });
        fill_rect(r, d->x - dr * 0.9f - e, d->y - half - e, dr * 1.8f + 2 * e, arm + 2 * e, edge);
        fill_rect(r, d->x - half - e, d->y - dr * 0.9f - e, arm + 2 * e, dr * 1.8f + 2 * e, edge);
        fill_rect(r, d->x - dr * 0.9f, d->y - half, dr * 1.8f, arm, base);
        fill_rect(r, d->x - half, d->y - dr * 0.9f, arm, dr * 1.8f, base);
        const float a_len = dr * 0.9f - half;
        if (pad & PAD_UP) fill_rect(r, d->x - half, d->y - dr * 0.9f, arm, a_len, lit);
        if (pad & PAD_DOWN) fill_rect(r, d->x - half, d->y + half, arm, a_len, lit);
        if (pad & PAD_LEFT) fill_rect(r, d->x - dr * 0.9f, d->y - half, a_len, arm, lit);
        if (pad & PAD_RIGHT) fill_rect(r, d->x + half, d->y - half, a_len, arm, lit);
    }
    static const char *const k_text[C_COUNT] = {
        NULL, NULL, "A", "B", "START", "SELECT", "TALK", "TURBO", "SETTINGS", "MENU"
    };
    for (int c = C_A; c < C_COUNT; c++) {
        if (!shown(c) || (!full && !mini_control(c))) continue;
        const Shape *s = &s_shape[c];
        const SDL_FColor col = held[c] ? lit : (!full ? top : base);
        if (s->round) {
            fill_circle(r, s->x, s->y, s->w * 0.5f + e, edge);
            fill_circle(r, s->x, s->y, s->w * 0.5f, col);
        } else {
            fill_rect(r, s->x - s->w * 0.5f - e, s->y - s->h * 0.5f - e, s->w + 2 * e, s->h + 2 * e, edge);
            fill_rect(r, s->x - s->w * 0.5f, s->y - s->h * 0.5f, s->w, s->h, col);
        }
    }
    for (int c = C_A; c < C_COUNT; c++)
        if (shown(c) && (full || mini_control(c))) label(r, &s_shape[c], k_text[c], c == C_A || c == C_B ? ts * 2 : ts);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
}
