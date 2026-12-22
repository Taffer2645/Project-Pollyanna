#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "rom/rom.h"
#include "game/game.h"
#include "gfx/render.h"
#include "gfx/smooth.h"
#include "platform/config.h"
#include "platform/input.h"
#include "game/tap_walk.h"
#include "platform/script.h"
#include "platform/video.h"
#include "platform/second_window.h"
#include "gfx/lang.h"
#include "platform/audio.h"
#include "gfx/options_menu.h"
#include "game/overworld.h"
#include "engine/sched.h"
#include "engine/nmi.h"
#include "mods/mods.h"
#include "mods/moddata.h"
#include "game/visible_enemies.h"

#define CONFIG_FILE "pollyanna.ini"
#define SAVE_FILE "pollyanna.srm"

/* Earlier builds named the ini and save mother1.*: they carry over. */
static void rename_old(const char *old_name, const char *name) {
    FILE *f = fopen(name, "rb");
    if (f) { fclose(f); return; }
    rename(old_name, name);
}
/* NTSC NES frame rate; the game logic is tied to it. */
#define TICK_NS ((Uint64)(1e9 / 60.0988))

#ifdef SDL_PLATFORM_ANDROID
#include <unistd.h>

/* Android has no folder to put the ROM in: the picked ROM is copied into
 * the app's own storage as rom.nes, which the ini then names. */
#define ANDROID_ROM "rom.nes"
#endif

/* No ROM found: the system's file picker opens for the player to choose
 * it (the ini then keeps its path, so this happens once). */
static SDL_AtomicInt s_pick_done;
static char s_pick_path[2048];

static void SDLCALL rom_picked(void *userdata, const char *const *files, int filter) {
    (void)userdata; (void)filter;
    s_pick_path[0] = 0;
    if (files && files[0]) SDL_strlcpy(s_pick_path, files[0], sizeof(s_pick_path));
    SDL_SetAtomicInt(&s_pick_done, 1);
}

/* Returns 1 once a ROM that rom_load accepts is in place, 0 if the player
 * backed out of the picker. */
static int pick_rom(char *err, size_t err_len) {
    static const SDL_DialogFileFilter filters[] = { { "NES ROM", "nes" }, { "All files", "*" } };
#ifdef SDL_PLATFORM_ANDROID
    /* Android's picker has no title: say what it is for first. */
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "Project Pollyanna",
                             "Choose your EarthBound Beginnings (US) or MOTHER (Japan) ROM, a .nes file, "
                             "in the next screen. It is copied into the app, so this is asked only once.", NULL);
#endif
    for (;;) {
        SDL_SetAtomicInt(&s_pick_done, 0);
        const SDL_PropertiesID props = SDL_CreateProperties();
        SDL_SetStringProperty(props, SDL_PROP_FILE_DIALOG_TITLE_STRING, "Choose your EarthBound Beginnings or MOTHER ROM");
#ifndef SDL_PLATFORM_ANDROID
        SDL_SetPointerProperty(props, SDL_PROP_FILE_DIALOG_FILTERS_POINTER, (void *)filters);
        SDL_SetNumberProperty(props, SDL_PROP_FILE_DIALOG_NFILTERS_NUMBER, 2);
        const char *base = SDL_GetBasePath();
        if (base) SDL_SetStringProperty(props, SDL_PROP_FILE_DIALOG_LOCATION_STRING, base);
#endif
        SDL_ShowFileDialogWithProperties(SDL_FILEDIALOG_OPENFILE, rom_picked, NULL, props);
        SDL_DestroyProperties(props);
        while (!SDL_GetAtomicInt(&s_pick_done)) {
            SDL_Event e;
            while (SDL_PollEvent(&e)) {
                if (e.type == SDL_EVENT_QUIT) return 0;
            }
            SDL_Delay(10);
        }
        if (!s_pick_path[0]) return 0;
#ifdef SDL_PLATFORM_ANDROID
        size_t n = 0;
        void *data = SDL_LoadFile(s_pick_path, &n);
        const int ok = data && SDL_SaveFile(ANDROID_ROM, data, n);
        SDL_free(data);
        const char *path = ANDROID_ROM;
        if (!ok) SDL_snprintf(err, err_len, "Could not read that file.");
#else
        const int ok = 1;
        const char *path = s_pick_path;
#endif
        if (ok && rom_load(path, err, err_len)) {
            SDL_strlcpy(g_config.rom_path, path, sizeof(g_config.rom_path));
            config_save(&g_config, CONFIG_FILE);
            return 1;
        }
#ifdef SDL_PLATFORM_ANDROID
        remove(ANDROID_ROM);
#endif
        char msg[800];
        SDL_snprintf(msg, sizeof(msg), "%s\n\nPlease choose an EarthBound Beginnings (US) or MOTHER (Japan) ROM.", err);
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Project Pollyanna", msg, NULL);
    }
}

/* Any .nes file next to the program (or in the folder it was started
 * from) that is a supported ROM, recognised by its contents as rom_load
 * does: the first one found is used and remembered in the ini. */
static int find_rom_nearby(char *err, size_t err_len) {
#ifdef SDL_PLATFORM_ANDROID
    (void)err; (void)err_len;
    return 0; /* the app's storage holds only the ROM it was given */
#else
    const char *dirs[2] = { SDL_GetBasePath(), "." };
    for (int d = 0; d < 2; d++) {
        if (!dirs[d]) continue;
        int n = 0;
        char **files = SDL_GlobDirectory(dirs[d], "*.nes", SDL_GLOB_CASEINSENSITIVE, &n);
        if (!files) continue;
        for (int i = 0; i < n; i++) {
            char path[sizeof(g_config.rom_path)];
            if (d == 0) SDL_snprintf(path, sizeof(path), "%s%s", dirs[d], files[i]);
            else SDL_strlcpy(path, files[i], sizeof(path));
            if (rom_load(path, err, err_len)) {
                SDL_strlcpy(g_config.rom_path, path, sizeof(g_config.rom_path));
                if (!getenv("M1_INI")) config_save(&g_config, CONFIG_FILE);
                SDL_free(files);
                return 1;
            }
        }
        SDL_free(files);
    }
    return 0;
#endif
}

static void usage(void) {
    fprintf(stderr, "usage: ProjectPollyanna [--rom path] [--save file.srm] [--slot 1-3] [--script file] [--headless]\n"
            "       ProjectPollyanna --make-mod edited.nes \"Mod name\" [--ips]\n"
            "       ProjectPollyanna --export-data folder\n"
            "       ProjectPollyanna --export-lang file.txt | --check-lang file.txt\n");
}

int main(int argc, char **argv) {
    const char *rom_arg = NULL, *script_arg = NULL, *save_arg = NULL, *make_mod = NULL, *make_name = NULL, *export_dir = NULL, *export_lang = NULL, *check_lang = NULL;
    int headless = 0, slot = 0, ips = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--rom") && i + 1 < argc) rom_arg = argv[++i];
        else if (!strcmp(argv[i], "--script") && i + 1 < argc) script_arg = argv[++i];
        else if (!strcmp(argv[i], "--headless")) headless = 1;
        else if (!strcmp(argv[i], "--ips")) ips = 1;
        else if (!strcmp(argv[i], "--export-data") && i + 1 < argc) export_dir = argv[++i];
        else if (!strcmp(argv[i], "--export-lang") && i + 1 < argc) export_lang = argv[++i];
        else if (!strcmp(argv[i], "--check-lang") && i + 1 < argc) check_lang = argv[++i];
        else if (!strcmp(argv[i], "--make-mod") && i + 2 < argc) { make_mod = argv[++i]; make_name = argv[++i]; }
        else if (!strcmp(argv[i], "--save") && i + 1 < argc) save_arg = argv[++i];
        else if (!strcmp(argv[i], "--slot") && i + 1 < argc) slot = atoi(argv[++i]);
        else if (argv[i][0] == '-') { usage(); return 2; }
        else rom_arg = argv[i];
    }

#ifdef SDL_PLATFORM_ANDROID
    /* The ini, save and ROM live in the app's private storage. */
    {
        const char *dir = SDL_GetAndroidInternalStoragePath();
        if (dir) chdir(dir);
    }
#endif
    rename_old("mother1.ini", CONFIG_FILE);
    rename_old("mother1.srm", SAVE_FILE);
    config_defaults(&g_config);
    /* Debug: M1_INI=<path> reads the settings from there, and nothing is
     * saved (config_save): playtest sweeps with chosen settings. */
    if (getenv("M1_INI")) config_load(&g_config, getenv("M1_INI"));
    else if (!config_load(&g_config, CONFIG_FILE)) config_save(&g_config, CONFIG_FILE);
    /* --rom is for this run only: the ini keeps its own ROM. */
    char ini_rom[sizeof(g_config.rom_path)];
    memcpy(ini_rom, g_config.rom_path, sizeof(ini_rom));
    if (rom_arg) strncpy(g_config.rom_path, rom_arg, sizeof(g_config.rom_path) - 1);
    nes_palette_apply(g_config.palette);
    /* Debug: M1_ASPECT=0..4 (auto, 4:3, 16:9, 16:10, 21:9) for this run only. */
    const AspectMode saved_aspect = g_config.aspect;
    if (getenv("M1_ASPECT")) g_config.aspect = (AspectMode)atoi(getenv("M1_ASPECT"));

    if (!headless) input_preinit();
    if (!SDL_Init(headless ? 0 : (SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_AUDIO))) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    char err[700];
    int rom_ok = rom_load(g_config.rom_path, err, sizeof(err));
    /* No ROM (or not one the port takes): the player picks it. A ROM given
     * with --rom or dragged on is for this run only, so it is not asked for
     * again here. */
    if (!rom_ok && !rom_arg) {
        /* Not found, or not a supported ROM: look for one in the folder. */
        char err2[700];
        if (find_rom_nearby(err2, sizeof(err2))) rom_ok = 1;
    }
    if (!rom_ok && !headless && !make_mod && !export_dir && !export_lang && !check_lang && !rom_arg) {
        if (!pick_rom(err, sizeof(err))) { SDL_Quit(); return 0; }
        rom_ok = 1;
    }
    if (!rom_ok) {
        fprintf(stderr, "%s\n", err);
        if (!headless) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Project Pollyanna", err, NULL);
        SDL_Quit();
        return 1;
    }
    /* --make-mod: a mod from an edited ROM, against the clean one. */
    if (make_mod) {
        char msg[1200];
        const int ok = mods_make(make_mod, make_name, ips, msg, sizeof(msg));
        fprintf(stderr, "%s\n", msg);
        if (!headless)
            SDL_ShowSimpleMessageBox(ok ? SDL_MESSAGEBOX_INFORMATION : SDL_MESSAGEBOX_ERROR, "Make mod", msg, NULL);
        rom_free();
        SDL_Quit();
        return ok ? 0 : 1;
    }
    {
        const char *m = mods_apply();
        if (m) fprintf(stderr, "[mods] %s\n", m);
        /* Debug: M1_DUMP_ROM=<path> writes the image with the mods in. */
        if (getenv("M1_DUMP_ROM")) SDL_SaveFile(getenv("M1_DUMP_ROM"), g_rom.file, g_rom.file_size);
    }
    lang_init();
    /* --export-lang / --check-lang: a translation of the port's own text
     * (gfx/lang.h); the ROM decides which characters can be drawn. */
    if (export_lang || check_lang) {
        int r;
        if (export_lang) {
            r = lang_export(export_lang);
            fprintf(stderr, r ? "Could not write %s\n" : "Wrote %s: translate the right-hand side of each line (see docs/TRANSLATING.md)\n", export_lang);
        } else {
            r = lang_check(check_lang);
        }
        rom_free();
        SDL_Quit();
        return r;
    }
    /* --export-data: the game's data as readable files, for a mod (with
     * the mods that are on, so one can start from them). */
    if (export_dir) {
        char msg[1200];
        const int ok = moddata_export(export_dir, msg, sizeof(msg));
        fprintf(stderr, "%s\n", msg);
        if (!headless)
            SDL_ShowSimpleMessageBox(ok ? SDL_MESSAGEBOX_INFORMATION : SDL_MESSAGEBOX_ERROR, "Export data", msg, NULL);
        rom_free();
        SDL_Quit();
        return ok ? 0 : 1;
    }
    if (script_arg && !script_load(script_arg)) {
        fprintf(stderr, "Could not read script %s\n", script_arg);
        return 1;
    }
    if (!video_init("Project Pollyanna", headless)) {
        fprintf(stderr, "Video init failed: %s\n", SDL_GetError());
        return 1;
    }
    const int dump_audio = headless && getenv("M1_WAV") && audio_dump_open(getenv("M1_WAV"));
    if (!headless) {
        input_init();
        audio_init();
    }
    /* Saves: the port keeps its own battery file; --save reads another
     * (an emulator or recomp .srm) without writing to it. */
    const char *save_path = save_arg ? save_arg : SAVE_FILE;
    if (!game_load_sram(save_path) && slot > 0)
        fprintf(stderr, "No save file at %s; --slot needs one.\n", save_path);
    game_set_boot_slot(slot);
    game_init();

    int quit = 0, exit_code = 0;
    Uint64 last = SDL_GetTicksNS(), acc = 0;
    while (!quit) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT) quit = 1;
            /* With the second screen open, closing the game's window
             * doesn't end SDL's last window: it ends the game. */
            if (e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && video_window() &&
                e.window.windowID == SDL_GetWindowID(video_window())) quit = 1;
            if (second_window_event(&e)) continue;
            /* Phones close apps in the background without asking: keep
             * the battery file and settings safe whenever it leaves. */
            if (e.type == SDL_EVENT_WILL_ENTER_BACKGROUND || e.type == SDL_EVENT_TERMINATING) {
                if (!headless && !save_arg) game_save_sram(SAVE_FILE);
                config_save(&g_config, CONFIG_FILE);
            }
            input_handle_event(&e);
            video_handle_event(&e);
            audio_handle_event(&e);
        }

        int ticks, ff = 0;
        if (headless) {
            ticks = 1;
        } else {
            const Uint64 now = SDL_GetTicksNS();
            acc += now - last;
            last = now;
            if (acc > TICK_NS * 8) acc = TICK_NS * 8; /* don't spiral after a stall */
            ticks = (int)(acc / TICK_NS);
            acc -= (Uint64)ticks * TICK_NS;
            /* Fast-forward is decided once per real frame: the input read
             * during these ticks can let go of it, and the ticks already
             * counted for it must still hold the music (a tap of the turbo
             * button sped the music up for a moment). */
            ff = (g_input.actions & ACT_FAST_FORWARD) != 0;
            if (ff) ticks *= 4;
        }

        /* Motion smoothing: Smooth records every game frame so the display
         * can draw in-between positions (gfx/smooth.h). */
        g_smooth_capture = !headless && g_config.motion_smooth;
        /* Fast-forward shows the latest frame (alpha 1): only the last of
         * its 4 is drawn, so a slower machine keeps up and the sound does
         * not run dry. */
        const int render_each = script_active() || (g_smooth_capture && !ff);
        for (int t = 0; t < ticks && !quit; t++) {
            uint8_t spad = script_tick(&quit, &exit_code);
            if (headless) spad |= tap_walk_pad(spad); /* (input_update does it otherwise) */
            spad |= input_tap_pad();
            if (headless) {
                uint32_t sact = script_actions();
                g_input.pad_pressed = (uint8_t)(spad & ~g_input.pad);
                g_input.pad = spad;
                g_input.actions_pressed = sact & ~g_input.actions;
                g_input.actions = sact;
                /* A script holding RUN plays as fast-forward does: the
                 * sound runs on one game frame in 4. */
                ff = (g_input.actions & ACT_FAST_FORWARD) != 0;
            } else {
                input_update(spad);
            }
            if (g_input.actions_pressed & ACT_FULLSCREEN) video_toggle_fullscreen();
            if ((g_input.actions_pressed & ACT_TALK) && g_config.talk_button) g_talk_request = REAL_FRAMES() + 1;
            /* The options screen pauses the game: Esc anywhere, or SELECT
             * on the title and file select. */
            if (options_is_open()) {
                options_update(g_input.pad_pressed);
                if (g_input.actions_pressed & ACT_OPTIONS) options_update(PAD_B);
                if (options_take_quit()) { quit = 1; break; }
                if (options_take_title()) sched_request_jump(game_reset);
                /* A page the game opened (Setup, Unequip, How many?) keeps it
                 * running underneath, waiting for the page, so the music
                 * plays on; Esc's Settings pause it. */
                /* Fast-forward still held: the sound runs once a real frame,
                 * as in play (the music was sped up under Settings). */
                g_music_hold = ff && ((headless ? g_game_frames : (unsigned)t) % 4) != 0;
                g_fast_forward = ff;
                g_real_quarters += ff ? 1 : 4;
                if (options_game_runs()) {
                    game_tick();
                } else if (!g_music_hold) {
                    nmi_music_only(); /* paused: only the music and menu sounds */
                }
                if ((!headless || dump_audio) && !g_music_hold) audio_frame();
                g_music_hold = 0;
                if (render_each) game_render();
                continue;
            }
            if ((g_input.actions_pressed & ACT_OPTIONS) || (g_main_menu && (g_input.pad_pressed & PAD_SELECT))) {
                options_open();
                if (render_each) game_render();
                continue;
            }
            /* Fast-forward keeps the sound at normal speed and pitch: of the
             * 4 game frames per real frame, only the first runs the sound
             * driver and makes sound. */
            g_music_hold = ff && ((headless ? g_game_frames : (unsigned)t) % 4) != 0;
            g_fast_forward = ff;
            g_real_quarters += ff ? 1 : 4;
            game_tick();
            if ((!headless || dump_audio) && !g_music_hold) audio_frame();
            g_music_hold = 0;
            /* Visible enemies: an enemy touched the party. The party's step
             * (16 frames of scrolling) must end and the battle be set up
             * before the swirl; those frames run now, unseen and silent, up
             * to its white flash, so it begins at once, as EarthBound's. */
            for (int k = 0; k < 40 && visible_enemies_touch_pending(); k++) {
                g_music_hold = 1;
                game_tick();
                g_music_hold = 0;
            }
            /* Write the battery file as soon as the game saves. */
            /* Debug: M1_HEADLESS_SAVES=1 lets a headless run write it too. */
            if (game_take_sram_written() && (!headless || getenv("M1_HEADLESS_SAVES")) && !save_arg) game_save_sram(SAVE_FILE);
            /* Scripts screenshot exact frames, and smooth motion blends
             * the last two, so both render every tick. */
            if (render_each) game_render();
        }
        if (!headless) {
            if (!render_each) game_render();
            /* Smooth presents once per monitor refresh (VSync paces it):
             * this is how far into the next game frame we are. The display
             * is one game frame behind and moves toward the latest. */
            float alpha = (float)acc / (float)TICK_NS;
            if (g_input.actions & ACT_FAST_FORWARD) alpha = 1.0f;
            /* Debug: M1_SMOOTH_ALPHA=0..1 fixes the blend (comparisons). */
            if (getenv("M1_SMOOTH_ALPHA")) alpha = (float)atof(getenv("M1_SMOOTH_ALPHA"));
            video_present(alpha);
            second_window_frame();
            if (!g_smooth_capture && (!g_config.vsync || ticks == 0)) SDL_Delay(1);
            else if (g_smooth_capture && !g_config.vsync) SDL_DelayPrecise(500000);
        }
    }

    game_shutdown();
    if (!headless && !save_arg) game_save_sram(SAVE_FILE);
    if (getenv("M1_ASPECT")) g_config.aspect = saved_aspect; /* keep the ini as it was */
    if (rom_arg) memcpy(g_config.rom_path, ini_rom, sizeof(ini_rom));
    config_save(&g_config, CONFIG_FILE);
    audio_shutdown();
    audio_dump_close();
    input_shutdown();
    second_window_shutdown();
    video_shutdown();
    rom_free();
    SDL_Quit();
    return exit_code;
}
