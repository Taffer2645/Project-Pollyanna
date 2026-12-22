#include "platform/input.h"
#include <math.h>
#include "platform/touch.h"
#include "platform/config.h"
#include "platform/script.h"
#include "engine/nmi.h"
#include "game/tap_walk.h"
#include "rom/rom.h"
#include <stdio.h>
#include <stdlib.h>

InputState g_input;

#define MAX_PADS 4
static SDL_Gamepad *s_pads[MAX_PADS];
/* Controllers map_unknown gave a layout: their "stick" is a guess, and may
 * be a pedal or a lever that rests at one end (the party walked by itself).
 * It counts once it has been at the centre for SETTLE game frames in all:
 * s_settle, how many are left. */
#define SETTLE 30
#define STICK_DEAD 9000.0  /* of 32767: about 27% */
static SDL_GUID s_guessed[16];
static int s_guessed_n;
static int s_settle[MAX_PADS];

/* What each rebindable action sets (config.h BindAction order). */
static const struct { uint8_t pad; uint32_t action; } k_bind_out[BIND_COUNT] = {
    { PAD_UP, 0 }, { PAD_DOWN, 0 }, { PAD_LEFT, 0 }, { PAD_RIGHT, 0 },
    { PAD_A, 0 }, { PAD_B, 0 }, { PAD_START, 0 }, { PAD_SELECT, 0 },
    { 0, ACT_TALK }, { 0, ACT_FAST_FORWARD }, { 0, ACT_OPTIONS }, { 0, ACT_FULLSCREEN },
};

/* Rebinding capture: 0 off, 1 waiting for a key, 2 for a gamepad input. */
static int s_capture, s_capture_done, s_capture_code;
#define CAPTURE_TIMEOUT_MS 5000
static int s_hold_off; /* after a capture: ignore input until all is released */
static int s_back;     /* Android's Back since the last input_update */
/* Button names: the gamepad used last, and whether the keyboard was used
 * since then. */
static SDL_JoystickID s_last_pad;
static int s_keyboard_last = 1;

void input_rumble(float strength, int ms) {
    if (!g_config.rumble) return;
    if (getenv("M1_DEBUG")) fprintf(stderr, "[rumble] %.2f %d ms\n", strength, ms);
    const Uint16 v = (Uint16)(strength * 0xffff);
    for (int i = 0; i < MAX_PADS; i++)
        if (s_pads[i]) SDL_RumbleGamepad(s_pads[i], v, v, (Uint32)ms);
}

static void open_pad(SDL_JoystickID id) {
    for (int i = 0; i < MAX_PADS; i++)
        if (s_pads[i] && SDL_GetGamepadID(s_pads[i]) == id) return; /* already open */
    for (int i = 0; i < MAX_PADS; i++)
        if (!s_pads[i]) {
            s_pads[i] = SDL_OpenGamepad(id);
            s_settle[i] = 0;
            const SDL_GUID g = SDL_GetJoystickGUIDForID(id);
            for (int k = 0; k < s_guessed_n; k++)
                if (!memcmp(&g, &s_guessed[k], sizeof(g))) s_settle[i] = SETTLE;
            return;
        }
}

/* A controller SDL sees but has no layout for: give it the usual one
 * (buttons 0-3 the face buttons, 4-5 the shoulders, 6-7 Back and Start,
 * the first stick and hat), so it works rather than being ignored. Not
 * what isn't one: a throttle (its switches stay on), or something with
 * nothing to press (pedals, a motion sensor). */
static void map_unknown(SDL_JoystickID id) {
    if (SDL_IsGamepad(id)) return;
    SDL_Joystick *j = SDL_OpenJoystick(id);
    if (!j) return;
    const int nb = SDL_GetNumJoystickButtons(j), na = SDL_GetNumJoystickAxes(j), nh = SDL_GetNumJoystickHats(j);
    const SDL_JoystickType type = SDL_GetJoystickType(j);
    const int stick = na >= 2 && type != SDL_JOYSTICK_TYPE_WHEEL && type != SDL_JOYSTICK_TYPE_GUITAR && type != SDL_JOYSTICK_TYPE_DRUM_KIT;
    const SDL_GUID id_guid = SDL_GetJoystickGUID(j);
    char guid[64], map[512];
    SDL_GUIDToString(id_guid, guid, sizeof(guid));
    int n = snprintf(map, sizeof(map), "%s,%s", guid, SDL_GetJoystickName(j) ? SDL_GetJoystickName(j) : "Controller");
    static const char *const k_btn[] = { "a", "b", "x", "y", "leftshoulder", "rightshoulder", "back", "start" };
    for (int b = 0; b < nb && b < 8 && n < (int)sizeof(map); b++) n += snprintf(map + n, sizeof(map) - (size_t)n, ",%s:b%d", k_btn[b], b);
    if (stick && n < (int)sizeof(map)) n += snprintf(map + n, sizeof(map) - (size_t)n, ",leftx:a0,lefty:a1");
    if (nh >= 1 && n < (int)sizeof(map)) snprintf(map + n, sizeof(map) - (size_t)n, ",dpup:h0.1,dpright:h0.2,dpdown:h0.4,dpleft:h0.8");
    SDL_CloseJoystick(j);
    if ((nb == 0 && nh == 0) || type == SDL_JOYSTICK_TYPE_THROTTLE) return;
    if (SDL_AddGamepadMapping(map) < 0) return;
    if (s_guessed_n < (int)SDL_arraysize(s_guessed)) s_guessed[s_guessed_n++] = id_guid;
    if (SDL_IsGamepad(id)) open_pad(id);
}

/* Before SDL_Init: SDL's own drivers for Valve's controllers (Steam
 * Controller, Steam Deck) are on by default, but an environment variable
 * can turn them off; make sure they run, so the pads work without Steam. */
void input_preinit(void) {
    SDL_SetHintWithPriority(SDL_HINT_JOYSTICK_HIDAPI, "1", SDL_HINT_OVERRIDE);
    SDL_SetHintWithPriority(SDL_HINT_JOYSTICK_HIDAPI_STEAM, "1", SDL_HINT_OVERRIDE);
    SDL_SetHintWithPriority(SDL_HINT_JOYSTICK_HIDAPI_STEAMDECK, "1", SDL_HINT_OVERRIDE);
    SDL_SetHintWithPriority(SDL_HINT_GAMECONTROLLER_IGNORE_DEVICES, "", SDL_HINT_OVERRIDE);
    /* Android: Back opens Settings instead of closing the app. */
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");
}

void input_init(void) {
    int n = 0;
    SDL_JoystickID *ids = SDL_GetJoysticks(&n);
    for (int i = 0; ids && i < n; i++) {
        map_unknown(ids[i]);
        if (SDL_IsGamepad(ids[i])) open_pad(ids[i]);
    }
    SDL_free(ids);
}

int input_gamepad_count(void) {
    int n = 0;
    for (int i = 0; i < MAX_PADS; i++) n += s_pads[i] != NULL;
    return n;
}

void input_shutdown(void) {
    for (int i = 0; i < MAX_PADS; i++)
        if (s_pads[i]) { SDL_CloseGamepad(s_pads[i]); s_pads[i] = NULL; }
}

static Uint64 s_capture_start;

void input_capture_begin(int keyboard) {
    s_capture = keyboard ? 1 : 2;
    s_capture_done = 0;
    s_capture_start = SDL_GetTicks();
}

int input_capturing(void) { return s_capture != 0; }

static void capture(int code);

int input_capture_poll(int *code) {
    /* Nothing pressed for 5 seconds cancels, so a pad needs no spare button. */
    if (s_capture && SDL_GetTicks() - s_capture_start > CAPTURE_TIMEOUT_MS) capture(-1);
    if (!s_capture_done) return 0;
    s_capture_done = 0;
    *code = s_capture_code;
    return 1;
}

static void capture(int code) {
    s_capture = 0;
    s_capture_done = 1;
    s_hold_off = 1;
    s_capture_code = code;
}

/* 1 when the pad's stick has settled: it is one, and it may walk. */
static int stick_settled(int i) {
    if (!s_settle[i]) return 1;
    SDL_Joystick *j = SDL_GetGamepadJoystick(s_pads[i]);
    const double x = SDL_GetGamepadAxis(s_pads[i], SDL_GAMEPAD_AXIS_LEFTX), y = SDL_GetGamepadAxis(s_pads[i], SDL_GAMEPAD_AXIS_LEFTY);
    /* (An axis reads 0 until the controller first reports it.) */
    const int centred = SDL_GetJoystickAxisInitialState(j, 0, NULL) && SDL_GetJoystickAxisInitialState(j, 1, NULL) &&
                        x * x + y * y < STICK_DEAD * STICK_DEAD;
    if (centred) s_settle[i]--;
    return 0;
}

static int from_unsettled_stick(const SDL_Event *e) {
    if (e->type != SDL_EVENT_GAMEPAD_AXIS_MOTION || (e->gaxis.axis != SDL_GAMEPAD_AXIS_LEFTX && e->gaxis.axis != SDL_GAMEPAD_AXIS_LEFTY)) return 0;
    for (int i = 0; i < MAX_PADS; i++)
        if (s_pads[i] && s_settle[i] && SDL_GetGamepadID(s_pads[i]) == e->gaxis.which) return 1;
    return 0;
}

void input_handle_event(const SDL_Event *e) {
    if (from_unsettled_stick(e)) return;
    touch_handle_event(e);
    if (e->type == SDL_EVENT_KEY_DOWN && e->key.scancode != SDL_SCANCODE_AC_BACK) s_keyboard_last = 1;
    if (e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
        s_last_pad = e->gbutton.which;
        s_keyboard_last = 0;
    } else if (e->type == SDL_EVENT_GAMEPAD_AXIS_MOTION && (e->gaxis.value > 16000 || e->gaxis.value < -16000)) {
        s_last_pad = e->gaxis.which;
        s_keyboard_last = 0;
    }
    if (e->type == SDL_EVENT_JOYSTICK_ADDED) map_unknown(e->jdevice.which);
    if (e->type == SDL_EVENT_GAMEPAD_ADDED) {
        open_pad(e->gdevice.which);
    } else if (e->type == SDL_EVENT_GAMEPAD_REMOVED) {
        for (int i = 0; i < MAX_PADS; i++)
            if (s_pads[i] && SDL_GetGamepadID(s_pads[i]) == e->gdevice.which) {
                SDL_CloseGamepad(s_pads[i]);
                s_pads[i] = NULL;
            }
    }
    /* Back counts by its event, one press for each: a swipe goes down and
     * up at once, between two frames, so the keyboard's state may miss it.
     * (Not by both: on Android the state changes a frame before the event
     * is polled, and one swipe opened Settings and closed it again.) */
    if (!s_capture && e->type == SDL_EVENT_KEY_DOWN && !e->key.repeat && e->key.scancode == SDL_SCANCODE_AC_BACK) s_back = 1;
    if (!s_capture) return;
    if (e->type == SDL_EVENT_KEY_DOWN && !e->key.repeat) {
        /* Esc (Android's Back) cancels; it stays the options key. */
        if (e->key.scancode == SDL_SCANCODE_ESCAPE || e->key.scancode == SDL_SCANCODE_AC_BACK) capture(-1);
        else if (s_capture == 1) capture((int)e->key.scancode);
    } else if (s_capture == 2 && e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
        capture((int)e->gbutton.button);
    } else if (s_capture == 2 && e->type == SDL_EVENT_GAMEPAD_AXIS_MOTION &&
               (e->gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ||
                e->gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) && e->gaxis.value > 16000) {
        capture(BIND_PAD_AXIS + e->gaxis.axis);
    }
}


/* The left stick as the game's 8 directions: by its angle, each direction
 * an equal 45-degree slice (a stick pushed at 30 degrees walks diagonally
 * when it is nearer the diagonal, not only past both axes' thresholds),
 * past a round dead zone. Near a slice's edge the last direction is kept
 * (hysteresis), so a stick held still does not flicker between two. */
#define STICK_KEEP 8.0     /* degrees past the edge the last direction holds */
static uint8_t stick_dirs(int pad_i, Sint16 x, Sint16 y) {
    static int s_last[MAX_PADS] = { -1, -1, -1, -1 };
    static const uint8_t k_dirs[8] = { PAD_RIGHT, PAD_RIGHT | PAD_DOWN, PAD_DOWN, PAD_DOWN | PAD_LEFT,
                                       PAD_LEFT, PAD_LEFT | PAD_UP, PAD_UP, PAD_UP | PAD_RIGHT };
    if (pad_i < 0 || pad_i >= MAX_PADS) return 0;
    const double r = sqrt((double)x * x + (double)y * y);
    const double dead = s_last[pad_i] >= 0 ? STICK_DEAD * 0.85 : STICK_DEAD; /* let go a little later */
    if (r < dead) { s_last[pad_i] = -1; return 0; }
    double deg = atan2((double)y, (double)x) * 180.0 / 3.14159265358979; /* 0 right, 90 down */
    if (deg < 0) deg += 360.0;
    int oct = (int)floor((deg + 22.5) / 45.0) % 8;
    const int last = s_last[pad_i];
    if (last >= 0 && last != oct) {
        double off = fabs(deg - last * 45.0);
        if (off > 180.0) off = 360.0 - off;
        if (off <= 22.5 + STICK_KEEP) oct = last;
    }
    s_last[pad_i] = oct;
    return k_dirs[oct];
}

static int pad_held(SDL_Gamepad *g, int p) {
    if (p >= BIND_PAD_AXIS) return SDL_GetGamepadAxis(g, (SDL_GamepadAxis)(p - BIND_PAD_AXIS)) > 16000;
    return p >= 0 && SDL_GetGamepadButton(g, (SDL_GamepadButton)p);
}

int input_bound_pad(int action) {
    const int p = g_config.pad[action];
    if (action != BIND_OPTIONS || p != BIND_PAD_NONE || !VER_JP) return p;
    static const int k_free[] = { SDL_GAMEPAD_BUTTON_NORTH, SDL_GAMEPAD_BUTTON_WEST, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER };
    for (size_t i = 0; i < sizeof(k_free) / sizeof(k_free[0]); i++) {
        int used = 0;
        for (int b = 0; b < BIND_COUNT; b++) used |= g_config.pad[b] == k_free[i];
        if (!used) return k_free[i];
    }
    return BIND_PAD_NONE;
}

/* The gamepad used last, else the first connected one. */
static SDL_Gamepad *name_pad(void) {
    SDL_Gamepad *first = NULL;
    for (int i = 0; i < MAX_PADS; i++) {
        if (!s_pads[i]) continue;
        if (SDL_GetGamepadID(s_pads[i]) == s_last_pad) return s_pads[i];
        if (!first) first = s_pads[i];
    }
    return first;
}

static PadStyle style_of(SDL_Gamepad *g) {
    if (!g) return PADS_KEYBOARD;
    switch (SDL_GetGamepadType(g)) {
    case SDL_GAMEPAD_TYPE_XBOX360:
    case SDL_GAMEPAD_TYPE_XBOXONE: return PADS_XBOX;
    case SDL_GAMEPAD_TYPE_PS3:
    case SDL_GAMEPAD_TYPE_PS4:
    case SDL_GAMEPAD_TYPE_PS5: return PADS_PLAYSTATION;
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR:
    case SDL_GAMEPAD_TYPE_GAMECUBE: return PADS_NINTENDO;
    default: return SDL_GetGamepadVendor(g) == 0x057e ? PADS_NINTENDO : PADS_OTHER;
    }
}

PadStyle input_gamepad_style(void) { return style_of(name_pad()); }

PadStyle input_pad_style(void) {
    SDL_Gamepad *g = name_pad();
    return g && !s_keyboard_last ? style_of(g) : PADS_KEYBOARD;
}

const char *input_pad_name(int p) {
    if (p == BIND_PAD_NONE) return "-";
    SDL_Gamepad *g = name_pad();
    const PadStyle s = style_of(g);
    const int ps = s == PADS_PLAYSTATION, nin = s == PADS_NINTENDO;
    if (p == BIND_PAD_AXIS + SDL_GAMEPAD_AXIS_LEFT_TRIGGER) return ps ? "L2" : nin ? "ZL" : "LT";
    if (p == BIND_PAD_AXIS + SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) return ps ? "R2" : nin ? "ZR" : "RT";
    if (p < 0 || p >= SDL_GAMEPAD_BUTTON_COUNT) return "?";
    /* Face buttons by the labels printed on this pad (SDL maps them by
     * position: South, East, West, North). */
    if (p <= SDL_GAMEPAD_BUTTON_NORTH) {
        switch (g ? SDL_GetGamepadButtonLabel(g, (SDL_GamepadButton)p) : SDL_GAMEPAD_BUTTON_LABEL_UNKNOWN) {
        case SDL_GAMEPAD_BUTTON_LABEL_A: return "A";
        case SDL_GAMEPAD_BUTTON_LABEL_B: return "B";
        case SDL_GAMEPAD_BUTTON_LABEL_X: return "X";
        case SDL_GAMEPAD_BUTTON_LABEL_Y: return "Y";
        case SDL_GAMEPAD_BUTTON_LABEL_CROSS: return PAD_GLYPH_CROSS;
        case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE: return PAD_GLYPH_CIRCLE;
        case SDL_GAMEPAD_BUTTON_LABEL_SQUARE: return PAD_GLYPH_SQUARE;
        case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE: return PAD_GLYPH_TRIANGLE;
        default: break;
        }
        static const char *const k_pos[] = { "South", "East", "West", "North" };
        return k_pos[p];
    }
    switch (p) {
    case SDL_GAMEPAD_BUTTON_BACK: return ps ? "Share" : nin ? "-" : s == PADS_XBOX ? "View" : "Back";
    case SDL_GAMEPAD_BUTTON_GUIDE: return ps ? "PS" : nin ? "Home" : "Guide";
    case SDL_GAMEPAD_BUTTON_START: return ps ? "Optns" : nin ? "+" : s == PADS_XBOX ? "Menu" : "Start";
    case SDL_GAMEPAD_BUTTON_LEFT_STICK: return ps ? "L3" : "LS";
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return ps ? "R3" : "RS";
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return ps ? "L1" : nin ? "L" : "LB";
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return ps ? "R1" : nin ? "R" : "RB";
    case SDL_GAMEPAD_BUTTON_DPAD_UP: return "Up";
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return "Down";
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return "Left";
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return "Right";
    case SDL_GAMEPAD_BUTTON_MISC1: return ps ? "Mic" : nin ? "Capt" : "Share";
    case SDL_GAMEPAD_BUTTON_RIGHT_PADDLE1: return "P1";
    case SDL_GAMEPAD_BUTTON_LEFT_PADDLE1: return "P2";
    case SDL_GAMEPAD_BUTTON_RIGHT_PADDLE2: return "P3";
    case SDL_GAMEPAD_BUTTON_LEFT_PADDLE2: return "P4";
    case SDL_GAMEPAD_BUTTON_TOUCHPAD: return "Touch";
    default: return "?";
    }
}

static uint32_t s_tap_until;
static uint8_t s_tap_button;
void input_tap_a(void) { s_tap_until = REAL_FRAMES() + 4; s_tap_button = PAD_A; }
void input_tap_b(void) { s_tap_until = REAL_FRAMES() + 4; s_tap_button = PAD_B; }
void input_tap(uint8_t pad) { s_tap_until = REAL_FRAMES() + 4; s_tap_button = pad; }
uint8_t input_tap_pad(void) { return REAL_FRAMES() < s_tap_until ? s_tap_button : 0; }

void input_update(uint8_t script_pad) {
    uint8_t pad = script_pad;
    pad |= input_tap_pad();
    uint32_t act = script_actions();
    const bool *ks = SDL_GetKeyboardState(NULL);
    for (int b = 0; b < BIND_COUNT; b++)
        for (int k = 0; k < BIND_KEYS; k++) {
            const int sc = g_config.keys[b][k];
            if (sc > 0 && sc < SDL_SCANCODE_COUNT && ks[sc]) { pad |= k_bind_out[b].pad; act |= k_bind_out[b].action; }
        }
    /* Esc, and Android's Back button, open Settings. */
    if (ks[SDL_SCANCODE_ESCAPE] || s_back) act |= ACT_OPTIONS;
    s_back = 0;
    {
        uint8_t tp;
        uint32_t ta;
        touch_state(&tp, &ta);
        pad |= tp;
        act |= ta;
    }

    for (int i = 0; i < MAX_PADS; i++) {
        SDL_Gamepad *g = s_pads[i];
        if (!g) continue;
        for (int b = 0; b < BIND_COUNT; b++)
            if (pad_held(g, input_bound_pad(b))) { pad |= k_bind_out[b].pad; act |= k_bind_out[b].action; }
        /* The left stick always moves. */
        if (stick_settled(i)) pad |= stick_dirs(i, SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFTX), SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFTY));
    }
    /* Opposite directions cancel, as on a real pad. */
    /* Tap to walk: its buttons, until a real one is pressed. */
    pad |= tap_walk_pad((uint8_t)(pad & ~input_tap_pad()));
    if ((pad & (PAD_UP | PAD_DOWN)) == (PAD_UP | PAD_DOWN)) pad &= (uint8_t)~(PAD_UP | PAD_DOWN);
    if ((pad & (PAD_LEFT | PAD_RIGHT)) == (PAD_LEFT | PAD_RIGHT)) pad &= (uint8_t)~(PAD_LEFT | PAD_RIGHT);
    /* While a key is being rebound, and until the key that ended it is let
     * go, nothing reaches the game or the menus. */
    if (s_hold_off && !pad && !act) s_hold_off = 0;
    if (s_capture || s_hold_off) { pad = 0; act = 0; }

    g_input.pad_pressed = (uint8_t)(pad & ~g_input.pad);
    g_input.pad = pad;
    g_input.actions_pressed = act & ~g_input.actions;
    g_input.actions = act;
}
