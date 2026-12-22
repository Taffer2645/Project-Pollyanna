#pragma once

/* Video signal: Lola Retro's cables (platform/lola.c). Without a GPU,
 * S-Video is drawn as RGB and RF as Composite (gfx/composite.c). */
enum { SIGNAL_RGB, SIGNAL_COMPOSITE, SIGNAL_SVIDEO, SIGNAL_RF, SIGNAL_COUNT };
/* Composite colour bleed drawn without the CRT filter. */
static inline int signal_composite(int s) { return s == SIGNAL_COMPOSITE || s == SIGNAL_RF; }

typedef enum ScaleMode {
    SCALE_INTEGER = 0, /* whole-number multiples only, centred (sharpest) */
    SCALE_STRETCH,     /* fill the window */
} ScaleMode;

typedef enum FilterMode {
    FILTER_NONE = 0,   /* crisp pixels */
    FILTER_SMOOTH,     /* bilinear */
    FILTER_SCANLINES,  /* dark gaps between the 240 lines */
    FILTER_CRT,        /* Lola Retro (platform/lola.c; curved: crt_curve) */
    FILTER_ROUNDED,    /* Scale2x twice, then bilinear: jagged edges rounded */
    FILTER_LCD,        /* a handheld's grid between the pixels */
    FILTER_COUNT
} FilterMode;

static inline int filter_has_scanlines(FilterMode f) {
    return f == FILTER_SCANLINES || f == FILTER_CRT;
}

typedef enum AspectMode {
    ASPECT_AUTO = 0,   /* follow the window: 4:3 up to ultrawide */
    ASPECT_4_3,        /* original 256-wide view */
    ASPECT_16_9,
    ASPECT_16_10,
    ASPECT_21_9,
} AspectMode;

/* Rebindable actions: the NES buttons, then the port's own. */
typedef enum BindAction {
    BIND_UP, BIND_DOWN, BIND_LEFT, BIND_RIGHT, BIND_A, BIND_B, BIND_START, BIND_SELECT,
    BIND_TALK, BIND_FAST_FORWARD, BIND_OPTIONS, BIND_FULLSCREEN, BIND_COUNT
} BindAction;
#define BIND_KEYS 2          /* keyboard keys per action */
#define BIND_PAD_NONE (-1)
#define BIND_PAD_AXIS 100    /* + SDL_GamepadAxis: a trigger pulled past half */

/* Audio Tone: the NES's own, softened like a TV speaker, or RetroArch's
 * ChipTune Enhance filter (audio/enhance.c). */
enum { TONE_DEFAULT, TONE_SOFT, TONE_ENHANCED, TONE_COUNT };
/* Colour filter for colour blindness (gfx/nes_palette.c). */
/* Window flavours: the colour inside the game's text windows. */
enum { WINDOW_PLAIN, WINDOW_MINT, WINDOW_STRAWBERRY, WINDOW_BANANA, WINDOW_PEANUT, WINDOW_FLAVOUR_COUNT };
enum { COLOUR_FILTER_OFF, COLOUR_FILTER_PROTAN, COLOUR_FILTER_DEUTAN, COLOUR_FILTER_TRITAN, COLOUR_FILTER_COUNT };

/* Settings > Controls > Touch controls: shown on a touch (or a click with
 * no gamepad) and hidden by keys or a gamepad; always; never. */
enum { TOUCH_AUTO, TOUCH_ON, TOUCH_OFF };

typedef struct Config {
    char rom_path[512];
    char language[32];      /* gfx/lang.h: auto, en, or a lang/<code>.txt */
    int window_scale;      /* initial window size multiplier */
    int fullscreen;        /* borderless desktop fullscreen */
    int second_screen;     /* the second screen's window (gfx/companion.h) */
    int second_fullscreen; /* it fills its display */
    int vsync;
    ScaleMode scale_mode;
    FilterMode filter;
    int scanline_strength; /* 1-10: how dark the gaps between lines are */
    int crt_curve;         /* CRT: 0 flat, 1-10 how curved the screen is (5: Lola Retro's) */
    int palette;           /* NES colours: render.h NES_PALETTE_* (0: original) */
    AspectMode aspect;
    int pixel_aspect_8_7;  /* 1 = NES 8:7 pixels, 0 = square pixels */
    int max_width;         /* cap on internal width in pixels */
    int scene_margins_extend; /* 1: textured pictures continue into the margins */
    int autosave;          /* 1: save to the current slot at safe moments */
    int motion_smooth;     /* 0: original; 1: in-between positions at the display's rate */
    int no_flicker;        /* 1: every field sprite drawn in a fixed order (no flicker) */
    int signal;            /* Video signal: the cable to the TV (SIGNAL_*) */
    int run_fixed;         /* running: 0 vanilla (whole field faster), 1 only the party */
    int run_jp;            /* MOTHER (Japan), which has no running: 0 off, 1 default, 2 fixed */
    int instant_win;       /* 1: EarthBound's instant win against much weaker enemies */
    int party_catch_up;    /* 1: Ana, Lloyd and Teddy join near Ninten's level */
    int encounter_rate;    /* random battles, % of the original: one of CONFIG_ENCOUNTER_RATES */
    int exp_rate, money_rate; /* EXP and money from battles, %: one of CONFIG_GAIN_RATES */
    int new_map;           /* 1: the Map button opens the port's world map (gfx/world_map.c) */
    int easy_inventory;    /* 1: full Goods pass items on */
    int buy_many;          /* 1: buy several of an item at once */
    int info_bar;          /* 1: a line about the highlighted menu entry */
    int unequip;           /* 1: Start on the State screen takes off gear */
    int rolling_hp;        /* 1: EarthBound's rolling HP meter in battle */
    int fast_battles;      /* 1: battles do not wait on their sounds, shakes and flashes */
    int message_speed;     /* Setup's message speed (0 slowest .. 4 fastest) for every game; -1: each save's own */
    int visible_enemies;   /* 1: EarthBound's enemies on the map, no random battles */
    int phone_storage;     /* 1: phones away from home ask: Dad or Minnie's storage */
    int talk_button;       /* 1: the Talk binding talks (or checks), as in EarthBound */
    int dont_care;         /* 1: the naming screen's Don't Care */
    /* Easy Ring (MOTHER Restored) while worn, [easy_ring] in the ini. */
    int ring_defense;      /* Defense it adds, 0-63; -1: the patch's own */
    int ring_encounters;   /* random battle chance, % of normal; -1: the patch's table */
    int ring_exp, ring_money; /* rewards, % of normal */
    int ring_safe_steps;   /* steps without a random battle after one */
    float master_volume, music_volume, sfx_volume;
    int stereo;            /* 1: the pulse channels to the sides (the NES is mono) */
    int tone;              /* TONE_* */
    int background_mute;   /* 1: silent while the window is not in front */
    int menu_drums;        /* 1: the drums keep playing while a window is open */
    /* [accessibility] */
    int reduce_flashing;   /* 1: flashes dimmed or slowed below 3 a second */
    int screen_shake;      /* 0: the screen does not shake */
    int rumble;            /* 1: gamepads rumble on hits and earthquakes */
    int touch_controls;    /* TOUCH_AUTO, TOUCH_ON (always shown), TOUCH_OFF */
    int colour_filter;     /* COLOUR_FILTER_* */
    int window_flavour;    /* WINDOW_* */
    int run_toggle;        /* 1: the Run button toggles running */
    /* [user_mods]: patches from the mods folder, in the order they are
     * applied; on (1) or off. Names are the file or folder names. */
#define CONFIG_MAX_USER_MODS 32
    char user_mod[CONFIG_MAX_USER_MODS][128];
    int user_mod_on[CONFIG_MAX_USER_MODS];
    int user_mod_n;
    int keys[BIND_COUNT][BIND_KEYS]; /* SDL_Scancode, 0 = none */
    int pad[BIND_COUNT];   /* SDL_GamepadButton, BIND_PAD_AXIS + axis, or BIND_PAD_NONE */
} Config;

extern Config g_config;

/* Encounter rate (None, Rare, Fewer, Normal, More) and EXP / money
 * (Half, Normal, Double, Triple) choices, in % of the original. */
#define CONFIG_ENCOUNTER_RATES { 0, 25, 50, 100, 200 }
#define CONFIG_GAIN_RATES { 50, 100, 200, 300 }

void config_defaults(Config *c);
/* Loads from path if present; returns 1 if the file existed. */
int config_load(Config *c, const char *path);
int config_save(const Config *c, const char *path);
/* The default controls (also "Reset to defaults" in the options). */
void config_default_controls(Config *c);
/* ini key of an action ("up", "fast_forward", ...). */
const char *config_bind_key(int action);
