#include "platform/config.h"
#include "platform/files.h"
#include "gfx/render.h"
#include "mods/mods.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#ifndef _WIN32
#include <strings.h>
#define _stricmp strcasecmp
#endif

Config g_config;

static const char *const k_bind_keys[BIND_COUNT] = {
    "up", "down", "left", "right", "a", "b", "start", "select",
    "talk", "fast_forward", "options", "fullscreen",
};

const char *config_bind_key(int action) { return k_bind_keys[action]; }

void config_default_controls(Config *c) {
    static const int keys[BIND_COUNT][BIND_KEYS] = {
        { SDL_SCANCODE_UP, SDL_SCANCODE_W },       { SDL_SCANCODE_DOWN, SDL_SCANCODE_S },
        { SDL_SCANCODE_LEFT, SDL_SCANCODE_A },     { SDL_SCANCODE_RIGHT, SDL_SCANCODE_D },
        { SDL_SCANCODE_X, SDL_SCANCODE_RETURN },   { SDL_SCANCODE_Z, SDL_SCANCODE_BACKSPACE },
        { SDL_SCANCODE_SPACE, 0 },                 { SDL_SCANCODE_TAB, SDL_SCANCODE_RSHIFT },
        { SDL_SCANCODE_C, 0 },                     /* Talk, as EarthBound's L */
        { SDL_SCANCODE_GRAVE, 0 },
        { 0, 0 },                                  /* Esc always opens the options */
        { SDL_SCANCODE_F11, 0 },
    };
    static const int pad[BIND_COUNT] = {
        SDL_GAMEPAD_BUTTON_DPAD_UP, SDL_GAMEPAD_BUTTON_DPAD_DOWN,
        SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
        SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST,
        SDL_GAMEPAD_BUTTON_START, SDL_GAMEPAD_BUTTON_BACK,
        SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,
        BIND_PAD_AXIS + SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,
        BIND_PAD_NONE,                             /* Settings: none (Select on the title, Setup in a game; see input_bound_pad) */
        BIND_PAD_NONE,
    };
    memcpy(c->keys, keys, sizeof(keys));
    memcpy(c->pad, pad, sizeof(pad));
}

void config_defaults(Config *c) {
    memset(c, 0, sizeof(*c));
    strcpy(c->rom_path, "EarthBound Beginnings (US).nes");
    c->window_scale = 4;
    c->fullscreen = 0;
    c->second_screen = 0;
    snprintf(c->language, sizeof(c->language), "auto");
    c->second_fullscreen = 0;
    c->vsync = 1;
    c->scale_mode = SCALE_INTEGER;
    c->aspect = ASPECT_AUTO;
    c->pixel_aspect_8_7 = 0;
    c->max_width = 640; /* 24:9; 21:9 is 560 */
    c->scene_margins_extend = 1;
    c->message_speed = -1;
    c->scanline_strength = 5;
    c->crt_curve = 0;
    c->palette = NES_PALETTE_ORIGINAL;
    /* The Easy Ring, rebalanced: per step walked, 0.7x the battles, 1.75x
     * the EXP and 1.4x the money (MOTHER Restored: ~0.25x, ~1x, ~0.5x and
     * Defense +28); instant win already takes away most of the grind. */
    c->ring_defense = 8;
    c->ring_encounters = 70;
    c->ring_exp = 250;
    c->ring_money = 200;
    c->ring_safe_steps = 10;
    c->motion_smooth = 0;
    c->master_volume = 1.0f;
    c->screen_shake = 1;
    c->dont_care = 0;
    c->music_volume = 0.8f;
    c->sfx_volume = 0.8f;
    c->encounter_rate = c->exp_rate = c->money_rate = 100;
    config_default_controls(c);
}

/* The allowed choice nearest to v (rates in pollyanna.ini). */
static int nearest(int v, const int *list, int n) {
    int best = list[0];
    for (int i = 1; i < n; i++)
        if (abs(list[i] - v) < abs(best - v)) best = list[i];
    return best;
}

static char *trim(char *s) {
    while (isspace((unsigned char)*s)) s++;
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) *--e = 0;
    return s;
}

static int parse_enum(const char *v, const char *const *names, int n, int def) {
    for (int i = 0; i < n; i++)
        if (_stricmp(v, names[i]) == 0) return i;
    return def;
}

static int parse_key(const char *v) {
    return *v ? (int)SDL_GetScancodeFromName(v) : 0;
}

static int parse_pad(const char *v) {
    if (!*v) return BIND_PAD_NONE;
    const SDL_GamepadButton b = SDL_GetGamepadButtonFromString(v);
    if (b != SDL_GAMEPAD_BUTTON_INVALID) return (int)b;
    const SDL_GamepadAxis a = SDL_GetGamepadAxisFromString(v);
    if (a == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || a == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)
        return BIND_PAD_AXIS + (int)a;
    return BIND_PAD_NONE;
}

static const char *pad_string(int p) {
    const char *s = NULL;
    if (p >= BIND_PAD_AXIS) s = SDL_GetGamepadStringForAxis((SDL_GamepadAxis)(p - BIND_PAD_AXIS));
    else if (p >= 0) s = SDL_GetGamepadStringForButton((SDL_GamepadButton)p);
    return s ? s : "";
}

static const char *const k_scale_names[] = { "integer", "stretch" };
static const char *const k_signal_names[] = { "rgb", "composite", "svideo", "rf" };
static const char *const k_filter_names[] = { "none", "smooth", "scanlines", "crt", "rounded", "lcd" };
static const char *const k_palette_names[] = { "original", "ntsc", "sony", "monitor", "rgb", "soft" };
static const char *const k_aspect_names[] = { "auto", "4:3", "16:9", "16:10", "21:9" };
static const char *const k_tone_names[] = { "default", "soft", "enhanced" };
static const char *const k_flavour_names[] = { "plain", "mint", "strawberry", "banana", "peanut" };
static const char *const k_colour_names[] = { "off", "protanopia", "deuteranopia", "tritanopia" };

int config_load(Config *c, const char *path) {
    FILE *f = fopen_utf8(path, "r");
    if (!f) return 0;
    char line[700];
    while (fgets(line, sizeof(line), f)) {
        char *s = trim(line);
        if (!*s || *s == '#' || *s == ';' || *s == '[') continue;
        char *eq = strchr(s, '=');
        if (!eq) continue;
        *eq = 0;
        char *k = trim(s), *v = trim(eq + 1);
        if (!_stricmp(k, "rom")) { strncpy(c->rom_path, v, sizeof(c->rom_path) - 1); }
        else if (!_stricmp(k, "window_scale")) c->window_scale = atoi(v);
        else if (!_stricmp(k, "fullscreen")) c->fullscreen = atoi(v);
        else if (!_stricmp(k, "language")) snprintf(c->language, sizeof(c->language), "%s", v);
        else if (!_stricmp(k, "second_screen")) c->second_screen = atoi(v) ? 1 : 0;
        else if (!_stricmp(k, "second_fullscreen")) c->second_fullscreen = atoi(v) ? 1 : 0;
        else if (!_stricmp(k, "vsync")) c->vsync = atoi(v);
        /* "fit" (removed) reads as integer. */
        else if (!_stricmp(k, "scale")) c->scale_mode = (ScaleMode)parse_enum(v, k_scale_names, 2, SCALE_INTEGER);
        else if (!_stricmp(k, "scanline_strength")) c->scanline_strength = atoi(v);
        else if (!_stricmp(k, "crt_curvature")) c->crt_curve = atoi(v);
        else if (!_stricmp(k, "palette")) c->palette = parse_enum(v, k_palette_names, 6, 0);
        /* "crt_curved" (an earlier filter) is CRT with the default curve;
         * its "crt_curve" key is not read (it was written for every filter). */
        else if (!_stricmp(k, "filter") && !_stricmp(v, "crt_curved")) { c->filter = FILTER_CRT; c->crt_curve = 5; }
        else if (!_stricmp(k, "filter")) c->filter = (FilterMode)parse_enum(v, k_filter_names, FILTER_COUNT, FILTER_NONE);
        else if (!_stricmp(k, "aspect")) c->aspect = (AspectMode)parse_enum(v, k_aspect_names, 5, ASPECT_AUTO);
        else if (!_stricmp(k, "pixel_aspect_8_7")) c->pixel_aspect_8_7 = atoi(v);
        else if (!_stricmp(k, "max_width")) c->max_width = atoi(v);
        else if (!_stricmp(k, "scene_margins")) c->scene_margins_extend = _stricmp(v, "black") != 0;
        else if (!_stricmp(k, "master_volume")) c->master_volume = (float)atof(v);
        else if (!_stricmp(k, "music_volume")) c->music_volume = (float)atof(v);
        else if (!_stricmp(k, "output")) c->stereo = !_stricmp(v, "stereo");
        else if (!_stricmp(k, "tone")) c->tone = parse_enum(v, k_tone_names, TONE_COUNT, TONE_DEFAULT);
        else if (!_stricmp(k, "reduce_flashing")) c->reduce_flashing = atoi(v) != 0;
        else if (!_stricmp(k, "screen_shake")) c->screen_shake = atoi(v) != 0;
        else if (!_stricmp(k, "rumble")) c->rumble = atoi(v) != 0;
        else if (!_stricmp(k, "touch_controls")) c->touch_controls = !_stricmp(v, "on") ? TOUCH_ON : !_stricmp(v, "off") ? TOUCH_OFF : TOUCH_AUTO;
        else if (!_stricmp(k, "window_flavour")) c->window_flavour = parse_enum(v, k_flavour_names, WINDOW_FLAVOUR_COUNT, 0);
        else if (!_stricmp(k, "colour_filter")) c->colour_filter = parse_enum(v, k_colour_names, COLOUR_FILTER_COUNT, 0);
        else if (!_stricmp(k, "run_button")) c->run_toggle = !_stricmp(v, "toggle");
        else if (!_stricmp(k, "in_background")) c->background_mute = !_stricmp(v, "mute");
        else if (!_stricmp(k, "menu_drums")) c->menu_drums = atoi(v) != 0;
        else if (!_stricmp(k, "sfx_volume")) c->sfx_volume = (float)atof(v);
        else if (!_stricmp(k, "autosave")) c->autosave = atoi(v) != 0;
        else if (!_stricmp(k, "motion_smoothing")) c->motion_smooth = !_stricmp(v, "smooth");
        else if (!_stricmp(k, "sprite_flicker")) c->no_flicker = !_stricmp(v, "removed");
        else if (!_stricmp(k, "video_signal") && !_stricmp(v, "clean")) c->signal = SIGNAL_RGB; /* an earlier name */
        else if (!_stricmp(k, "video_signal")) c->signal = parse_enum(v, k_signal_names, SIGNAL_COUNT, SIGNAL_RGB);
        /* Older ini files: any frame rate other than 60 was smooth motion. */
        else if (!_stricmp(k, "frame_rate")) c->motion_smooth = _stricmp(v, "60") != 0;
        else if (!_stricmp(k, "running")) c->run_fixed = _stricmp(v, "fixed") == 0;
        else if (!_stricmp(k, "running_jp"))
            c->run_jp = !_stricmp(v, "fixed") ? 2 : !_stricmp(v, "default") ? 1 : 0;
        else if (!_stricmp(k, "instant_win")) c->instant_win = atoi(v) != 0;
        else if (!_stricmp(k, "party_catch_up")) c->party_catch_up = atoi(v) != 0;
        else if (!_stricmp(k, "encounter_rate")) {
            static const int r[] = CONFIG_ENCOUNTER_RATES;
            c->encounter_rate = nearest(atoi(v), r, (int)(sizeof(r) / sizeof(r[0])));
        } else if (!_stricmp(k, "map")) {
            c->new_map = !_stricmp(v, "new") || !_stricmp(v, "full") || !_stricmp(v, "explored");
        } else if (!_stricmp(k, "exp_rate") || !_stricmp(k, "money_rate")) {
            static const int r[] = CONFIG_GAIN_RATES;
            const int g = nearest(atoi(v), r, (int)(sizeof(r) / sizeof(r[0])));
            if (!_stricmp(k, "exp_rate")) c->exp_rate = g; else c->money_rate = g;
        }
        else if (!_stricmp(k, "better_inventory") || !_stricmp(k, "easy_inventory")) c->buy_many = c->easy_inventory = atoi(v) != 0; /* both, in files from before Buy several (it is written after) */
        else if (!_stricmp(k, "buy_many")) c->buy_many = atoi(v) != 0;
        else if (!_stricmp(k, "info_bar")) c->info_bar = atoi(v) != 0;
        else if (!_stricmp(k, "unequip")) c->unequip = atoi(v) != 0;
        else if (!_stricmp(k, "talk_button")) c->talk_button = atoi(v) != 0;
        else if (!_stricmp(k, "phone_storage")) c->phone_storage = atoi(v) != 0;
        else if (!_stricmp(k, "visible_enemies")) c->visible_enemies = atoi(v) != 0;
        else if (!_stricmp(k, "rolling_hp")) c->rolling_hp = atoi(v) != 0;
        else if (!_stricmp(k, "fast_battles")) c->fast_battles = atoi(v) != 0;
        else if (!_stricmp(k, "message_speed")) c->message_speed = atoi(v) < -1 ? -1 : atoi(v) > 4 ? 4 : atoi(v);
        else if (!_stricmp(k, "preset_names") || !_stricmp(k, "dont_care")) c->dont_care = atoi(v) != 0;
        else if (!_stricmp(k, "ring_defense")) c->ring_defense = _stricmp(v, "patch") ? atoi(v) : -1;
        else if (!_stricmp(k, "ring_encounters")) c->ring_encounters = _stricmp(v, "patch") ? atoi(v) : -1;
        else if (!_stricmp(k, "ring_exp")) c->ring_exp = atoi(v);
        else if (!_stricmp(k, "ring_money")) c->ring_money = atoi(v);
        else if (!_stricmp(k, "ring_safe_steps")) c->ring_safe_steps = atoi(v);
        /* mod = on | name (one line per mod, in load order) */
        else if (!_stricmp(k, "mod")) {
            char *bar = strchr(v, '|');
            if (bar && c->user_mod_n < CONFIG_MAX_USER_MODS) {
                *bar = 0;
                const char *name = trim(bar + 1);
                if (*name) {
                    snprintf(c->user_mod[c->user_mod_n], sizeof(c->user_mod[0]), "%s", name);
                    c->user_mod_on[c->user_mod_n++] = !_stricmp(trim(v), "on");
                }
            }
        }
        else {
            char name[40];
            for (int i = 0; i < BIND_COUNT; i++) {
                if (!_stricmp(k, k_bind_keys[i])) c->keys[i][0] = parse_key(v);
                snprintf(name, sizeof(name), "%s_alt", k_bind_keys[i]);
                if (!_stricmp(k, name)) c->keys[i][1] = parse_key(v);
                snprintf(name, sizeof(name), "pad_%s", k_bind_keys[i]);
                if (!_stricmp(k, name)) c->pad[i] = parse_pad(v);
            }
        }
    }
    fclose(f);
    if (c->window_scale < 1) c->window_scale = 1;
    if (c->window_scale > 6) c->window_scale = 6; /* (a huge one stopped the game from starting) */
    if (c->max_width < 256) c->max_width = 256;
    if (c->scanline_strength < 1) c->scanline_strength = 1;
    if (c->scanline_strength > 10) c->scanline_strength = 10;
    if (c->crt_curve < 0) c->crt_curve = 0;
    if (c->ring_defense < -1) c->ring_defense = -1;
    if (c->ring_defense > 63) c->ring_defense = 63;
    if (c->ring_encounters < -1) c->ring_encounters = -1;
    if (c->ring_encounters > 100) c->ring_encounters = 100;
    if (c->ring_exp < 0) c->ring_exp = 0;
    if (c->ring_exp > 1000) c->ring_exp = 1000;
    if (c->ring_money < 0) c->ring_money = 0;
    if (c->ring_money > 1000) c->ring_money = 1000;
    if (c->ring_safe_steps < 0) c->ring_safe_steps = 0;
    if (c->ring_safe_steps > 255) c->ring_safe_steps = 255;
    if (c->crt_curve > 10) c->crt_curve = 10;
    return 1;
}

int config_save(const Config *c, const char *path) {
    if (getenv("M1_INI")) return 1; /* settings for one run (main.c) */
    FILE *f = fopen_utf8(path, "w");
    if (!f) return 0;
    fprintf(f, "# Mother 1 Port settings. Most can also be changed in the game's\n"
               "# Settings menu (Esc). Edit this file while the game is closed.\n\n"
               "[game]\n# The ROM file to play\nrom = %s\n", c->rom_path);
    fprintf(f, "# Language of Settings and the port's own text: auto (English, or\n"
               "# Japanese with MOTHER (Japan)), en, or the name of a file in the lang\n"
               "# folder without .txt (docs/TRANSLATING.md)\nlanguage = %s\n", c->language);
    fprintf(f, "# Autosave: 1 = also save to your current slot after you enter a new\n"
               "# area or win a battle, and every 5 minutes (only while walking\n"
               "# around). 0 = only when you call Dad.\n"
               "autosave = %d\n", c->autosave);
    fprintf(f, "# Running: default = holding the run button speeds up the whole game,\n"
               "# fixed = only you speed up\nrunning = %s\n", c->run_fixed ? "fixed" : "default");
    fprintf(f, "# Running in MOTHER (Japan), which has none: off | default | fixed\n"
               "# (hold Select or Start to run)\nrunning_jp = %s\n",
            c->run_jp == 2 ? "fixed" : c->run_jp == 1 ? "default" : "off");
    fprintf(f, "# Instant win: 1 = fights against much weaker enemies are won at once,\n"
               "# as in EarthBound\ninstant_win = %d\n", c->instant_win);
    fprintf(f, "# Party catch-up: 1 = Ana, Lloyd and Teddy join 2 levels below Ninten,\n"
               "# with the stats and PSI they would have gained levelling up\n"
               "party_catch_up = %d\n", c->party_catch_up);
    fprintf(f, "# Random battles, EXP and money from battles, in %% of the original:\n"
               "# encounter_rate 0, 25, 50, 100 or 200; exp_rate and money_rate 50, 100,\n"
               "# 200 or 300\nencounter_rate = %d\nexp_rate = %d\nmoney_rate = %d\n",
            c->encounter_rate, c->exp_rate, c->money_rate);
    fprintf(f, "# Map: original (the town maps) | new (a map of wherever you are,\n"
               "# drawn from the game's map data)\nmap = %s\n", c->new_map ? "new" : "original");
    fprintf(f, "# Pass on items: 1 = when someone's Goods are full, a bought or\n"
               "# given item goes to the next member with room\nbetter_inventory = %d\n", c->easy_inventory);
    fprintf(f, "# Buy multiple items: 1 = buy up to 9 of an item at once\nbuy_many = %d\n", c->buy_many);
    fprintf(f, "# Info bar: 1 = a line under menus about the highlighted entry (what\n"
               "# gear would change, PP cost, EXP to the next level)\ninfo_bar = %d\n", c->info_bar);
    fprintf(f, "# Unequip: 1 = Start on the State screen lets you take off gear\n"
               "unequip = %d\n", c->unequip);
    fprintf(f, "# Talk button: 1 = the Talk control talks to whoever you face (or\n"
               "# checks), as in EarthBound\ntalk_button = %d\n", c->talk_button);
    fprintf(f, "# Rolling HP: 1 = in battle, HP rolls down to what it will be, as in\n"
               "# EarthBound; a member falls only when it reaches 0, so heal in time\n"
               "rolling_hp = %d\n", c->rolling_hp);
    fprintf(f, "# Remove Battle Delay: 1 = battles don't wait for sounds, shakes, flashes and\n"
               "# blinks; the pause after each message is the Message speed\n"
               "fast_battles = %d\n", c->fast_battles);
    fprintf(f, "# Message speed for every game: 0 slowest .. 4 fastest; -1 = each\n"
               "# save keeps its own\nmessage_speed = %d\n", c->message_speed);
    fprintf(f, "# Visible enemies: 1 = enemies appear on the map and battles start when\n"
               "# they touch you, as in EarthBound (no random battles)\nvisible_enemies = %d\n", c->visible_enemies);
    fprintf(f, "# Phone storage: 1 = phones away from home ask who to call: Dad, or\n"
               "# Minnie, who keeps items as at home (EarthBound's Escargo Express)\n"
               "phone_storage = %d\n", c->phone_storage);
    fprintf(f, "# Preset names: 1 = the naming screen's Don't Care fills in names, as\n"
               "# in EarthBound (0 also keeps MOTHER Restored's pre-filled names)\n"
               "preset_names = %d\n", c->dont_care);
    char def[16], enc[16];
    if (c->ring_defense < 0) snprintf(def, sizeof(def), "patch");
    else snprintf(def, sizeof(def), "%d", c->ring_defense);
    if (c->ring_encounters < 0) snprintf(enc, sizeof(enc), "patch");
    else snprintf(enc, sizeof(enc), "%d", c->ring_encounters);
    fprintf(f, "\n[easy_ring]\n"
               "# The Easy Ring (a MOTHER Restored feature, found in Ninten's house).\n"
               "# These only apply while someone is wearing it. Percentages compare\n"
               "# with playing without the ring (100 = no change).\n"
               "#   ring_defense     Defense the ring adds, 0-63\n"
               "#   ring_encounters  chance of a random battle, in %%\n"
               "#   ring_exp         EXP from each battle, in %%\n"
               "#   ring_money       money from each battle, in %%\n"
               "#   ring_safe_steps  steps after a battle before another can start\n"
               "# To play with MOTHER Restored's original ring, use: ring_defense =\n"
               "# patch, ring_encounters = patch, ring_exp = 400, ring_money = 200,\n"
               "# ring_safe_steps = 0.\n"
               "ring_defense = %s\nring_encounters = %s\nring_exp = %d\nring_money = %d\n"
               "ring_safe_steps = %d\n",
            def, enc, c->ring_exp, c->ring_money, c->ring_safe_steps);
    fprintf(f, "\n[video]\n# Window size, in multiples of the NES picture (1-6)\nwindow_scale = %d\n"
               "# Fullscreen and VSync (stops screen tearing): 1 = on\n"
               "fullscreen = %d\nvsync = %d\n", c->window_scale, c->fullscreen, c->vsync);
    fprintf(f, "# Second screen: 1 = a second window with the map, stats and goods\n"
               "# (another monitor, or Android's other screen); second_fullscreen = 1: it fills its\n"
               "# display (F11 in it)\nsecond_screen = %d\nsecond_fullscreen = %d\n", c->second_screen, c->second_fullscreen);
    fprintf(f, "# Scaling: integer = pixel perfect (sharp, may leave borders),\n"
               "# stretch = fill the window (\"Fit\" in the menu)\nscale = %s\n", k_scale_names[c->scale_mode]);
    fprintf(f, "# Window flavour: plain (black) | mint | strawberry | banana | peanut\nwindow_flavour = %s\n", k_flavour_names[c->window_flavour]);
    fprintf(f, "# Filter: none | smooth | scanlines | crt | rounded (jagged edges\n# rounded off) | lcd (a handheld's pixel grid)\nfilter = %s\n", k_filter_names[c->filter]);
    fprintf(f, "# Motion smoothing: original | smooth (smoother movement on 120 Hz\n"
               "# and faster screens)\nmotion_smoothing = %s\n", c->motion_smooth ? "smooth" : "original");
    fprintf(f, "# Sprite flicker: original (overlapping sprites take turns, as on\n"
               "# the NES) | removed (every sprite shown, always in the same order)\n"
               "sprite_flicker = %s\n", c->no_flicker ? "removed" : "original");
    fprintf(f, "# Video signal, the cable to the TV: rgb (sharp) | composite (soft edges\n"
               "# and colour that bleeds sideways) | svideo | rf (soft and noisy)\n"
               "video_signal = %s\n",
            k_signal_names[c->signal]);
    fprintf(f, "# Scanline strength for scanlines and crt: 1 (faint) - 10 (dark)\n"
               "scanline_strength = %d\n", c->scanline_strength);
    fprintf(f, "# Screen curve for crt: 0 (flat) - 10 (very curved)\ncrt_curvature = %d\n", c->crt_curve);
    fprintf(f, "# Colours: original | ntsc | sony | monitor | rgb | soft\npalette = %s\n", k_palette_names[c->palette]);
    fprintf(f, "# Screen shape: auto (fits the window) | 4:3 | 16:9 | 16:10 | 21:9\n"
               "aspect = %s\n", k_aspect_names[c->aspect]);
    fprintf(f, "# Pixel shape: 1 = NES (slightly wide, as on a TV), 0 = square\n"
               "pixel_aspect_8_7 = %d\n", c->pixel_aspect_8_7);
    fprintf(f, "# Widest the picture gets, in NES pixels (how far widescreen reaches)\n"
               "max_width = %d\n", c->max_width);
    fprintf(f, "# Cutscenes on a wide screen: black = black bars at the sides,\n"
               "# extend = the picture fills the sides\nscene_margins = %s\n",
            c->scene_margins_extend ? "extend" : "black");
    fprintf(f, "\n[audio]\n# Volumes, 0.0 (silent) - 1.0 (full). Master is all of it.\n"
               "master_volume = %.2f\nmusic_volume = %.2f\nsfx_volume = %.2f\n",
            c->master_volume, c->music_volume, c->sfx_volume);
    fprintf(f, "# Sound output: mono (as the NES) | stereo (the two lead parts\n"
               "# a little to the left and right)\noutput = %s\n", c->stereo ? "stereo" : "mono");
    fprintf(f, "# Tone: default | soft (high notes softened, like an old TV) |\n"
               "# enhanced (RetroArch's ChipTune Enhance: fuller, with a slight echo)\n"
               "tone = %s\n", k_tone_names[c->tone]);
    fprintf(f, "# When the window is not in front: play | mute\nin_background = %s\n",
            c->background_mute ? "mute" : "play");
    fprintf(f, "# Drums in menus: 1 = the drums keep playing while a window is open\n"
               "# (the game mutes them)\nmenu_drums = %d\n", c->menu_drums);
    fprintf(f, "\n[accessibility]\n"
               "# 1: flashes in fights, scenes and melodies are dimmed or slowed\n"
               "# to under 3 a second\nreduce_flashing = %d\n"
               "# 0: the screen does not shake (hits, earthquakes)\nscreen_shake = %d\n"
               "# Colour filter for colour blindness: off | protanopia (red) |\n"
               "# deuteranopia (green) | tritanopia (blue)\ncolour_filter = %s\n"
               "# Run button (Setup's Run): hold | toggle (press to run, again to walk)\n"
               "run_button = %s\n",
            c->reduce_flashing, c->screen_shake, k_colour_names[c->colour_filter], c->run_toggle ? "toggle" : "hold");
    fprintf(f, "\n[user_mods]\n# Patches (.bps, .ips) and mod folders in the mods folder, applied in\n"
               "# this order (later ones win where they overlap): mod = on | name\n");
    for (int i = 0; i < c->user_mod_n; i++)
        fprintf(f, "mod = %s | %s\n", c->user_mod_on[i] ? "on" : "off", c->user_mod[i]);
    fprintf(f, "\n[controls]\n"
               "# Keyboard: <action> and <action>_alt (SDL key names; empty = none).\n"
               "# Gamepad: pad_<action> (SDL button names, or lefttrigger / righttrigger).\n"
               "# The left stick always moves. Esc always opens Settings; pad_options\n"
               "# can add a gamepad button for it, such as guide (MOTHER (Japan) uses\n"
               "# y, or another free button, when it is empty).\n"
               "# 1: gamepads rumble on hits and earthquakes\nrumble = %d\n", c->rumble);
    fprintf(f, "# On-screen buttons: auto (shown on a touch, hidden by keys or a\n"
               "# gamepad), on (always) or off. Tapping or clicking the field walks\n"
               "# there either way.\ntouch_controls = %s\n",
            c->touch_controls == TOUCH_ON ? "on" : c->touch_controls == TOUCH_OFF ? "off" : "auto");
    for (int i = 0; i < BIND_COUNT; i++) {
        const int k0 = c->keys[i][0], k1 = c->keys[i][1];
        fprintf(f, "%s = %s\n", k_bind_keys[i], k0 ? SDL_GetScancodeName((SDL_Scancode)k0) : "");
        fprintf(f, "%s_alt = %s\n", k_bind_keys[i], k1 ? SDL_GetScancodeName((SDL_Scancode)k1) : "");
        fprintf(f, "pad_%s = %s\n", k_bind_keys[i], pad_string(c->pad[i]));
    }
    fclose(f);
    return 1;
}
