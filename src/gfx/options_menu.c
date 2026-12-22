/* The Settings screen (see options_menu.h). It draws with the game's own
 * window font and frame tiles (CHR banks $7E/$7F, codes $80-$FF), so it
 * looks like the game's menus, and writes pollyanna.ini when closed. */
#include "engine/nmi.h"
#include "gfx/options_menu.h"
#include "platform/lola.h"
#include "platform/video.h"
#include "gfx/lang.h"
#include "platform/second_window.h"
#include "gfx/options_jp.h"
#include "gfx/render.h"
#include "platform/config.h"
#include "platform/files.h"
#include "platform/input.h"
#include "platform/video.h"
#include "rom/rom.h"
#include "mods/mods.h"
#include "game/autosave.h"
#include "game/menu.h"
#include "game/state.h"
#include "game/sounds.h"
#include "generated/rom_symbols.h"
#include "game/info_bar.h"
#include "engine/sched.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


int g_main_menu;

enum { PAGE_MAIN, PAGE_GAMEPLAY = OPTIONS_PAGE_GAMEPLAY, PAGE_GRAPHICS, PAGE_AUDIO, PAGE_MODS, PAGE_CONTROLS, PAGE_UNEQUIP, PAGE_QUANTITY, PAGE_ACCESS, PAGE_QUIT, PAGE_TITLE, PAGE_EB, PAGE_BATTLE, PAGE_STYLE };
static int s_open, s_cursor, s_page;
static int s_quit; /* Quit game: Yes was chosen */
static int s_to_title; /* Title screen: Yes was chosen */
static int s_direct;    /* opened on this page (Setup): leaving it closes */
static int s_col;       /* controls page: 0-1 keyboard keys, 2 gamepad */
static int s_capturing; /* controls page: waiting for a key or button */
static uint8_t s_unequip_id;       /* Unequip page: the party member */
static const char *s_unequip_note; /* Unequip page: what the last A did */
static uint8_t s_qty_item, s_qty_max;     /* How many?: the item and the most */
static unsigned s_qty_unit, s_qty_count;  /* its price; the choice (0: cancelled) */
/* The page grid (see page_h): sizes in tiles, rows in pixels. */
enum { PAGE_W = 32, PAGE_H = 30, ROW_H = 14, ROW_Y = 16, MAX_ROWS = 13 };
/* A row's label starts right after the cursor arrow (column 1), as in the
 * game's own menus ("\xe0Talk"). */
enum { LABEL_X = 16 };


enum {
    OPT_ASPECT, OPT_SCALE, OPT_FILTER, OPT_SCANLINES, OPT_CURVE, OPT_PALETTE, OPT_MOTION, OPT_FLICKER, OPT_SIGNAL, OPT_PIXELS, OPT_FULLSCREEN, OPT_VSYNC, OPT_WINDOW, OPT_SECOND, OPT_LANGUAGE,
    OPT_SCENES, OPT_MASTER, OPT_MUSIC, OPT_SOUND, OPT_OUTPUT, OPT_TONE, OPT_BACKGROUND, OPT_MENU_DRUMS,
    OPT_SETUP_B, OPT_SETUP_START, OPT_SETUP_SELECT, OPT_SETUP_SPEED, /* the game's Setup rows 0-3 */
    OPT_AUTOSAVE, OPT_RUNNING, OPT_INSTANT, OPT_CATCHUP, OPT_ENCOUNTERS, OPT_EXP, OPT_MONEY, OPT_MAP, OPT_INVENTORY, OPT_BUYMANY, OPT_INFOBAR, OPT_UNEQUIP, OPT_TALK, OPT_PHONE, OPT_ENEMIES, OPT_ROLLING, OPT_FASTBATTLE, OPT_DONTCARE,
    OPT_FLASHING, OPT_SHAKE, OPT_RUMBLE, OPT_TOUCH, OPT_COLOURBLIND, OPT_RUN_TOGGLE, OPT_FLAVOUR, OPT_SAVE, OPT_QUIT_NO, OPT_QUIT_YES, OPT_TITLE_NO, OPT_TITLE_YES,
    OPT_GAMEPLAY, OPT_GRAPHICS, OPT_AUDIO, OPT_ACCESS, OPT_CONTROLS, OPT_TITLE, OPT_QUIT, OPT_MODS, OPT_BATTLES, OPT_EB, OPT_STYLE, OPT_BACK,
    OPT_COUNT
};
static const char *const k_labels[OPT_COUNT] = {
    "Aspect ratio", "Scaling", "Screen filter", "Scanline strength", "Screen curve", "Colours", "Motion smoothing", "Sprite flicker", "Video signal", "Pixel shape", "Fullscreen", "VSync",
    "Window size", "Second screen", "Language", "Cutscenes", "Master volume", "Music volume", "Sound volume", "Sound output", "Tone", "In background", "Drums in menus",
    "B action", "Start action", "Select action", "Message speed",
    "Autosave", "Running", "Instant win", "Party catch-up", "Encounters", "EXP", "Money", "Map", "Pass on items", "Buy multiple items", "Info bar", "Unequip", "Talk button", "Phone storage", "Visible enemies", "Rolling HP", "Remove battle delay", "Preset names",
    "Reduce flashing", "Screen shake", "Rumble", "Touch controls", "Colour filter", "Run button", "Window flavour", "Save game", "No, keep playing", "Yes, quit", "No, keep playing", "Yes, go to title",
    "Gameplay", "Graphics", "Audio", "Accessibility", "Controls", "Return to title screen", "Quit game", "Mods", "Battles", "EarthBound Features", "Screen style", "Back",
};

/* Save game: the last result (1 saved, 2 not now) and when. */
static int s_save_result, s_can_save;
static uint32_t s_save_at;

/* The list pages: settings, links to other pages, Back. */
static const int k_main[] = { OPT_GAMEPLAY, OPT_GRAPHICS, OPT_AUDIO, OPT_CONTROLS, OPT_ACCESS, OPT_LANGUAGE, OPT_MODS, OPT_SAVE, OPT_TITLE, OPT_QUIT,
                              OPT_BACK };
/* Quit game: asks first, No under the cursor. */
static const int k_quit[] = { OPT_QUIT_NO, OPT_QUIT_YES };
/* Title screen: the same, back to the title (in a game only). */
static const int k_title[] = { OPT_TITLE_NO, OPT_TITLE_YES };
static const int k_access[] = { OPT_FLASHING, OPT_SHAKE, OPT_COLOURBLIND, OPT_RUN_TOGGLE, OPT_BACK };
/* Graphics: the window, then the picture's shape, then motion; its look
 * (colours, filter, the TV) is a page of its own, Screen style. */
static const int k_graphics[] = { OPT_FULLSCREEN, OPT_WINDOW, OPT_VSYNC, OPT_SECOND, OPT_ASPECT, OPT_SCALE, OPT_PIXELS, OPT_SCENES,
                                  OPT_MOTION, OPT_FLICKER, OPT_STYLE, OPT_BACK };
static const int k_style[] = { OPT_PALETTE, OPT_FLAVOUR, OPT_FILTER, OPT_SCANLINES, OPT_CURVE, OPT_SIGNAL, OPT_BACK };
static const int k_audio[] = { OPT_MASTER, OPT_MUSIC, OPT_SOUND, OPT_OUTPUT, OPT_TONE, OPT_MENU_DRUMS, OPT_BACKGROUND, OPT_BACK };
/* Gameplay: the message speed, getting around and saving, the buttons (the game's own Setup), shops and the
 * party; then its pages. */
static const int k_gameplay[] = { OPT_SETUP_SPEED, OPT_RUNNING, OPT_AUTOSAVE, OPT_MAP, OPT_SETUP_B, OPT_SETUP_START,
                                  OPT_SETUP_SELECT, OPT_BUYMANY, OPT_CATCHUP, OPT_BATTLES, OPT_EB, OPT_BACK };
/* Battles, a page within Gameplay: how often, what they give, their pace. */
static const int k_battle[] = { OPT_ENCOUNTERS, OPT_EXP, OPT_MONEY, OPT_FASTBATTLE, OPT_BACK };
/* EarthBound Features: what EarthBound added, a page within Gameplay;
 * the field, battles, menus, naming. */
static const int k_eb[] = { OPT_TALK, OPT_PHONE, OPT_ENEMIES, OPT_INSTANT, OPT_ROLLING, OPT_INVENTORY, OPT_UNEQUIP, OPT_INFOBAR, OPT_DONTCARE, OPT_BACK };
#define PAGE(title, a) { title, a, (int)(sizeof(a) / sizeof(a[0])) }
static const struct { const char *title; const int *items; int n; } k_pages[] = {
    [PAGE_MAIN] = PAGE("Settings", k_main),
    [PAGE_GAMEPLAY] = PAGE("Gameplay", k_gameplay),
    [PAGE_GRAPHICS] = PAGE("Graphics", k_graphics),
    [PAGE_AUDIO] = PAGE("Audio", k_audio),
    [PAGE_ACCESS] = PAGE("Accessibility", k_access),
    [PAGE_QUIT] = PAGE("Quit game", k_quit),
    [PAGE_TITLE] = PAGE("Return to title screen", k_title),
    [PAGE_EB] = PAGE("EarthBound Features", k_eb),
    [PAGE_BATTLE] = PAGE("Battles", k_battle),
    [PAGE_STYLE] = PAGE("Screen style", k_style),
};
/* The row on the main page that leads to each page. */
static const int k_page_item[] = {
    [PAGE_GAMEPLAY] = OPT_GAMEPLAY, [PAGE_GRAPHICS] = OPT_GRAPHICS, [PAGE_AUDIO] = OPT_AUDIO,
    [PAGE_CONTROLS] = OPT_CONTROLS, [PAGE_ACCESS] = OPT_ACCESS, [PAGE_QUIT] = OPT_QUIT, [PAGE_TITLE] = OPT_TITLE, [PAGE_MODS] = OPT_MODS,
};

/* The game's Setup rows are saved with the game, so they show only while
 * one is being played (not on the title or file select). */
/* Encounters, EXP and Money choices (config.h), in the order they cycle. */
static const int k_enc_rates[] = CONFIG_ENCOUNTER_RATES;
static const char *const k_enc_names[] = { "None", "Rare", "Fewer", "Normal", "More" };
static const int k_gain_rates[] = CONFIG_GAIN_RATES;
static const char *const k_gain_names[] = { "Half", "Normal", "Double", "Triple" };
static int rate_index(int v, const int *list, int n) {
    for (int i = 0; i < n; i++) if (list[i] == v) return i;
    return 0;
}

static int setup_row(int item) { return item >= OPT_SETUP_B && item <= OPT_SETUP_SPEED ? item - OPT_SETUP_B : -1; }
static int setup_shown(int item) { return g_main_menu == 0 && setup_choice_count(setup_row(item)) > 0; }

/* Rows for things MOTHER (Japan) lacks or that show the US release's
 * English names and text: hidden there, and off while it is played. */
static int us_only(int item) {
    return setup_row(item) >= 0 || item == OPT_UNEQUIP || item == OPT_DONTCARE || item == OPT_INFOBAR ||
           item == OPT_INVENTORY || item == OPT_BUYMANY || item == OPT_PHONE || item == OPT_ENEMIES || item == OPT_ROLLING;
}

/* Rolling HP brings Remove Battle Delay with it (battle.c roll_begin). */
static int rolling_on(void) { return g_config.rolling_hp && !VER_JP; }

static int volume_step(float v) {
    const int s = (int)(v * 10.0f + 0.5f);
    return s < 0 ? 0 : s > 10 ? 10 : s;
}

static void value_text(int item, char *out, size_t n) {
    static const char *const aspect[] = { "Auto", "4:3", "16:9", "16:10", "21:9" };
    static const char *const scale[] = { "Pixel perfect", "Fit" };
    static const char *const filter[] = { "None", "Smooth", "Scanlines", "CRT", "Rounded", "LCD" };
    /* SetupMenu's button choices, in the order of the setup_menu window. */
    static const char *const button_fn[] = { "Stats", "Map", "Run" };
    const int row = setup_row(item);
    if (row >= 0) {
        const int v = setup_shown(item) ? setup_choice_get(row) : row == 3 && !VER_JP ? message_speed_setting() : -1;
        if (v < 0) snprintf(out, n, "-");
        else if (row == 3) {
            static const char *const speed[] = { "Slowest", "Slow", "Normal", "Fast", "Fastest" };
            snprintf(out, n, "%s", v < 5 ? speed[v] : "?");
        }
        else snprintf(out, n, "%s", v < 3 ? button_fn[v] : "?");
        return;
    }
    switch (item) {
    case OPT_ASPECT: snprintf(out, n, "%s", aspect[g_config.aspect]); break;
    case OPT_SCALE: snprintf(out, n, "%s", scale[g_config.scale_mode]); break;
    case OPT_FILTER: snprintf(out, n, "%s", filter[g_config.filter]); break;
    case OPT_SCANLINES: snprintf(out, n, "%d/10", g_config.scanline_strength); break;
    case OPT_PALETTE: {
        static const char *const pal[] = { "Original", "NTSC TV", "Sony TV", "Monitor", "RGB", "Soft" };
        snprintf(out, n, "%s", pal[g_config.palette]);
    } break;
    case OPT_CURVE:
        if (g_config.crt_curve) snprintf(out, n, "%d/10", g_config.crt_curve);
        else snprintf(out, n, "Flat");
        break;
    case OPT_MOTION: snprintf(out, n, "%s", g_config.motion_smooth ? "On" : "Off"); break;
    case OPT_PIXELS: snprintf(out, n, "%s", g_config.pixel_aspect_8_7 ? "NES 8:7" : "Square"); break;
    case OPT_FLICKER: snprintf(out, n, "%s", g_config.no_flicker ? "Removed" : "Original"); break;
    case OPT_SIGNAL: {
        static const char *const signal[] = { "RGB", "Composite", "S-Video", "RF" };
        snprintf(out, n, "%s", signal[g_config.signal]);
    } break;
    case OPT_FULLSCREEN: snprintf(out, n, "%s", g_config.fullscreen ? "On" : "Off"); break;
    case OPT_VSYNC: snprintf(out, n, "%s", g_config.vsync ? "On" : "Off"); break;
    case OPT_SECOND: snprintf(out, n, "%s", g_config.second_screen ? "On" : "Off"); break;
    case OPT_LANGUAGE: snprintf(out, n, "%s", lang_choice_name(lang_choice_current())); break;
    case OPT_WINDOW: snprintf(out, n, "%dx", g_config.window_scale); break;
    case OPT_SCENES: snprintf(out, n, "%s", g_config.scene_margins_extend ? "Extended" : "Default"); break;
    case OPT_MASTER: snprintf(out, n, "%d/10", volume_step(g_config.master_volume)); break;
    case OPT_MUSIC: snprintf(out, n, "%d/10", volume_step(g_config.music_volume)); break;
    case OPT_OUTPUT: snprintf(out, n, "%s", g_config.stereo ? "Stereo" : "Mono"); break;
    case OPT_TONE: {
        static const char *const tone[] = { "Default", "Soft", "Enhanced" };
        snprintf(out, n, "%s", tone[g_config.tone]);
    } break;
    case OPT_BACKGROUND: snprintf(out, n, "%s", g_config.background_mute ? "Mute" : "Play"); break;
    case OPT_MENU_DRUMS: snprintf(out, n, "%s", g_config.menu_drums ? "On" : "Off"); break;
    case OPT_SOUND: snprintf(out, n, "%d/10", volume_step(g_config.sfx_volume)); break;
    case OPT_AUTOSAVE: snprintf(out, n, "%s", g_config.autosave ? "On" : "Off"); break;
    case OPT_FLASHING: snprintf(out, n, "%s", g_config.reduce_flashing ? "On" : "Off"); break;
    case OPT_SHAKE: snprintf(out, n, "%s", g_config.screen_shake ? "On" : "Off"); break;
    case OPT_RUMBLE: snprintf(out, n, "%s", g_config.rumble ? "On" : "Off"); break;
    case OPT_TOUCH: snprintf(out, n, "%s", g_config.touch_controls == TOUCH_ON ? "On" : g_config.touch_controls == TOUCH_OFF ? "Off" : "Auto"); break;
    case OPT_COLOURBLIND: {
        static const char *const cb[] = { "Off", "Protanopia", "Deuteranopia", "Tritanopia" };
        snprintf(out, n, "%s", cb[g_config.colour_filter]);
    } break;
    case OPT_RUN_TOGGLE: snprintf(out, n, "%s", g_config.run_toggle ? "Toggle" : "Hold"); break;
    case OPT_FLAVOUR: {
        static const char *const fl[] = { "Plain", "Mint", "Strawberry", "Banana", "Peanut" };
        snprintf(out, n, "%s", fl[g_config.window_flavour]);
    } break;
    case OPT_RUNNING:
        if (VER_JP) {
            static const char *const r[] = { "Off", "Default", "Fixed" };
            snprintf(out, n, "%s", r[g_config.run_jp]);
        } else {
            snprintf(out, n, "%s", g_config.run_fixed ? "Fixed" : "Default");
        }
        break;
    case OPT_INSTANT: snprintf(out, n, "%s", g_config.instant_win ? "On" : "Off"); break;
    case OPT_CATCHUP: snprintf(out, n, "%s", g_config.party_catch_up ? "On" : "Off"); break;
    case OPT_ENCOUNTERS: snprintf(out, n, "%s", k_enc_names[rate_index(g_config.encounter_rate, k_enc_rates, 5)]); break;
    case OPT_EXP: snprintf(out, n, "%s", k_gain_names[rate_index(g_config.exp_rate, k_gain_rates, 4)]); break;
    case OPT_MONEY: snprintf(out, n, "%s", k_gain_names[rate_index(g_config.money_rate, k_gain_rates, 4)]); break;
    case OPT_MAP: snprintf(out, n, "%s", g_config.new_map ? "New" : "Original"); break;
    case OPT_INVENTORY: snprintf(out, n, "%s", g_config.easy_inventory ? "On" : "Off"); break;
    case OPT_BUYMANY: snprintf(out, n, "%s", g_config.buy_many ? "On" : "Off"); break;
    case OPT_INFOBAR: snprintf(out, n, "%s", g_config.info_bar ? "On" : "Off"); break;
    case OPT_UNEQUIP: snprintf(out, n, "%s", g_config.unequip ? "On" : "Off"); break;
    case OPT_TALK: snprintf(out, n, "%s", g_config.talk_button ? "On" : "Off"); break;
    case OPT_PHONE: snprintf(out, n, "%s", g_config.phone_storage ? "On" : "Off"); break;
    case OPT_ENEMIES: snprintf(out, n, "%s", g_config.visible_enemies ? "On" : "Off"); break;
    case OPT_ROLLING: snprintf(out, n, "%s", g_config.rolling_hp ? "On" : "Off"); break;
    case OPT_FASTBATTLE: snprintf(out, n, "%s", g_config.fast_battles || rolling_on() ? "On" : "Off"); break;
    case OPT_DONTCARE: snprintf(out, n, "%s", g_config.dont_care ? "On" : "Off"); break;
    default: out[0] = 0; break;
    }
}

/* A line under the list for the selected row, in the game's font
 * (letters, digits and ! ? : , - . /). Longer than a line (29), it wraps
 * onto a second one (hint_lines). */
static const char *hint_text(int item) {
    /* Only the less obvious rows have a hint; the rest show none. */
    switch (item) {
    case OPT_SCALE: return g_config.scale_mode == SCALE_INTEGER ? "Sharp, may leave borders" : "Fills window, less sharp";
    case OPT_PALETTE: {
        static const char *const pal[] = { "Standard emulator colours", "NES Colours", "Sony TV: warmer, richer", "Studio monitor: deeper", "RGB chip: crisp, bright", "Gentler, softer colours" };
        return pal[g_config.palette];
    }
    case OPT_PIXELS: return g_config.pixel_aspect_8_7 ? "NES pixels, as on a CRT TV" : "Square pixels, no stretch";
    case OPT_SECOND: return g_config.second_screen ? "Map, State, Goods on another screen" : NULL;
    case OPT_SCENES: return g_config.scene_margins_extend ? "Cutscenes fill wide screens" : "Black bars beside cutscenes";
    case OPT_SETUP_B: case OPT_SETUP_START: case OPT_SETUP_SELECT: {
        /* What pressing the button does in the field (saved with the game). */
        static const char *const what[] = { "Shows your party stats", "Opens the map outdoors", "Hold it to run" };
        const int v = setup_choice_get(setup_row(item));
        if (v == 1 && g_config.new_map) return "Opens the map"; /* Map: New, anywhere */
        return v >= 0 && v < 3 ? what[v] : NULL;
    }
    case OPT_TONE: {
        static const char *const tone[] = { "Clear NES sound", "Softer, like an old TV", "Fuller, with a slight echo" };
        return tone[g_config.tone];
    }
    /* (Only muted: the game plays on.) */
    case OPT_BACKGROUND: return g_config.background_mute ? "Mutes on focus lost" : "Plays on focus lost";
    case OPT_MENU_DRUMS: return g_config.menu_drums ? "Drums keep playing in menus" : "Menus mute drums, as on NES";
    case OPT_RUMBLE: return "Turn on controller rumble";
    case OPT_RUNNING:
        if (VER_JP)
            return g_config.run_jp == 2 ? "Select or Start: only you run"
                 : g_config.run_jp ? "Select or Start: all speed up" : "No running, as the original";
        return g_config.run_fixed ? "Run speeds up only you" : "Run speeds up the whole game";
    case OPT_INSTANT: return "Automatically beat weaker enemies";
    case OPT_CATCHUP: return "Allies join near your level";
    case OPT_ENCOUNTERS: return "How often battles happen";
    case OPT_EXP: return "Increase/Decrease EXP gained";
    case OPT_MONEY: return "Increase/Decrease money gained";
    case OPT_MAP: return g_config.new_map ? "A map of every area" : "Town maps, as on NES";
    case OPT_INVENTORY: return "Items go to whoever has room";
    case OPT_BUYMANY: return "Buy up to 9 of an item";
    case OPT_INFOBAR: return "Show more info in menus";
    case OPT_UNEQUIP: return "Unequip from the State menu";
    case OPT_TALK: return "Talk or check with one button";
    case OPT_PHONE: return "Phones let Minnie keep items";
    case OPT_ENEMIES: return "Enemies appear on the map";
    case OPT_ROLLING: return "EarthBound's rolling HP";
    case OPT_FASTBATTLE: return rolling_on() ? "Always on with Rolling HP" : "Remove battle delay";
    case OPT_BATTLES: return "Encounters, rewards and pace";
    case OPT_STYLE: return "Colours, filters and TV look";
    case OPT_DONTCARE: return "Preset names on name select";
    case OPT_TITLE_NO: case OPT_TITLE_YES:
    case OPT_QUIT_NO: case OPT_QUIT_YES: return "Unsaved progress will be lost";
    default: return NULL;
    }
}

static int wrap(int v, int d, int n) { return ((v + d) % n + n) % n; }

static unsigned utf8_next(const char **s);

/* A hint in lines of at most 29 characters (the list's inner width),
 * broken at the last space that fits. Returns 1 or 2. */
static int hint_lines(const char *t, char l1[96], char l2[96]) {
    /* Byte offsets of each character (UTF-8: Japanese is 3 a character). */
    int at[128], n = 0;
    for (const char *s = t; *s && n < 127;) { at[n++] = (int)(s - t); utf8_next(&s); }
    at[n] = (int)strlen(t);
    if (n <= 29) { snprintf(l1, 96, "%s", t); l2[0] = 0; return 1; }
    int cut = 29;
    while (cut > 0 && t[at[cut]] != ' ') cut--;
    if (!cut) cut = 29;
    snprintf(l1, 96, "%.*s", at[cut], t);
    const int from = cut + (t[at[cut]] == ' ');
    const int end = from + 29 < n ? from + 29 : n;
    snprintf(l2, 96, "%.*s", at[end] - at[from], t + at[from]);
    return 2;
}
int lang_hint_fits(const char *t) {
    char l1[96], l2[96];
    /* (All of it is there, but for the space it was broken at.) */
    const int lines = hint_lines(t, l1, l2);
    return strlen(l1) + strlen(l2) + (lines == 2 && t[strlen(l1)] == ' ') >= strlen(t);
}
static float step_volume(float v, int d) {
    int s = volume_step(v) + d;
    s = s < 0 ? 0 : s > 10 ? 10 : s;
    return (float)s / 10.0f;
}

static void change(int item, int d) {
    const int row = setup_row(item);
    if (row >= 0) {
        const int n = setup_choice_count(row);
        if (n <= 0) return;
        if (!setup_shown(item)) {
            /* Saved with a game, and none is loaded: the message speed
             * waits in the settings for the next one (not MOTHER (Japan),
             * whose file select has its own). */
            if (row == 3 && !VER_JP) {
                const int v = message_speed_setting();
                g_config.message_speed = v < 0 ? 0 : wrap(v, d, n);
            }
            return;
        }
        const int v = setup_choice_get(row);
        setup_choice_set(row, v < 0 ? 0 : wrap(v, d, n));
        /* One message speed for every game: the next one loaded gets it. */
        if (row == 3 && !VER_JP) g_config.message_speed = setup_choice_get(row);
        return;
    }
    switch (item) {
    case OPT_ASPECT:
        g_config.aspect = (AspectMode)wrap(g_config.aspect, d, 5);
        video_update_layout();
        break;
    case OPT_SCALE: g_config.scale_mode = (ScaleMode)wrap(g_config.scale_mode, d, 2); break;
    case OPT_FILTER: g_config.filter = (FilterMode)wrap(g_config.filter, d, FILTER_COUNT); break;
    case OPT_FLAVOUR: g_config.window_flavour = wrap(g_config.window_flavour, d, WINDOW_FLAVOUR_COUNT); break;
    case OPT_MOTION: g_config.motion_smooth = !g_config.motion_smooth; break;
    case OPT_SCANLINES: {
        int v = g_config.scanline_strength + d;
        g_config.scanline_strength = v < 1 ? 1 : v > 10 ? 10 : v;
    } break;
    case OPT_PALETTE:
        g_config.palette = wrap(g_config.palette, d, NES_PALETTE_COUNT);
        nes_palette_apply(g_config.palette);
        break;
    case OPT_CURVE: {
        int v = g_config.crt_curve + d;
        g_config.crt_curve = v < 0 ? 0 : v > 10 ? 10 : v;
    } break;
    case OPT_FLICKER: g_config.no_flicker = !g_config.no_flicker; break;
    case OPT_SIGNAL: g_config.signal = wrap(g_config.signal, d, SIGNAL_COUNT); break;
    case OPT_PIXELS:
        g_config.pixel_aspect_8_7 = !g_config.pixel_aspect_8_7;
        video_update_layout();
        break;
    case OPT_FULLSCREEN: video_set_fullscreen(!g_config.fullscreen); break;
    case OPT_VSYNC: video_set_vsync(!g_config.vsync); break;
    case OPT_SECOND: g_config.second_screen = !g_config.second_screen; break;
    case OPT_LANGUAGE: lang_choose(wrap(lang_choice_current(), d, lang_choices())); break;
    case OPT_WINDOW: video_set_window_scale(wrap(g_config.window_scale - 1, d, 6) + 1); break;
    case OPT_SCENES: g_config.scene_margins_extend = !g_config.scene_margins_extend; break;
    case OPT_MASTER: g_config.master_volume = step_volume(g_config.master_volume, d); break;
    case OPT_MUSIC: g_config.music_volume = step_volume(g_config.music_volume, d); break;
    case OPT_OUTPUT: g_config.stereo = !g_config.stereo; break;
    case OPT_TONE: g_config.tone = wrap(g_config.tone, d, TONE_COUNT); break;
    case OPT_BACKGROUND: g_config.background_mute = !g_config.background_mute; break;
    case OPT_MENU_DRUMS: g_config.menu_drums = !g_config.menu_drums; break;
    case OPT_SOUND: g_config.sfx_volume = step_volume(g_config.sfx_volume, d); break;
    case OPT_AUTOSAVE: g_config.autosave = !g_config.autosave; break;
    case OPT_FLASHING: g_config.reduce_flashing = !g_config.reduce_flashing; break;
    case OPT_SHAKE: g_config.screen_shake = !g_config.screen_shake; break;
    case OPT_RUMBLE:
        g_config.rumble = !g_config.rumble;
        input_rumble(0.5f, 200); /* a taste of it */
        break;
    case OPT_TOUCH: g_config.touch_controls = (g_config.touch_controls + (d < 0 ? 2 : 1)) % 3; break;
    case OPT_COLOURBLIND:
        g_config.colour_filter = wrap(g_config.colour_filter, d, COLOUR_FILTER_COUNT);
        nes_palette_apply(g_config.palette);
        break;
    case OPT_RUN_TOGGLE: g_config.run_toggle = !g_config.run_toggle; break;
    case OPT_RUNNING:
        if (VER_JP) g_config.run_jp = wrap(g_config.run_jp, d, 3);
        else g_config.run_fixed = !g_config.run_fixed;
        break;
    case OPT_INSTANT: g_config.instant_win = !g_config.instant_win; break;
    case OPT_CATCHUP: g_config.party_catch_up = !g_config.party_catch_up; break;
    case OPT_ENCOUNTERS:
        g_config.encounter_rate = k_enc_rates[wrap(rate_index(g_config.encounter_rate, k_enc_rates, 5), d, 5)];
        break;
    case OPT_EXP: g_config.exp_rate = k_gain_rates[wrap(rate_index(g_config.exp_rate, k_gain_rates, 4), d, 4)]; break;
    case OPT_MAP: g_config.new_map = !g_config.new_map; break;
    case OPT_MONEY: g_config.money_rate = k_gain_rates[wrap(rate_index(g_config.money_rate, k_gain_rates, 4), d, 4)]; break;
    case OPT_INVENTORY: g_config.easy_inventory = !g_config.easy_inventory; break;
    case OPT_BUYMANY: g_config.buy_many = !g_config.buy_many; break;
    case OPT_INFOBAR: g_config.info_bar = !g_config.info_bar; break;
    case OPT_UNEQUIP: g_config.unequip = !g_config.unequip; break;
    case OPT_TALK: g_config.talk_button = !g_config.talk_button; break;
    case OPT_PHONE: g_config.phone_storage = !g_config.phone_storage; break;
    case OPT_ENEMIES: g_config.visible_enemies = !g_config.visible_enemies; break;
    case OPT_ROLLING: g_config.rolling_hp = !g_config.rolling_hp; break;
    case OPT_FASTBATTLE: if (!rolling_on()) g_config.fast_battles = !g_config.fast_battles; break;
    case OPT_DONTCARE: g_config.dont_care = !g_config.dont_care; break;
    default: break;
    }
}

void options_open(void) {
    /* Saving from here: only if the party was walking freely just now. */
    s_can_save = autosave_can_save_now();
    s_save_result = 0;
    options_open_page(PAGE_MAIN);
    g_ram[RAM_soundqueue_pulseg0] = PulseG0_MenuBloop;
}

void options_open_setup(void) {
    /* The game's Setup command: the main Settings page, with the game
     * running underneath, waiting (so the music plays on). Saving needs
     * the party walking freely, which it isn't in a command window. */
    s_can_save = 0;
    s_save_result = 0;
    options_open_page(PAGE_MAIN);
    s_direct = 1;
    g_ram[RAM_soundqueue_pulseg0] = PulseG0_MenuBloop;
}

void options_open_quantity(uint8_t item, unsigned unit_price, uint8_t max) {
    options_open_page(PAGE_QUANTITY);
    g_ram[RAM_soundqueue_pulseg0] = PulseG0_MenuBloop;
    s_qty_item = item;
    s_qty_unit = unit_price;
    s_qty_max = max;
    s_qty_count = 1;
}

unsigned options_quantity(void) { return s_qty_count; }

void options_open_unequip(uint8_t id) {
    options_open_page(PAGE_UNEQUIP);
    g_ram[RAM_soundqueue_pulseg0] = PulseG0_MenuBloop;
    s_unequip_id = id;
    s_unequip_note = NULL;
}

void options_open_page(int page) {
    s_open = 1;
    s_cursor = 0;
    s_col = 0;
    s_page = page;
    s_direct = page != PAGE_MAIN;
    s_capturing = 0;
}

int options_is_open(void) { return s_open; }
/* The save just made couldn't be written: its note says so. */
static uint32_t s_failed_at;
void options_save_failed(void) {
    if (s_open && s_save_result) s_save_result = 2;
    else s_failed_at = REAL_FRAMES() ? REAL_FRAMES() : 1;
}
int options_take_quit(void) { const int q = s_quit; s_quit = 0; return q; }
int options_take_title(void) { const int q = s_to_title; s_to_title = 0; return q; }
int options_game_runs(void) { return s_open && s_direct; }

static void close_menu(void) {
    s_open = 0;
    config_save(&g_config, config_path());
}

/* The rows of a list page as shown: Scanline strength only with a
 * filter that has scanlines, the game's Setup rows only in a game. */
static int page_items(int page, int *out) {
    int n = 0;
    for (int i = 0; i < k_pages[page].n; i++) {
        const int item = k_pages[page].items[i];
        if (item == OPT_SCANLINES && g_config.filter != FILTER_SCANLINES)
            continue;
        if (item == OPT_CURVE && g_config.filter != FILTER_CRT) continue;
        /* Message speed stays, as "-" out of a game, so it is not missed. */
        if (setup_row(item) >= 0 && !setup_shown(item) && item != OPT_SETUP_SPEED) continue;
        if (item == OPT_WINDOW && g_config.fullscreen) continue; /* only a window has a size */
        if (item == OPT_SECOND && !second_window_available()) continue; /* needs a second display */
        /* Language: only with a choice (a lang file, or MOTHER (Japan)'s
         * Japanese against English). */
        if (item == OPT_LANGUAGE && lang_choices() <= 2 && !VER_JP) continue;
        if (item == OPT_TITLE && g_main_menu) continue; /* already there */
        if (item == OPT_SAVE && g_main_menu) continue;   /* in a game only */
        if (VER_JP && us_only(item)) continue;
        out[n++] = item;
    }
    return n;
}

/* To a list page, the cursor on the given row. */
static void go_to(int page, int item) {
    int items[OPT_COUNT];
    const int n = page_items(page, items);
    s_page = page;
    s_cursor = 0;
    for (int i = 0; i < n; i++)
        if (items[i] == item) s_cursor = i;
}

/* B or Back: the main page (and a page opened directly) closes the
 * screen; the others go back to the main page. */
static void leave_page(void) {
    if (s_page == PAGE_EB) go_to(PAGE_GAMEPLAY, OPT_EB); /* pages within Gameplay */
    else if (s_page == PAGE_BATTLE) go_to(PAGE_GAMEPLAY, OPT_BATTLES);
    else if (s_page == PAGE_STYLE) go_to(PAGE_GRAPHICS, OPT_STYLE); /* within Graphics */
    else if (s_page == PAGE_MAIN || s_direct) close_menu();
    else go_to(PAGE_MAIN, k_page_item[s_page]);
}

static void open_page(int page) {
    s_page = page;
    s_cursor = 0;
    s_col = 0;
}

/* The mods page: the player's mods from the mods folder, then Back.
 * Changes are saved and take effect at the next start (the ROM image is
 * built at startup). */
enum { MR_USER, MR_NONE, MR_BACK };
typedef struct { int kind, idx; } ModRow;
#define MAX_MOD_ROWS (CONFIG_MAX_USER_MODS + 2)
static int s_mods_top; /* first row shown when the list is longer than the page */

static int mod_rows(ModRow *r) {
    int n = 0;
    for (int i = 0; i < mods_user_count(); i++) r[n++] = (ModRow){ MR_USER, i };
    if (!mods_user_count()) r[n++] = (ModRow){ MR_NONE, 0 };
    r[n++] = (ModRow){ MR_BACK, 0 };
    return n;
}
static int mod_row_selectable(ModRow r) { return r.kind == MR_USER || r.kind == MR_BACK; }

/* s_cursor is a row index; it skips the "None" line. */
static void mods_fix_cursor(const ModRow *r, int n, int d) {
    if (s_cursor < 0 || s_cursor >= n) s_cursor = 0;
    for (int k = 0; k < n && !mod_row_selectable(r[s_cursor]); k++) s_cursor = wrap(s_cursor, d ? d : 1, n);
    if (s_cursor < s_mods_top) s_mods_top = s_cursor;
    if (s_cursor >= s_mods_top + MAX_ROWS) s_mods_top = s_cursor - MAX_ROWS + 1;
    if (s_mods_top > n - MAX_ROWS) s_mods_top = n - MAX_ROWS;
    if (s_mods_top < 0) s_mods_top = 0;
}

static void mods_update(uint8_t pressed) {
    ModRow r[MAX_MOD_ROWS];
    const int n = mod_rows(r);
    mods_fix_cursor(r, n, 1);
    if (pressed & PAD_UP) { s_cursor = wrap(s_cursor, -1, n); mods_fix_cursor(r, n, -1); }
    if (pressed & PAD_DOWN) { s_cursor = wrap(s_cursor, 1, n); mods_fix_cursor(r, n, 1); }
    const ModRow cur = r[s_cursor];
    if ((pressed & (PAD_B | PAD_START)) || (cur.kind == MR_BACK && (pressed & PAD_A))) {
        s_mods_top = 0;
        leave_page();
        return;
    }
    if (pressed & (PAD_A | PAD_LEFT | PAD_RIGHT)) {
        if (cur.kind == MR_USER) mods_user_toggle(cur.idx);
    }
    /* Select moves a mod up the load order (later mods win). */
    if ((pressed & PAD_SELECT) && cur.kind == MR_USER && mods_user_count() > 1) {
        mods_user_move_up(cur.idx);
        s_cursor = cur.idx == 0 ? s_cursor + mods_user_count() - 1 : s_cursor - 1;
        mods_fix_cursor(r, n, -1);
    }
}

/* ---------------------------------------------------------------- */
/* Controls page                                                     */

/* The rows: the actions, Rumble, then Reset to defaults and Back side by
 * side on the last row. */
enum { CTL_RUMBLE = BIND_COUNT, CTL_TOUCH, CTL_RESET, CTL_BACK, CTL_COUNT, CTL_ROWS = BIND_COUNT + 3 };
static const char *const k_bind_labels[BIND_COUNT] = {
    "Up", "Down", "Left", "Right", "A", "B", "Start", "Select",
    "Talk", "Fast fwd", "Settings", "Fullscreen",
};

/* A key or button may do one thing: bind it here, take it off elsewhere. */
static void assign(int row, int col, int code) {
    if (col < 2) {
        for (int b = 0; b < BIND_COUNT; b++)
            for (int k = 0; k < BIND_KEYS; k++)
                if (g_config.keys[b][k] == code) g_config.keys[b][k] = 0;
        g_config.keys[row][col] = code;
    } else {
        for (int b = 0; b < BIND_COUNT; b++)
            if (g_config.pad[b] == code) g_config.pad[b] = BIND_PAD_NONE;
        g_config.pad[row] = code;
    }
}

static void controls_update(uint8_t pressed) {
    if (s_capturing) {
        int code;
        if (input_capture_poll(&code)) {
            s_capturing = 0;
            if (code >= 0) assign(s_cursor, s_col, code);
        }
        return;
    }
    if (pressed & PAD_UP) s_cursor = wrap(s_cursor, -1, CTL_COUNT);
    if (pressed & PAD_DOWN) s_cursor = wrap(s_cursor, 1, CTL_COUNT);
    if (s_cursor < BIND_COUNT) {
        if (pressed & PAD_LEFT) s_col = wrap(s_col, -1, 3);
        if (pressed & PAD_RIGHT) s_col = wrap(s_col, 1, 3);
    } else if (s_cursor == CTL_RUMBLE) {
        if (pressed & (PAD_LEFT | PAD_RIGHT | PAD_A)) change(OPT_RUMBLE, 1);
    } else if (s_cursor == CTL_TOUCH) {
        if (pressed & (PAD_RIGHT | PAD_A)) change(OPT_TOUCH, 1);
        if (pressed & PAD_LEFT) change(OPT_TOUCH, -1);
    } else if (pressed & (PAD_LEFT | PAD_RIGHT)) {
        s_cursor = s_cursor == CTL_RESET ? CTL_BACK : CTL_RESET; /* side by side */
    }
    if (pressed & (PAD_B | PAD_START)) { leave_page(); return; }
    if (s_cursor == CTL_RUMBLE || s_cursor == CTL_TOUCH) return;
    if (pressed & PAD_A) {
        if (s_cursor == CTL_BACK) { leave_page(); return; }
        if (s_cursor == CTL_RESET) { config_default_controls(&g_config); return; }
        s_capturing = 1;
        input_capture_begin(s_col < 2);
        return;
    }
    if ((pressed & PAD_SELECT) && s_cursor < BIND_COUNT) {
        if (s_col < 2) g_config.keys[s_cursor][s_col] = 0;
        else g_config.pad[s_cursor] = BIND_PAD_NONE;
    }
}

/* The Unequip page: the four equipment slots, then Back. */
static void unequip_update(uint8_t pressed) {
    const int n = 5;
    if (pressed & PAD_UP) { s_cursor = wrap(s_cursor, -1, n); s_unequip_note = NULL; }
    if (pressed & PAD_DOWN) { s_cursor = wrap(s_cursor, 1, n); s_unequip_note = NULL; }
    if ((pressed & (PAD_B | PAD_START)) || (s_cursor == 4 && (pressed & PAD_A))) { leave_page(); return; }
    if (pressed & PAD_A) {
        static const char *const k_note[] = { "Put away in Goods", "No room in Goods", "Nothing worn there" };
        s_unequip_note = k_note[UnequipSlot(s_unequip_id, s_cursor)];
    }
}

/* How many? (Pass on items, shops): left/right or up/down, A buys, B
 * cancels. */
static void quantity_update(uint8_t pressed) {
    if (pressed & (PAD_RIGHT | PAD_UP)) s_qty_count = s_qty_count < s_qty_max ? s_qty_count + 1 : 1;
    if (pressed & (PAD_LEFT | PAD_DOWN)) s_qty_count = s_qty_count > 1 ? s_qty_count - 1 : s_qty_max;
    if (pressed & PAD_B) { s_qty_count = 0; s_open = 0; return; }
    if (pressed & (PAD_A | PAD_START)) s_open = 0;
}

/* The game's menu sounds (its cursor loop's): a move, or a choice. They
 * are queued for the sound driver, which runs while the menu is open. */
static void menu_sound(uint8_t pressed) {
    if (s_capturing) return;
    if (pressed & (PAD_A | PAD_B | PAD_START)) g_ram[RAM_soundqueue_pulseg0] = PulseG0_MenuBloop;
    else if (pressed & (PAD_UP | PAD_DOWN | PAD_LEFT | PAD_RIGHT)) g_ram[RAM_soundqueue_pulseg0] = PulseG0_Unk;
}

void options_update(uint8_t pressed) {
    if (!s_open) return;
    menu_sound(pressed);
    if (s_page == PAGE_UNEQUIP) { unequip_update(pressed); return; }
    if (s_page == PAGE_QUANTITY) { quantity_update(pressed); return; }
    if (s_page == PAGE_MODS) { mods_update(pressed); return; }
    if (s_page == PAGE_CONTROLS) { controls_update(pressed); return; }
    int items[OPT_COUNT];
    const int n = page_items(s_page, items);
    if (s_cursor >= n) s_cursor = n - 1;
    const int item = items[s_cursor];
    /* Leaving a page: the main page closes the menu, the others go back. */
    const int leave = (pressed & (PAD_B | PAD_START)) || (item == OPT_BACK && (pressed & PAD_A));
    if (leave) { leave_page(); return; }
    if (pressed & PAD_UP) s_cursor = wrap(s_cursor, -1, n);
    if (pressed & PAD_DOWN) s_cursor = wrap(s_cursor, 1, n);
    if (pressed & PAD_LEFT) change(item, -1);
    if (pressed & PAD_RIGHT) change(item, 1);
    if (pressed & PAD_A) {
        switch (item) {
        case OPT_GAMEPLAY: open_page(PAGE_GAMEPLAY); return;
        case OPT_GRAPHICS: open_page(PAGE_GRAPHICS); return;
        case OPT_AUDIO: open_page(PAGE_AUDIO); return;
        case OPT_ACCESS: open_page(PAGE_ACCESS); return;
        case OPT_CONTROLS: open_page(PAGE_CONTROLS); return;
        case OPT_MODS: open_page(PAGE_MODS); return;
        case OPT_EB: open_page(PAGE_EB); return;
        case OPT_BATTLES: open_page(PAGE_BATTLE); return;
        case OPT_STYLE: open_page(PAGE_STYLE); return;
        case OPT_QUIT: open_page(PAGE_QUIT); return;
        case OPT_QUIT_NO: leave_page(); return;
        case OPT_QUIT_YES: s_quit = 1; close_menu(); return;
        case OPT_TITLE: open_page(PAGE_TITLE); return;
        case OPT_SAVE:
            s_save_result = s_can_save && autosave_save_now(1) ? 1 : 2;
            s_save_at = REAL_FRAMES();
            return;
        case OPT_TITLE_NO: leave_page(); return;
        case OPT_TITLE_YES: s_to_title = 1; close_menu(); return;
        default: change(item, 1); break;
        }
    }
}

/* ---------------------------------------------------------------- */
/* Drawing with the game's window tiles                              */

static void draw_chr(int x, int y, uint8_t bank, uint8_t tile) {
    const uint8_t *t = chr_tile(bank, tile);
    const uint32_t white = g_nes_rgb[0x30], black = g_nes_rgb[0x0f];
    for (int r = 0; r < 8; r++) {
        const int yy = y + r;
        if (yy < 0 || yy >= g_dst.h) continue;
        for (int c = 0; c < 8; c++) {
            const int xx = x + c;
            if (xx < 0 || xx >= g_dst.w) continue;
            const int b = 7 - c;
            const int ci = ((t[r] >> b) & 1) | (((t[r + 8] >> b) & 1) << 1);
            g_dst.px[yy * g_dst.w + xx] = ci ? white : black;
        }
    }
}

/* A game font code: $80-$BF in CHR bank $7E, $C0-$FF in $7F. */
static void draw_code(int x, int y, uint8_t code) { draw_chr(x, y, code < 0xc0 ? 0x7e : 0x7f, code & 0x3f); }

/* The US window font's frame, space and cursor codes, drawn with MOTHER
 * (Japan)'s own tiles for them when that is played. */
static void draw_tile(int x, int y, uint8_t code) {
    if (VER_JP) {
        switch (code) {
        case 0xa0: code = 0xc0; break; /* space */
        case 0xe0: code = 0xc4; break; /* cursor arrow */
        case 0xdb: code = 0x80; break;
        case 0xdc: code = 0x81; break;
        case 0xdd: code = 0x82; break;
        case 0xfb: code = 0x83; break;
        case 0xfc: code = 0x84; break;
        case 0xfd: code = 0x85; break;
        case 0xde: code = 0xbe; break;
        case 0xdf: code = 0xbf; break;
        default: break;
        }
    }
    draw_code(x, y, code);
}

/* Shapes the game's font lacks (PlayStation face buttons, '+', the info
 * bar's arrows), drawn by the port: one byte per row, MSB on the left. */
static const uint8_t k_glyphs[][8] = {
    { 0x00, 0x42, 0x24, 0x18, 0x18, 0x24, 0x42, 0x00 }, /* \x01 cross */
    { 0x00, 0x3c, 0x42, 0x42, 0x42, 0x42, 0x3c, 0x00 }, /* \x02 circle */
    { 0x00, 0x7e, 0x42, 0x42, 0x42, 0x42, 0x7e, 0x00 }, /* \x03 square */
    { 0x00, 0x18, 0x18, 0x24, 0x24, 0x42, 0x7e, 0x00 }, /* \x04 triangle */
    { 0x00, 0x18, 0x18, 0x7e, 0x7e, 0x18, 0x18, 0x00 }, /* '+' */
    { 0x00, 0x18, 0x3c, 0x7e, 0x18, 0x18, 0x18, 0x00 }, /* \x05 up arrow: better */
    { 0x00, 0x18, 0x18, 0x18, 0x7e, 0x3c, 0x18, 0x00 }, /* \x06 down arrow: worse */
    { 0x00, 0x00, 0x7e, 0x00, 0x00, 0x7e, 0x00, 0x00 }, /* \x07 '=': the same */
    { 0x00, 0x18, 0x18, 0x30, 0x00, 0x00, 0x00, 0x00 }, /* apostrophe */
    { 0x00, 0x30, 0x18, 0x0c, 0x00, 0x00, 0x00, 0x00 }, /* backtick (the ` key) */
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x30, 0x30, 0x00 }, /* '.' (MOTHER's font has none) */
    { 0x00, 0x30, 0x30, 0x00, 0x00, 0x30, 0x30, 0x00 }, /* ':' (the same) */
    { 0x62, 0x66, 0x0c, 0x18, 0x30, 0x66, 0x46, 0x00 }, /* '%' (neither game's font has one) */
};

static void draw_glyph(int x, int y, const uint8_t *rows) {
    const uint32_t white = g_nes_rgb[0x30], black = g_nes_rgb[0x0f];
    for (int r = 0; r < 8; r++) {
        const int yy = y + r;
        if (yy < 0 || yy >= g_dst.h) continue;
        for (int c = 0; c < 8; c++) {
            const int xx = x + c;
            if (xx >= 0 && xx < g_dst.w) g_dst.px[yy * g_dst.w + xx] = (rows[r] << c) & 0x80 ? white : black;
        }
    }
}

static uint8_t char_code(char ch) {
    if (ch >= 'A' && ch <= 'Z') return (uint8_t)(0xc1 + (ch - 'A'));
    if (ch >= 'a' && ch <= 'z') return (uint8_t)(0xe1 + (ch - 'a'));
    if (ch >= '0' && ch <= '9') return (uint8_t)(0xb0 + (ch - '0'));
    switch (ch) {
    case '!': return 0xa1;
    case '?': return 0xa2;
    case ':': return 0xaa;
    case ',': return 0xac;
    case '-': return 0xad;
    case '.': return 0xae;
    case '/': return 0xaf;
    case '\'': return 0xa7;
    case '$': return 0xa4;
    case '"': return 0xa6;
    case '(': return 0xa8;
    case ')': return 0xa9;
    case ';': return 0xab;
    default: return 0xa0; /* space */
    }
}

/* MOTHER (Japan)'s CHR has kana where the US font has letters. Its
 * capitals, digits and some signs are in bank $7D (the letters its menu
 * IRQs swap in for PSI, HP and $), '!' '?' and the long dash in $7F; the
 * text is drawn in capitals. 0: not there. */
static int jp_char(char ch, uint8_t *bank, uint8_t *tile) {
    *bank = 0x7d;
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
    if (ch >= 'A' && ch <= 'Z') *tile = (uint8_t)(1 + ch - 'A');
    else if (ch >= '0' && ch <= '4') *tile = (uint8_t)(27 + ch - '0');
    else if (ch >= '5' && ch <= '9') *tile = (uint8_t)(59 + ch - '5');
    else {
        switch (ch) {
        case '$': *tile = 0; break;
        case ',': *tile = 32; break;
        case '(': *tile = 52; break;
        case ')': *tile = 53; break;
        case '/': *tile = 54; break;
        case '!': *bank = 0x7f; *tile = 1; break;
        case '?': *bank = 0x7f; *tile = 2; break;
        case '-': *bank = 0x7f; *tile = 16; break;
        default: return 0;
        }
    }
    return 1;
}

/* MOTHER (Japan): the Japanese for an English Settings string, else the
 * string itself. */
static const char *tr(const char *s) { return lang_tr(s); }

/* The code point at *s (UTF-8), moving *s past it. */
static unsigned utf8_next(const char **s) {
    const unsigned char *p = (const unsigned char *)*s;
    unsigned cp = *p, n = 0;
    if (cp >= 0xf0) { cp &= 0x07; n = 3; }
    else if (cp >= 0xe0) { cp &= 0x0f; n = 2; }
    else if (cp >= 0xc0) { cp &= 0x1f; n = 1; }
    p++;
    while (n-- && (*p & 0xc0) == 0x80) cp = (cp << 6) | (*p++ & 0x3f);
    *s = (const char *)p;
    return cp;
}

/* Characters (8-pixel cells) a string takes on screen (translated). */
static int text_cells(const char *s) {
    return lang_cells(tr(s));
}

/* Rows r0-7 of a tile (a kana's dakuten or handakuten, drawn in the gap
 * above the row as MOTHER's two-row text puts it). */
static void draw_mark(int x, int y, uint8_t code) {
    const uint8_t bank = code < 0xc0 ? 0x7e : 0x7f, tile = code & 0x3f;
    const uint8_t *t = chr_tile(bank, tile);
    int r0 = 0;
    while (r0 < 8 && !(t[r0] | t[r0 + 8])) r0++;
    const uint32_t white = g_nes_rgb[0x30], black = g_nes_rgb[0x0f];
    for (int r = r0; r < 8; r++) {
        const int yy = y + r;
        if (yy < 0 || yy >= g_dst.h) continue;
        for (int c = 0; c < 8; c++) {
            const int xx = x + c, b = 7 - c;
            if (xx < 0 || xx >= g_dst.w) continue;
            g_dst.px[yy * g_dst.w + xx] = ((t[r] >> b) & 1) | ((t[r + 8] >> b) & 1) ? white : black;
        }
    }
}

/* A kana in the game's font: $80-$FF one tile; below $40 two rows from
 * control_codes (B30_0a5c below, B30_0a7c above). */
static void draw_kana(int x, int y, uint8_t code) {
    if (code >= 0x80) { draw_code(x, y, code); return; }
    const uint8_t v = prg8(BANK_control_codes, CPU_control_codes + code);
    if (v >= 0x80) { draw_code(x, y, v); draw_mark(x, y - 8, 0xfe); }
    else if (v >= 0x20) { draw_code(x, y, (uint8_t)(v | 0x80)); draw_mark(x, y - 8, 0xff); }
}

/* Accented letters (translations, gfx/lang.h) in the US font: the
 * letter with the accent drawn by the port above it. Lowercase letters
 * leave their top two rows empty for it (an i loses its dot); a capital
 * moves down a row, its bottom row being empty, for a one-row accent. */
enum { AC_GRAVE, AC_ACUTE, AC_CIRC, AC_TILDE, AC_DIAER, AC_RING, AC_CEDILLA };
static const uint8_t k_accent_lo[6][2] = {
    { 0x20, 0x10 }, { 0x08, 0x10 }, { 0x10, 0x28 }, { 0x14, 0x28 }, { 0x00, 0x28 }, { 0x18, 0x18 },
};
static const uint8_t k_accent_up[6] = { 0x20, 0x08, 0x10, 0x34, 0x28, 0x10 };

/* Latin-1's accented letters: the plain letter and its accent; 0 if
 * cp isn't one. */
static int latin_parts(unsigned cp, char *base, int *accent) {
    static const char k_base[] = "AAAAAA_CEEEEIIII_NOOOOO__UUUUY";
    static const signed char k_acc[] = { 0, 1, 2, 3, 4, 5, -1, AC_CEDILLA, 0, 1, 2, 4, 0, 1, 2, 4, -1, 3, 0, 1, 2, 3, 4, -1, -1, 0, 1, 2, 4, 1 };
    const int lower = cp >= 0xe0 && cp <= 0xfd;
    const unsigned u = lower ? cp - 0x20 : cp;
    if (cp == 0xff) { *base = 'y'; *accent = AC_DIAER; return 1; }
    if (u < 0xc0 || u > 0xdd || k_base[u - 0xc0] == '_' || k_acc[u - 0xc0] < 0) return 0;
    *base = lower ? (char)(k_base[u - 0xc0] - 'A' + 'a') : k_base[u - 0xc0];
    *accent = k_acc[u - 0xc0];
    return 1;
}

static void tile_rows(uint8_t code, uint8_t rows[8]) {
    const uint8_t *t = chr_tile(code < 0xc0 ? 0x7e : 0x7f, code & 0x3f);
    for (int r = 0; r < 8; r++) rows[r] = t[r] | t[r + 8];
}

static void draw_glyph(int x, int y, const uint8_t *rows);

/* 1 if it drew cp (an accented letter, a sharp s, or an inverted ! or ?). */
static int draw_latin(int x, int y, unsigned cp) {
    uint8_t r[8], o[8];
    char base;
    int acc;
    if (cp == 0xdf) { /* sharp s */
        static const uint8_t k_ss[8] = { 0x00, 0x38, 0x44, 0x58, 0x44, 0x44, 0x58, 0x40 };
        draw_glyph(x, y, k_ss);
        return 1;
    }
    if (cp == 0xa1 || cp == 0xbf) { /* inverted ! and ?: the font's, upside down (? mirrored too) */
        tile_rows(cp == 0xa1 ? 0xa1 : 0xa2, o);
        for (int i = 0; i < 8; i++) {
            uint8_t v = o[(8 + 6 - i) % 8];
            if (cp == 0xbf) { uint8_t m = 0; for (int b = 0; b < 8; b++) if (v >> b & 1) m |= (uint8_t)(0x80 >> b); v = (uint8_t)(m >> 1); }
            r[i] = v;
        }
        draw_glyph(x, y, r);
        return 1;
    }
    if (!latin_parts(cp, &base, &acc)) return 0;
    tile_rows(char_code(base), o);
    const int upper = base >= 'A' && base <= 'Z';
    if (acc == AC_CEDILLA) {
        memcpy(r, o, 8);
        r[7] |= 0x10;
    } else if (upper) {
        r[0] = k_accent_up[acc];
        for (int i = 1; i < 8; i++) r[i] = o[i - 1];
    } else {
        memcpy(r, o, 8);
        r[0] = k_accent_lo[acc][0];
        r[1] = k_accent_lo[acc][1];
    }
    draw_glyph(x, y, r);
    return 1;
}

static int jp_char(char ch, uint8_t *bank, uint8_t *tile);

int lang_drawable(unsigned cp) {
    if (cp == '%' || cp == ' ' || cp == '+' || cp == '\'' || cp == '`') return 1;
    if (cp >= 0x80) {
        if (VER_JP) return jp_kana_code(cp) != 0;
        char b;
        int a;
        return cp == 0xdf || cp == 0xa1 || cp == 0xbf || latin_parts(cp, &b, &a);
    }
    if (VER_JP) {
        uint8_t bank, tile;
        return cp == '.' || cp == ':' || jp_char((char)cp, &bank, &tile);
    }
    return char_code((char)cp) != 0xa0;
}

/* As shown (key and button names, the player's mods). */
static void fit_check(int x, int y, const char *s);
static void draw_raw(int x, int y, const char *s) {
    fit_check(x, y, s);
    for (; *s; s++, x += 8) {
        uint8_t bank, tile;
        if ((unsigned char)*s >= 0x80) {
            const unsigned cp = utf8_next(&s);
            s--;
            const uint8_t k = VER_JP ? jp_kana_code(cp) : 0;
            if (k) draw_kana(x, y, k);
            else if (VER_JP || !draw_latin(x, y, cp)) draw_tile(x, y, 0xa0);
            continue;
        }
        if (*s >= 1 && *s <= 4) draw_glyph(x, y, k_glyphs[*s - 1]);
        else if (*s == '+') draw_glyph(x, y, k_glyphs[4]);
        else if (*s >= 5 && *s <= 7) draw_glyph(x, y, k_glyphs[(int)*s]);
        else if (*s == '\'') draw_glyph(x, y, k_glyphs[8]);
        else if (*s == '`') draw_glyph(x, y, k_glyphs[9]);
        else if (*s == '%') draw_glyph(x, y, k_glyphs[12]);
        else if (!VER_JP) draw_tile(x, y, char_code(*s));
        else if (*s == '.') draw_glyph(x, y, k_glyphs[10]);
        else if (*s == ':') draw_glyph(x, y, k_glyphs[11]);
        else if (jp_char(*s, &bank, &tile)) draw_chr(x, y, bank, tile);
        else draw_tile(x, y, 0xa0); /* space, or a sign it lacks */
    }
}

static void draw_text(int x, int y, const char *s) { draw_raw(x, y, tr(s)); }

/* The windows drawn this time (options_draw), for the window flavour. */
static struct { int x, y, w, h; } s_boxes[32];
static int s_box_n;

/* Debug (M1_FITCHECK=1): text that runs past the inside of the window it
 * starts in is reported on stderr, to check every page fits its box. */
static void fit_check(int x, int y, const char *s) {
    static int on = -1;
    if (on < 0) on = getenv("M1_FITCHECK") != NULL;
    if (!on) return;
    int cells = 0;
    for (const char *t = s; *t; ) { utf8_next(&t); cells++; }
    while (cells > 0 && s[strlen(s) - 1] == ' ') cells--; /* (trailing spaces draw nothing) */
    for (int b = 0; b < s_box_n; b++) {
        const int bx = s_boxes[b].x, by = s_boxes[b].y, bw = s_boxes[b].w, bh = s_boxes[b].h;
        if (x < bx || x >= bx + bw || y < by || y >= by + bh) continue;
        if (y > by && (x + cells * 8 > bx + bw - 8 || y + 8 > by + bh - 8))
            fprintf(stderr, "[fit] \"%s\" at %d,%d: %d cells, box %d..%d x %d..%d\n", s, x, y, cells, bx, bx + bw, by, by + bh);
        return;
    }
}

static void draw_window(int x, int y, int w, int h) {
    if (s_box_n < 32) {
        s_boxes[s_box_n].x = x; s_boxes[s_box_n].y = y; s_boxes[s_box_n].w = w * 8; s_boxes[s_box_n].h = h * 8;
        s_box_n++;
    }
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            uint8_t c = 0xa0;
            if (j == 0) c = i == 0 ? 0xdb : i == w - 1 ? 0xdd : 0xdc;
            else if (j == h - 1) c = i == 0 ? 0xfb : i == w - 1 ? 0xfd : 0xfc;
            else if (i == 0) c = 0xde;
            else if (i == w - 1) c = 0xdf;
            draw_tile(x + i * 8, y + j * 8, c);
        }
}

/* The Settings pages share one grid: a window 32 tiles wide, the title
 * in its top border, rows 14 pixels apart from y 16, then two hint lines
 * 12 pixels apart, 10 pixels under the last row. The window is as tall as
 * that (at most the screen) and centred. Labels sit in column 3 after the
 * cursor (column 1), values end at column 29 and hints start in column 2.
 * The pages the game opens (Unequip, How many?) use the same rows. */
static int row_y(int y0, int i) { return y0 + ROW_Y + i * ROW_H; }
static int hint_y(int y0, int h, int line) { return y0 + (h - 2) * 8 - (line ? 0 : 12); }
/* The window height in tiles for `rows` rows and the hint lines. */
static int page_h(int rows) {
    const int h = (32 + ROW_H * rows + 7) / 8 + 2;
    return h > PAGE_H ? PAGE_H : h;
}
/* Where the page was drawn, for taps (options_tap): its window, and its
 * rows (the first shown, how many, the cursor index of the first). */
enum { HIT_WINDOW, HIT_ROWS, HIT_CONTROLS };
static struct { int kind, x0, y0, h, shown, top, n; } s_hit;

static int page_window(int *x0, int *y0, const char *title, int rows) {
    /* The main page has no hints: no room for them. */
    const int h = s_page == PAGE_MAIN ? (16 + ROW_H * rows + 7) / 8 + 1 : page_h(rows);
    *x0 = (g_dst.w - PAGE_W * 8) / 2;
    *y0 = (g_dst.h - h * 8) / 2;
    s_hit.kind = HIT_WINDOW;
    s_hit.x0 = *x0;
    s_hit.y0 = *y0;
    s_hit.h = h;
    draw_window(*x0, *y0, PAGE_W, h);
    draw_text(*x0 + 8, *y0, title);
    return h;
}
static void draw_value(int x0, int y, const char *v) { draw_text(x0 + (PAGE_W - 2) * 8 - text_cells(v) * 8, y, v); }
static void draw_hint(int x0, int y0, int h, const char *t) {
    char l1[96], l2[96];
    if (!t) return;
    const int lines = hint_lines(tr(t), l1, l2);
    draw_raw(x0 + 16, hint_y(y0, h, 0), l1);
    if (lines == 2) draw_raw(x0 + 16, hint_y(y0, h, 1), l2);
}

static void draw_mods_page(void) {
    ModRow r[MAX_MOD_ROWS];
    const int n = mod_rows(r);
    mods_fix_cursor(r, n, 1);
    int x0, y0;
    const int shown = n < MAX_ROWS ? n : MAX_ROWS;
    const int h = page_window(&x0, &y0, "Mods", shown);
    s_hit.kind = HIT_ROWS;
    s_hit.shown = shown;
    s_hit.top = s_mods_top;
    s_hit.n = n;
    for (int i = 0; i < shown; i++) {
        const int at = s_mods_top + i, y = row_y(y0, i);
        const ModRow m = r[at];
        if (at == s_cursor) draw_tile(x0 + 8, y, 0xe0);
        char label[32];
        switch (m.kind) {
        case MR_NONE: draw_text(x0 + LABEL_X, y, "None in the mods folder"); break;
        case MR_BACK: draw_text(x0 + LABEL_X, y, "Back"); break;
        case MR_USER: {
            const UserMod *u = mods_user(m.idx);
            snprintf(label, sizeof(label), "%.22s", u->name);
            draw_raw(x0 + LABEL_X, y, label);
            draw_value(x0, y, u->on ? "On" : "Off");
            break;
        }
        }
    }
    /* Scroll marks when rows are out of view. */
    if (s_mods_top > 0) draw_glyph(x0 + (PAGE_W - 2) * 8, row_y(y0, 0), k_glyphs[5]);
    if (s_mods_top + shown < n) draw_glyph(x0 + (PAGE_W - 2) * 8, row_y(y0, shown - 1), k_glyphs[6]);
    /* Why the highlighted mod was not applied (another copy of MOTHER
     * Restored, a patch for another ROM, ...); else, with more than one
     * mod on, a warning on those: mods are not made to go together; else
     * what its mod.ini says it is. */
    const char *hint = NULL, *desc = NULL;
    int is_on = 1; /* (Back) */
    if (s_cursor >= 0 && s_cursor < n && r[s_cursor].kind == MR_USER) {
        const UserMod *u = mods_user(r[s_cursor].idx);
        /* Mods are applied when the game starts: turned on or off since,
         * it takes a restart. */
        if (u->on != u->started_on) hint = "Restart required";
        else if (u->on && u->problem[0]) hint = u->problem;
        if (u->desc[0]) desc = u->desc;
        is_on = u->on;
    }
    int on = 0;
    for (int i = 0; i < mods_user_count(); i++) on += mods_user(i)->on != 0;
    if (!hint && on > 1 && (is_on || !desc)) hint = "Using more than one mod at once may cause problems";
    if (!hint) hint = desc;
    draw_hint(x0, y0, h, hint);
}

/* Game text (font codes, ended by 0) at most max characters long. */
static void draw_codes(int x, int y, const uint8_t *s, int max) {
    for (int i = 0; i < max && s[i]; i++, x += 8) draw_code(x, y, s[i]);
}

/* For the world map's place names: game text (MOTHER (Japan)'s kana
 * too), ended by 0, white on black. */
void options_draw_game_text(int x, int y, const uint8_t *s, int max) {
    for (int i = 0; i < max && s[i]; i++, x += 8) {
        if (VER_JP) draw_kana(x, y, s[i]);
        else draw_code(x, y, s[i]);
    }
}

/* An item's name: ItemTable +0 points to it, in bank 0 (or WRAM, where
 * MOTHER (Japan) copies its names). */
static void item_name_codes(uint8_t item, uint8_t name[16]) {
    const unsigned p = prg8(BANK_ItemTable, CPU_ItemTable + item * 8u) |
                       (unsigned)prg8(BANK_ItemTable, CPU_ItemTable + item * 8u + 1) << 8;
    memset(name, 0, 16);
    for (int k = 0; k < 15; k++) {
        const unsigned a = p + (unsigned)k;
        name[k] = (a >= 0x6000 && a < 0x8000) ? g_wram[a - 0x6000] : prg8(0, a);
        if (!name[k]) break;
    }
}

static void draw_item_name(int x, int y, uint8_t item) {
    uint8_t name[16];
    item_name_codes(item, name);
    options_draw_game_text(x, y, name, 19);
}

static void draw_quantity_page(void) {
    /* The item, the count between its arrows, the total: three rows. */
    const int w = 28, h = 8;
    const int x0 = (g_dst.w - w * 8) / 2, y0 = (g_dst.h - h * 8) / 2;
    char line[96];
    draw_window(x0, y0, w, h);
    draw_text(x0 + 8, y0, "How many?");
    draw_item_name(x0 + 16, row_y(y0, 0), s_qty_item);
    snprintf(line, sizeof(line), "%u", s_qty_count);
    draw_glyph(x0 + 16, row_y(y0, 1), k_glyphs[6]);  /* less */
    draw_raw(x0 + 32, row_y(y0, 1), line);
    draw_glyph(x0 + 32 + (int)strlen(line) * 8 + 8, row_y(y0, 1), k_glyphs[5]); /* more */
    snprintf(line, sizeof(line), tr("Total %u"), s_qty_unit * s_qty_count);
    draw_raw(x0 + 16, row_y(y0, 2), line);
}

static void draw_unequip_page(void) {
    static const char *const k_slot[4] = { "Weapon", "Coin", "Ring", "Pendant" };
    /* The name, the slots and Back, a blank row, then what taking it off
     * does and A's hint on the two hint lines. */
    const int w = PAGE_W, h = 17;
    const int x0 = (g_dst.w - w * 8) / 2, y0 = (g_dst.h - h * 8) / 2;
    const uint16_t d = (uint16_t)(CPU_party_data - 0x40 + s_unequip_id * 0x40);
    draw_window(x0, y0, w, h);
    draw_text(x0 + 8, y0, "Unequip");
    draw_codes(x0 + 16, row_y(y0, 0), &g_wram[d + 0x38 - 0x6000], 8);
    for (int i = 0; i <= 4; i++) {
        const int y = row_y(y0, i + 1);
        if (i == s_cursor) draw_tile(x0 + 8, y, 0xe0);
        if (i == 4) { draw_text(x0 + LABEL_X, y, "Back"); break; }
        draw_text(x0 + LABEL_X, y, k_slot[i]);
        const uint8_t item = g_wram[d + 0x28 + i - 0x6000];
        if (!item) { draw_text(x0 + LABEL_X + 9 * 8, y, "-"); continue; }
        draw_item_name(x0 + LABEL_X + 9 * 8, y, item);
    }
    /* What taking off the selected item would do, then A's hint (or what
     * the last A did). */
    if (s_cursor < 4 && !s_unequip_note) {
        const uint8_t item = g_wram[d + 0x28 + s_cursor - 0x6000];
        if (item) {
            const unsigned v = prg8(BANK_ItemTable, CPU_ItemTable + item * 8u + 3) & 0x3f;
            char line[96];
            if (s_cursor == 3) {
                snprintf(line, sizeof(line), "%s", tr("Loses its protection"));
            } else {
                const uint16_t at = (uint16_t)(d + (s_cursor == 0 ? 7 : 9) - 0x6000);
                const unsigned now = g_wram[at] | (g_wram[at + 1] << 8);
                snprintf(line, sizeof(line), tr("%s %u to %u"), tr(s_cursor == 0 ? "Offense" : "Defense"), now,
                         now >= v ? now - v : 0);
            }
            draw_raw(x0 + 16, hint_y(y0, h, 0), line);
        }
    }
    draw_text(x0 + 16, hint_y(y0, h, 1), s_unequip_note ? s_unequip_note : "A: Unequip item");
}

/* Short key names that fit a 6-character column and the game's font. */
static void key_text(int sc, char *out, size_t n) {
    static const struct { const char *sdl, *shown; } k_short[] = {
        { "=", "Equals" }, { "[", "LBrack" }, { "]", "RBrack" },
        { "\\", "BkSlsh" }, { ";", "Semi" }, { "'", "Quote" }, { "Return", "Enter" },
        { "Backspace", "BkSpc" }, { "Left Shift", "LShift" }, { "Right Shift", "RShift" },
        { "Left Ctrl", "LCtrl" }, { "Right Ctrl", "RCtrl" }, { "Left Alt", "LAlt" },
        { "Right Alt", "RAlt" }, { "CapsLock", "Caps" }, { "Delete", "Del" },
        { "Insert", "Ins" }, { "PageUp", "PgUp" }, { "PageDown", "PgDn" },
        { "Left GUI", "LWin" }, { "Right GUI", "RWin" },
    };
    if (!sc) { snprintf(out, n, "-"); return; }
    const char *name = SDL_GetScancodeName((SDL_Scancode)sc);
    if (!name || !*name) { snprintf(out, n, "?"); return; }
    for (size_t i = 0; i < sizeof(k_short) / sizeof(k_short[0]); i++)
        if (!strcmp(name, k_short[i].sdl)) { snprintf(out, n, "%s", k_short[i].shown); return; }
    if (!strncmp(name, "Keypad ", 7)) { snprintf(out, n, "KP%.4s", name + 7); return; }
    snprintf(out, n, "%.6s", name);
}

/* The name of what triggers a binding on the device used last (a key, or
 * the button as printed on the gamepad), for prompts. */
static void bind_text(int action, char *out, size_t n) {
    if (input_pad_style() != PADS_KEYBOARD) snprintf(out, n, "%s", input_pad_name(input_bound_pad(action)));
    else key_text(g_config.keys[action][0] ? g_config.keys[action][0] : g_config.keys[action][1], out, n);
}

/* What always opens Settings on the device used last: Esc on a keyboard,
 * or the gamepad button that does it, if any (else it's Select on the title
 * and file select, and the game's Setup command in a game). */
static const char *settings_text(void) {
    if (input_pad_style() == PADS_KEYBOARD) return "Esc";
    const int p = input_bound_pad(BIND_OPTIONS);
    return p == BIND_PAD_NONE ? NULL : input_pad_name(p);
}

/* A switch in the table's gamepad column (start, in tiles): a longer word
 * (a translation's) starts further left, to end where a page's values do. */
static void draw_switch(int x0, int y, int start, const char *v, int selected) {
    const int fit = PAGE_W - 2 - text_cells(v);
    if (fit < start) start = fit;
    draw_text(x0 + start * 8, y, v);
    if (selected) draw_tile(x0 + (start - 1) * 8, y, 0xe0);
}

static void draw_controls_page(void) {
    /* The page grid: the column heads in the top border with the title,
     * an action a row, Reset to defaults and Back side by side, then the
     * two hint lines. A table, so its labels start in column 1. */
    int x0, y0;
    /* Columns (in tiles): label 1, key 12, key 19, gamepad 26 (five
     * characters); the cursor arrow sits just left of the selected cell. */
    static const int k_cell[3] = { 12, 19, 26 };
    static const char *const k_style[] = { "Pad", "Xbox", "PS", "Switch", "Pad" };
    const int shown = (int)CTL_ROWS < (int)MAX_ROWS ? (int)CTL_ROWS : (int)MAX_ROWS;
    const int h = page_window(&x0, &y0, "Controls", shown);
    draw_text(x0 + k_cell[0] * 8, y0, "Keys");
    draw_text(x0 + k_cell[2] * 8, y0, k_style[input_gamepad_style()]); /* "Pad" is translated */
    /* Taller than the page: scroll to keep the cursor's row in view. */
    static int s_ctl_top;
    const int cur = s_cursor < CTL_RESET ? s_cursor : CTL_RESET;
    if (cur < s_ctl_top) s_ctl_top = cur;
    if (cur >= s_ctl_top + shown) s_ctl_top = cur - shown + 1;
    s_hit.kind = HIT_CONTROLS;
    s_hit.shown = shown;
    s_hit.top = s_ctl_top;
    s_hit.n = CTL_ROWS;
    for (int r = 0; r < shown; r++) {
        const int i = s_ctl_top + r, y = row_y(y0, r);
        if (i == CTL_RUMBLE) {
            draw_text(x0 + 8, y, "Rumble");
            draw_switch(x0, y, k_cell[2], g_config.rumble ? "On" : "Off", s_cursor == CTL_RUMBLE);
            continue;
        }
        if (i == CTL_TOUCH) {
            char v[16];
            value_text(OPT_TOUCH, v, sizeof(v));
            draw_text(x0 + 8, y, "Touch controls");
            draw_switch(x0, y, k_cell[2], v, s_cursor == CTL_TOUCH);
            continue;
        }
        if (i == CTL_RESET) {
            draw_text(x0 + 16, y, "Reset to defaults");
            draw_text(x0 + 24 * 8, y, "Back");
            if (s_cursor == CTL_RESET) draw_tile(x0 + 8, y, 0xe0);
            if (s_cursor == CTL_BACK) draw_tile(x0 + 23 * 8, y, 0xe0);
            continue;
        }
        draw_text(x0 + 8, y, k_bind_labels[i]);
        for (int c = 0; c < 3; c++) {
            char v[16];
            if (s_capturing && i == s_cursor && c == s_col) snprintf(v, sizeof(v), "...");
            else if (c < 2) key_text(g_config.keys[i][c], v, sizeof(v));
            else snprintf(v, sizeof(v), "%s", input_pad_name(input_bound_pad(i)));
            draw_raw(x0 + k_cell[c] * 8, y, v);
        }
        if (i == s_cursor) draw_tile(x0 + (k_cell[s_col] - 1) * 8, y, 0xe0);
    }
    if (s_ctl_top > 0) draw_glyph(x0 + (PAGE_W - 2) * 8, row_y(y0, 0), k_glyphs[5]);
    if (s_ctl_top + shown < CTL_ROWS) draw_glyph(x0 + (PAGE_W - 2) * 8, row_y(y0, shown - 1), k_glyphs[6]);
    char hint[96], a[16], sel[16];
    const char *own = s_cursor == CTL_RUMBLE ? hint_text(OPT_RUMBLE) : s_cursor == CTL_TOUCH ? hint_text(OPT_TOUCH) : NULL;
    if (s_capturing && s_col < 2) {
        snprintf(hint, sizeof(hint), "%s", tr("Press a key. Esc: cancel"));
    } else if (s_capturing) {
        snprintf(hint, sizeof(hint), "%s", tr("Press button. Wait: cancel"));
    } else if (own) {
        /* (One that takes both lines leaves no room for the note.) */
        char l1[96], l2[96];
        draw_hint(x0, y0, h, own);
        if (hint_lines(tr(own), l1, l2) == 2) return;
        hint[0] = 0;
    } else if (s_cursor == CTL_RUMBLE || s_cursor == CTL_TOUCH) {
        hint[0] = 0;
    } else {
        bind_text(BIND_A, a, sizeof(a));
        bind_text(BIND_SELECT, sel, sizeof(sel));
        snprintf(hint, sizeof(hint), tr("%s: change  %s: clear"), a, sel);
    }
    draw_raw(x0 + 16, hint_y(y0, h, 0), hint);
    /* No pad open: say so. */
    if (!input_gamepad_count()) snprintf(hint, sizeof(hint), "%s", tr("No gamepad found."));
    else if (settings_text()) snprintf(hint, sizeof(hint), tr("%s always opens settings."), settings_text());
    else hint[0] = 0;
    draw_raw(x0 + 16, hint_y(y0, h, 1), hint);
}

static int options_draw_page(void);

/* Window flavour: a box's black pixels with white (its frame, or text) on
 * all four sides, within the box, take the flavour's colour: the inside
 * of the frame, behind the text; outside the frame's line stays black. */
static void flavour_boxes(void) {
    const uint32_t col = render_flavour_rgb(), black = g_nes_rgb[0x0f], white = g_nes_rgb[0x30];
    if (!col) return;
    for (int b = 0; b < s_box_n; b++) {
        const int bx = s_boxes[b].x, by = s_boxes[b].y, bw = s_boxes[b].w, bh = s_boxes[b].h;
        if (bw <= 0 || bh <= 0 || bw > 1024 || bh > 1024) continue;
        static int top[1024], bot[1024];
        for (int i = 0; i < bw; i++) { top[i] = bh; bot[i] = -1; }
        for (int j = 0; j < bh; j++) {
            const int y = by + j;
            if (y < 0 || y >= g_dst.h) continue;
            for (int i = 0; i < bw; i++) {
                const int x = bx + i;
                if (x < 0 || x >= g_dst.w || g_dst.px[y * g_dst.w + x] != white) continue;
                if (j < top[i]) top[i] = j;
                if (j > bot[i]) bot[i] = j;
            }
        }
        /* The top row's title cells: those with white below the border's
         * line (a letter, not the line's end); the line's rows are those
         * of a plain stretch of the border, the cell before the corner. */
        static unsigned char title_cell[128];
        const int cells = bw / 8;
        int line_last = 7;
        for (int rr = 0; rr < 8; rr++) {
            const int y = by + rr, x = bx + (cells - 2) * 8 + 3;
            if (y >= 0 && y < g_dst.h && x >= 0 && x < g_dst.w && g_dst.px[y * g_dst.w + x] == white) line_last = rr;
        }
        for (int c = 0; c < cells && c < 128; c++) {
            title_cell[c] = 0;
            if (c == 0 || c >= cells - 2) continue;
            for (int rr = line_last + 1; rr < 8 && !title_cell[c]; rr++)
                for (int k = 0; k < 8; k++) {
                    const int y = by + rr, x = bx + c * 8 + k;
                    if (y >= 0 && y < g_dst.h && x >= 0 && x < g_dst.w && g_dst.px[y * g_dst.w + x] == white) { title_cell[c] = 1; break; }
                }
        }
        for (int j = 0; j < bh; j++) {
            const int y = by + j;
            if (y < 0 || y >= g_dst.h) continue;
            uint32_t *row = &g_dst.px[y * g_dst.w];
            int l = -1, r = -1;
            for (int i = 0; i < bw; i++) {
                const int x = bx + i;
                if (x < 0 || x >= g_dst.w || row[x] != white) continue;
                if (l < 0) l = i;
                r = i;
            }
            /* inside the border tiles it is all window; on them, the
             * frame's line must lie between the pixel and the outside */
            for (int i = 0; i < bw; i++) {
                const int x = bx + i;
                if (x < 0 || x >= g_dst.w || row[x] != black) continue;
                const int in_x = (i >= 8 || i > l) && (i < bw - 8 || (r >= 0 && i < r));
                const int in_y = (j >= 8 || j > top[i]) && (j < bh - 8 || j < bot[i]);
                if (j < 8 && i >= 8 && i < bw - 8 && title_cell[i >> 3]) continue; /* a title letter's tile stays black */
                if (in_x && in_y && l >= 0) row[x] = col;
            }
        }
    }
}

/* The second screen's windows (companion.c) take the flavour too. */
void options_ui_flavour_begin(void) { s_box_n = 0; }
void options_ui_flavour_end(void) { flavour_boxes(); s_box_n = 0; }
/* A window drawn another way (the game's, on the second screen), for the flavour. */
void options_ui_flavour_box(int x, int y, int w, int h) {
    if (s_box_n < 32) { s_boxes[s_box_n].x = x; s_boxes[s_box_n].y = y; s_boxes[s_box_n].w = w; s_boxes[s_box_n].h = h; s_box_n++; }
}

int options_draw(void) {
    s_box_n = 0;
    const int drew = options_draw_page();
    if (s_open) flavour_boxes();
    return drew;
}

static int options_draw_page(void) {
    if (!s_open) {
        int drew = 0;
        /* The way in, shown on the file select (not over the title). */
        if (g_main_menu == 2) {
            char hint[96], sel[16];
            bind_text(BIND_SELECT, sel, sizeof(sel));
            if (settings_text()) snprintf(hint, sizeof(hint), tr("%s or %s: Settings"), sel, settings_text());
            else snprintf(hint, sizeof(hint), tr("%s: Settings"), sel);
            draw_raw((g_dst.w - lang_cells(hint) * 8) / 2, 224, hint);
            drew = 1;
        }
        /* The info bar under a menu waiting for a choice: a black strip
         * on the last two tile rows, below the game's windows. */
        char info[128];
        if (info_bar_text(info, sizeof(info))) {
            const int x0 = (g_dst.w - 32 * 8) / 2;
            const uint32_t black = g_nes_rgb[0x0f], white = g_nes_rgb[0x30];
            for (int y = g_dst.h - 16; y < g_dst.h; y++)
                for (int x = x0; x < x0 + 256; x++) g_dst.px[y * g_dst.w + x] = y == g_dst.h - 16 ? white : black;
            draw_raw(x0 + 8, g_dst.h - 12, info);
            drew = 1;
        }
        /* A short note after an autosave, or any save that failed. */
        const uint32_t at = g_autosave_frame, now = REAL_FRAMES();
        const char *note = s_failed_at && now - s_failed_at < 120 ? "Failed" : at && now - at < 120 ? "Saved" : NULL;
        if (note) { draw_text(g_dst.w - 8 * (text_cells(note) + 2), 224, note); drew = 1; }
        return drew;
    }
    if (s_page == PAGE_MODS) { draw_mods_page(); return 1; }
    if (s_page == PAGE_UNEQUIP) { draw_unequip_page(); return 1; }
    if (s_page == PAGE_QUANTITY) { draw_quantity_page(); return 1; }
    if (s_page == PAGE_CONTROLS) { draw_controls_page(); return 1; }
    int items[OPT_COUNT];
    const int n = page_items(s_page, items);
    if (s_cursor >= n) s_cursor = n - 1;
    /* A list longer than the window scrolls with the cursor (Graphics with
     * the CRT filter's rows), with arrows where more rows are. */
    static int s_top, s_top_page = -1;
    if (s_top_page != s_page) { s_top = 0; s_top_page = s_page; }
    if (s_cursor < s_top) s_top = s_cursor;
    if (s_cursor >= s_top + MAX_ROWS) s_top = s_cursor - MAX_ROWS + 1;
    if (s_top > n - MAX_ROWS) s_top = n - MAX_ROWS;
    if (s_top < 0) s_top = 0;
    const int shown = n > MAX_ROWS ? MAX_ROWS : n;
    int x0, y0;
    const int h = page_window(&x0, &y0, k_pages[s_page].title, shown);
    s_hit.kind = HIT_ROWS;
    s_hit.shown = shown;
    s_hit.top = s_top;
    s_hit.n = n;
    for (int i = 0; i < shown; i++) {
        const int at = s_top + i, item = items[at];
        const int y = row_y(y0, i);
        if (at == s_cursor) draw_tile(x0 + 8, y, 0xe0); /* the game's cursor arrow */
        draw_text(x0 + LABEL_X, y, k_labels[item]);
        char v[48];
        value_text(item, v, sizeof(v));
        draw_value(x0, y, v);
    }
    if (s_top > 0) draw_glyph(x0 + (PAGE_W - 2) * 8, row_y(y0, 0), k_glyphs[5]);
    if (s_top + shown < n) draw_glyph(x0 + (PAGE_W - 2) * 8, row_y(y0, shown - 1), k_glyphs[6]);
    draw_hint(x0, y0, h, hint_text(items[s_cursor]));
    /* Save game's result, bottom right, as after an autosave. */
    if (s_save_result && REAL_FRAMES() - s_save_at < 120) {
        const char *note = tr(s_save_result == 1 ? "Saved" : "Failed");
        draw_text(g_dst.w - 8 * (text_cells(note) + 2), 224, note);
    }
    return 1;
}

/* ---------------------------------------------------------------- */
/* For the second screen (options_menu.h)                            */

void options_ui_text(int x, int y, const char *s) { draw_text(x, y, s); }
void options_ui_raw(int x, int y, const char *s) { draw_raw(x, y, s); }
int options_ui_cells(const char *s) { return text_cells(s); }
void options_ui_window(int x, int y, int w, int h) { draw_window(x, y, w, h); }
void options_ui_tile(int x, int y, uint8_t code) { draw_tile(x, y, code); }

void options_ui_melody(int x, int y, int learnt) {
    /* The port's own: a note, or a dot (MOTHER (Japan)'s menu tiles are
     * not in the font draw_tile reads). */
    static const uint8_t k_note[8] = { 0x0c, 0x0e, 0x0b, 0x08, 0x08, 0x38, 0x78, 0x30 };
    static const uint8_t k_dot[8] = { 0, 0, 0, 0x18, 0x18, 0, 0, 0 };
    draw_glyph(x, y, learnt ? k_note : k_dot);
}

void options_ui_item_name(int x, int y, uint8_t item, int max) {
    uint8_t name[16];
    item_name_codes(item, name);
    options_draw_game_text(x, y, name, max); /* (MOTHER's kana with their marks) */
}

/* ---------------------------------------------------------------- */
/* Taps (options_menu.h)                                             */

void options_tap(float fx, float fy) {
    if (!s_open) return;
    const int x = (int)fx, y = (int)fy;
    const int inside = x >= s_hit.x0 && x < s_hit.x0 + PAGE_W * 8 && y >= s_hit.y0 && y < s_hit.y0 + s_hit.h * 8;
    if (!inside) { options_update(PAD_B); return; } /* outside the window: back */
    if (s_hit.kind == HIT_WINDOW) { options_update(PAD_A); return; }
    const int r = (y - row_y(s_hit.y0, 0) + 2) / ROW_H;
    if (y < row_y(s_hit.y0, 0) - 2 || r >= s_hit.shown) return; /* the title, the hints */
    int at = s_hit.top + r;
    if (s_hit.kind == HIT_CONTROLS) {
        /* Reset to defaults and Back share the last row. */
        if (at == CTL_RESET && x >= s_hit.x0 + 23 * 8) at = CTL_BACK;
        s_cursor = at;
        /* A binding row only takes the cursor (A would wait for a key). */
        if (at >= BIND_COUNT) controls_update(PAD_A);
        return;
    }
    if (at >= s_hit.n) return;
    s_cursor = at;
    options_update(PAD_A);
}
