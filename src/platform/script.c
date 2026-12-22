#include "platform/script.h"
#include "platform/input.h"
#include "platform/files.h"
#include "platform/video.h"
#include "platform/second_window.h"
#include "game/tap_walk.h"
#include "gfx/companion.h"
#include "game/game.h"
#include "game/state.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char **s_lines;
static int s_count, s_cap, s_pc, s_wait, s_loaded;
static uint8_t s_pad;
static uint32_t s_act; /* RUN / TALK (input actions) */

int script_load(const char *path) {
    FILE *f = fopen_utf8(path, "r");
    if (!f) return 0;
    char buf[600];
    while (fgets(buf, sizeof(buf), f)) {
        buf[strcspn(buf, "\r\n")] = 0;
        if (!buf[0] || buf[0] == '#') continue;
        if (s_count == s_cap) {
            s_cap = s_cap ? s_cap * 2 : 1024;
            char **p = realloc(s_lines, (size_t)s_cap * sizeof(*p));
            if (!p) break;
            s_lines = p;
        }
        s_lines[s_count] = malloc(strlen(buf) + 1);
        strcpy(s_lines[s_count++], buf);
    }
    fclose(f);
    s_loaded = 1;
    return 1;
}

int script_active(void) { return s_loaded; }

static uint32_t action_bit(const char *b) {
    return !strcmp(b, "RUN") ? ACT_FAST_FORWARD : !strcmp(b, "TALK") ? ACT_TALK : !strcmp(b, "OPTIONS") ? ACT_OPTIONS : 0;
}
uint32_t script_actions(void) { return s_act; }

static uint8_t button_bit(const char *b) {
    static const struct { const char *n; uint8_t bit; } k[] = {
        {"A", PAD_A}, {"B", PAD_B}, {"SELECT", PAD_SELECT}, {"START", PAD_START},
        {"UP", PAD_UP}, {"DOWN", PAD_DOWN}, {"LEFT", PAD_LEFT}, {"RIGHT", PAD_RIGHT},
    };
    for (size_t i = 0; i < sizeof(k) / sizeof(k[0]); i++)
        if (!strcmp(b, k[i].n)) return k[i].bit;
    fprintf(stderr, "[Script] Unknown button %s\n", b);
    return 0;
}

uint8_t script_tick(int *quit, int *exit_code) {
    if (!s_loaded) return 0;
    if (s_wait > 0) { s_wait--; return s_pad; }
    while (s_pc < s_count) {
        char cmd[32] = {0}, a[512] = {0}, b[64] = {0};
        sscanf(s_lines[s_pc++], "%31s %511s %63s", cmd, a, b);
        if (!strcmp(cmd, "WAIT")) { s_wait = atoi(a) - 1; break; }
        else if (!strcmp(cmd, "HOLD") && action_bit(a)) s_act |= action_bit(a);
        else if (!strcmp(cmd, "RELEASE") && action_bit(a)) s_act &= ~action_bit(a);
        else if (!strcmp(cmd, "HOLD")) s_pad |= button_bit(a);
        else if (!strcmp(cmd, "RELEASE")) s_pad &= (uint8_t)~button_bit(a);
        else if (!strcmp(cmd, "SCREENSHOT")) game_request_screenshot(a);
        else if (!strcmp(cmd, "KEY")) {
            /* A key-press event (rebinding tests; the game reads held
             * keys through the pad bits above). */
            SDL_Event e;
            SDL_zero(e);
            e.type = SDL_EVENT_KEY_DOWN;
            e.key.scancode = SDL_GetScancodeFromName(a);
            input_handle_event(&e);
        }
        else if (!strcmp(cmd, "DUMP_RAM")) {
            /* Same output as the recomp runner, for diffing the two. */
            const int start = (int)strtol(a, NULL, 16) & 0x7ff;
            int len = (int)strtol(b, NULL, 16) & 0xff;
            if (!len) len = 0x100;
            printf("[Script] DUMP_RAM $%03X-%03X:", start, start + len - 1);
            for (int i = 0; i < len && start + i < 0x800; i++) {
                if (i % 16 == 0) printf("\n  $%03X:", start + i);
                printf(" %02X", g_ram[start + i]);
            }
            printf("\n");
            fflush(stdout);
        }
        else if (!strcmp(cmd, "DUMP_FULL")) {
            /* Debug: all of RAM ($0000-$07FF) then WRAM ($6000-$7FFF) to a
             * file, for comparing with an emulator run of the same input. */
            FILE *f = fopen(a, "wb");
            if (f) {
                fwrite(g_ram, 1, 0x800, f);
                fwrite(g_wram, 1, 0x2000, f);
                fclose(f);
            }
        }
        /* The second screen (gfx/companion.h), at the test size: SIZE2 w h,
         * SCREENSHOT2 path, TAP2 x y, DRAG2 x0 y0 x1 y1, WHEEL2 x y dy (its
         * pixels). Each draws it first, so its layout is the current one. */
        else if (!strcmp(cmd, "SIZE2")) second_window_test_size(atoi(a), atoi(b));
        else if (!strcmp(cmd, "SCREENSHOT2")) {
            int w, h;
            const uint32_t *px = second_window_test_draw(&w, &h);
            SDL_Surface *sf = px ? SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_ARGB8888, (void *)px, w * 4) : NULL;
            if (!sf || !SDL_SaveBMP(sf, a)) fprintf(stderr, "[Script] SCREENSHOT2 failed: %s\n", a);
            SDL_DestroySurface(sf);
        }
        else if (!strcmp(cmd, "TAP")) {
            /* A tap on the game's picture at x, y (its pixels): tap to walk. */
            float v[2] = { 0 };
            sscanf(s_lines[s_pc - 1], "%*s %f %f", &v[0], &v[1]);
            tap_walk_pointer(TAP_DOWN, v[0], v[1]);
            tap_walk_pointer(TAP_UP, v[0], v[1]);
        }
        else if (!strcmp(cmd, "TAP2") || !strcmp(cmd, "DRAG2") || !strcmp(cmd, "WHEEL2")) {
            float v[4] = { 0 };
            sscanf(s_lines[s_pc - 1], "%*s %f %f %f %f", &v[0], &v[1], &v[2], &v[3]);
            int w, h;
            second_window_test_draw(&w, &h);
            if (!strcmp(cmd, "WHEEL2")) companion_wheel(v[0], v[1], v[2]);
            else {
                companion_pointer(COMPANION_DOWN, v[0], v[1]);
                if (!strcmp(cmd, "DRAG2"))
                    for (int k = 1; k <= 8; k++)
                        companion_pointer(COMPANION_MOVE, v[0] + (v[2] - v[0]) * k / 8, v[1] + (v[3] - v[1]) * k / 8);
                companion_pointer(COMPANION_UP, cmd[0] == 'D' ? v[2] : v[0], cmd[0] == 'D' ? v[3] : v[1]);
            }
        }
        else if (!strcmp(cmd, "EXIT")) { *quit = 1; *exit_code = atoi(a); break; }
        else fprintf(stderr, "[Script] Unknown command %s\n", cmd);
    }
    if (s_pc >= s_count && s_wait <= 0) { *quit = 1; }
    return s_pad;
}
