#pragma once
#include <stdint.h>
#include <SDL3/SDL.h>

/* NES pad bits in the game's joypad order (A B Select Start Up Down Left
 * Right, MSB first), plus port-only actions. */
enum {
    PAD_A = 0x80, PAD_B = 0x40, PAD_SELECT = 0x20, PAD_START = 0x10,
    PAD_UP = 0x08, PAD_DOWN = 0x04, PAD_LEFT = 0x02, PAD_RIGHT = 0x01,
};

enum {
    ACT_FAST_FORWARD = 1 << 0,
    ACT_FULLSCREEN   = 1 << 1,
    ACT_QUIT         = 1 << 2,
    ACT_OPTIONS      = 1 << 3,
    ACT_TALK         = 1 << 4,
};

typedef struct InputState {
    uint8_t pad, pad_pressed;          /* held, newly pressed this tick */
    uint32_t actions, actions_pressed;
} InputState;

extern InputState g_input;

/* Before SDL_Init: make sure SDL's drivers for Valve's pads run. */
void input_preinit(void);
/* Opens the pads already connected. */
void input_init(void);
/* Gamepads open now. */
int input_gamepad_count(void);
/* A press of A for a few frames (a tap on the second screen's windows). */
void input_tap_a(void);
void input_tap_b(void);
void input_tap(uint8_t pad); /* any buttons, briefly */
uint8_t input_tap_pad(void); /* PAD_A while it lasts */
/* Rumbles every open gamepad (strength 0-1, for ms) when Settings >
 * Accessibility > Rumble is on; nothing otherwise. */
void input_rumble(float strength, int ms);
void input_shutdown(void);
void input_handle_event(const SDL_Event *e);
/* Called once per game tick; combines keyboard, gamepads and script input. */
void input_update(uint8_t script_pad);

/* Rebinding: after input_capture_begin(), the next key (keyboard = 1) or
 * gamepad button / trigger (keyboard = 0) pressed is caught instead of
 * played. input_capture_poll returns 1 when done: *code is the scancode or
 * the config's pad value, or -1 when Esc cancelled. */
void input_capture_begin(int keyboard);
int input_capture_poll(int *code);
int input_capturing(void);

/* The device the player used last, for button names in prompts: a
 * connected gamepad's layout, or PADS_KEYBOARD. Follows hotplug. */
typedef enum PadStyle {
    PADS_KEYBOARD = 0, PADS_XBOX, PADS_PLAYSTATION, PADS_NINTENDO, PADS_OTHER
} PadStyle;
PadStyle input_pad_style(void);
/* The style of the gamepad used last (or the first one connected), even
 * when the keyboard was used since; PADS_KEYBOARD when none is connected. */
PadStyle input_gamepad_style(void);
/* The gamepad input (config pad value) that does a BIND_* action: the one
 * set under Controls. MOTHER (Japan) has no Setup command to open Settings
 * in a game, so there an unset Settings is the top face button (Y on Xbox),
 * or the next free one if that does something else. */
int input_bound_pad(int action);
/* Short name (at most 5 characters) of a gamepad input (config pad value)
 * as printed on that gamepad. PlayStation face buttons are the glyph
 * characters below, which the options screen draws as their shapes. */
#define PAD_GLYPH_CROSS    "\x01"
#define PAD_GLYPH_CIRCLE   "\x02"
#define PAD_GLYPH_SQUARE   "\x03"
#define PAD_GLYPH_TRIANGLE "\x04"
const char *input_pad_name(int p);
