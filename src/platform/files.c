#include "platform/files.h"
#include <SDL3/SDL.h>
#include <string.h>

#define CONFIG_FILE "pollyanna.ini"
#define SAVE_FILE "pollyanna.srm"
/* Earlier builds named them mother1.*: they carry over. */
#define OLD_CONFIG_FILE "mother1.ini"
#define OLD_SAVE_FILE "mother1.srm"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <io.h>
#include <wchar.h>

void console_attach(void) {
    /* (Not when the output goes to a file or a pipe already.) */
    if (_fileno(stderr) >= 0 || _fileno(stdout) >= 0 || !AttachConsole(ATTACH_PARENT_PROCESS)) return;
    if (freopen("CONOUT$", "w", stdout)) setvbuf(stdout, NULL, _IONBF, 0);
    if (freopen("CONOUT$", "w", stderr)) setvbuf(stderr, NULL, _IONBF, 0);
}

wchar_t *path_wide(const char *path) {
    return (wchar_t *)SDL_iconv_string("UTF-16LE", "UTF-8", path, strlen(path) + 1);
}

FILE *fopen_utf8(const char *path, const char *mode) {
    wchar_t *w = path_wide(path);
    if (!w) return fopen(path, mode);
    wchar_t m[8];
    size_t i = 0;
    for (; mode[i] && i < 7; i++) m[i] = (wchar_t)mode[i];
    m[i] = 0;
    FILE *f = _wfopen(w, m);
    SDL_free(w);
    return f;
}
#else
FILE *fopen_utf8(const char *path, const char *mode) { return fopen(path, mode); }
void console_attach(void) {}
#endif

char *load_text_file(const char *path) {
    size_t n = 0;
    char *b = SDL_LoadFile(path, &n);
    if (b && n >= 3 && !memcmp(b, "\xef\xbb\xbf", 3)) memmove(b, b + 3, n - 3 + 1); /* (its end 0 too) */
    const int le = b && n >= 2 && !memcmp(b, "\xff\xfe", 2), be = b && n >= 2 && !memcmp(b, "\xfe\xff", 2);
    if (le || be) {
        char *u = SDL_iconv_string("UTF-8", le ? "UTF-16LE" : "UTF-16BE", b + 2, n - 2);
        SDL_free(b);
        b = u;
    }
    return b;
}

static char s_dir[1024]; /* "" or ending in a separator */
static char s_config[1024 + 32], s_save[1024 + 32];
static int s_ready;

#ifndef SDL_PLATFORM_ANDROID /* (main.c moved to the app's own storage) */
static int has(const char *dir, const char *name) {
    char path[1024 + 32];
    SDL_snprintf(path, sizeof(path), "%s%s", dir, name);
    return SDL_GetPathInfo(path, NULL);
}
static int in_use(const char *dir) {
    return has(dir, CONFIG_FILE) || has(dir, SAVE_FILE) || has(dir, OLD_CONFIG_FILE) || has(dir, OLD_SAVE_FILE);
}

static int can_write(const char *dir) {
    char path[1024 + 32];
    SDL_snprintf(path, sizeof(path), "%spollyanna.tmp", dir);
    FILE *f = fopen_utf8(path, "wb");
    if (!f) return 0;
    fclose(f);
    SDL_RemovePath(path);
    return 1;
}

#endif

static void carry_over(const char *old_name, const char *path) {
    char old[1024 + 32];
    SDL_snprintf(old, sizeof(old), "%s%s", s_dir, old_name);
    if (!SDL_GetPathInfo(path, NULL) && SDL_GetPathInfo(old, NULL)) SDL_RenamePath(old, path);
}

static void find_dir(void) {
    if (s_ready) return;
    s_ready = 1;
#ifndef SDL_PLATFORM_ANDROID
    const char *base = SDL_GetBasePath();
    if (base && strlen(base) < sizeof(s_dir) && (in_use(base) || !in_use("")) && can_write(base)) SDL_strlcpy(s_dir, base, sizeof(s_dir));
#endif
    SDL_snprintf(s_config, sizeof(s_config), "%s" CONFIG_FILE, s_dir);
    SDL_snprintf(s_save, sizeof(s_save), "%s" SAVE_FILE, s_dir);
    carry_over(OLD_CONFIG_FILE, s_config);
    carry_over(OLD_SAVE_FILE, s_save);
}

const char *config_path(void) { find_dir(); return s_config; }
const char *save_path(void) { find_dir(); return s_save; }

void data_file(const char *name, char *out, size_t n) {
    find_dir();
    const int absolute = name[0] == '/' || name[0] == '\\' || (name[0] && name[1] == ':');
    SDL_snprintf(out, n, "%s%s", absolute ? "" : s_dir, name);
}
