#include "mods/mods.h"
#include "mods/scripting.h"
#include "mods/bps.h"
#include "mods/moddata.h"
#include "audio/music_files.h"
#include "platform/config.h"
#include "platform/files.h"
#include "rom/rom.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct ModRange { uint32_t off, len; } ModRange;
#include "mods/restored_features.inc"

#define FEATURE(id, arr) [id] = { arr, sizeof(arr) / sizeof(arr[0]) }
static const struct { const ModRange *r; size_t n; } k_ranges[MOD_COUNT] = {
    FEATURE(MOD_RESTORED_GRAPHICS, k_restored_graphics),
    FEATURE(MOD_RESTORED_FONT, k_restored_font),
    FEATURE(MOD_RESTORED_TRANSLATION, k_restored_translation),
    FEATURE(MOD_RESTORED_EASYRING, k_restored_easyring),
};

static int s_on[MOD_COUNT], s_applied;
static uint8_t *s_patched; /* the whole patched image, kept for feature code */

uint8_t mod_patch_prg(int bank, uint16_t cpu) {
    return s_patched ? s_patched[16 + ((unsigned)bank << 13) + (cpu & 0x1fffu)] : 0;
}

int mod_on(int id) { return id >= 0 && id < MOD_COUNT && s_on[id]; }
int mods_active(void) { return s_applied > 0; }

static uint8_t *read_file(const char *path, size_t *n) {
    FILE *f = fopen_utf8(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    const long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *b = sz > 0 ? malloc((size_t)sz) : NULL;
    if (b && fread(b, 1, (size_t)sz, f) != (size_t)sz) { free(b); b = NULL; }
    fclose(f);
    if (b) *n = (size_t)sz;
    return b;
}

/* Patches built into the exe (assets/mods, generated at build time). */
extern const uint8_t *const g_embedded_patches[];
extern const size_t g_embedded_patch_sizes[];
extern const int g_embedded_patch_count;

static int is_restored(const uint8_t *p, size_t n) { return n > 4 && crc32_buf(p, n - 4) == RESTORED_PATCH_CRC; }

/* The MOTHER Restored v2.0 patch built into the exe (personal builds). */
static const uint8_t *embedded_restored(size_t *n) {
    for (int i = 0; i < g_embedded_patch_count; i++)
        if (is_restored(g_embedded_patches[i], g_embedded_patch_sizes[i])) {
            *n = g_embedded_patch_sizes[i];
            return g_embedded_patches[i];
        }
    return NULL;
}

/* A patch's source CRC covers the 16-byte header, which differs between
 * dumps (iNES, NES 2.0, or the one rom_load gives a headerless dump) while
 * the game data is the same. Tries the image's own header, then the iNES
 * ones; returns 1 with img's header changed to the one that matches. */
static int fit_header(uint8_t *img, size_t n, uint32_t want) {
    if (crc32_buf(img, n) == want) return 1;
    uint8_t keep[16];
    memcpy(keep, img, 16);
    memset(img + 7, 0, 9);
    if (crc32_buf(img, n) == want) return 1;
    for (int f6 = 0x40; f6 <= 0x43; f6++) {
        img[6] = (uint8_t)f6;
        if (crc32_buf(img, n) == want) return 1;
    }
    memcpy(img, keep, 16);
    return 0;
}

static uint32_t bps_source_crc(const uint8_t *patch, size_t n) {
    return n >= 12 ? (uint32_t)patch[n - 12] | (uint32_t)patch[n - 11] << 8 | (uint32_t)patch[n - 10] << 16 |
                     (uint32_t)patch[n - 9] << 24 : 0;
}

/* MOTHER Restored, all of it: the ROM data of each part from the patched
 * image (k_ranges), and the port's code for it switched on. */
static const char *apply_restored(const UserMod *m) {
    size_t psz = 0;
    uint8_t *patch = NULL;
    if (m->patch[0]) {
        patch = read_file(m->patch, &psz);
    } else {
        const uint8_t *e = embedded_restored(&psz);
        if (e && (patch = malloc(psz))) memcpy(patch, e, psz);
    }
    if (!patch) return "Can't read the patch";
    /* Only for the US dump it was made from (not Earthbound Zero (P) (H)).
     * The patch was made for the iNES dump; the payload is the same. */
    uint8_t *src = malloc(g_rom.file_size), *out = NULL;
    if (!src) { free(patch); return "Out of memory"; }
    memcpy(src, g_rom.file, g_rom.file_size);
    if (VER_JP || !fit_header(src, g_rom.file_size, bps_source_crc(patch, psz))) {
        free(src);
        free(patch);
        return "Made for another ROM";
    }
    size_t osz = 0;
    const char *err = bps_apply(src, g_rom.file_size, patch, psz, &out, &osz);
    free(src);
    free(patch);
    if (err || osz != g_rom.file_size) {
        free(out);
        return err ? "Patch didn't apply" : "Changes the ROM's size";
    }
    for (int id = 0; id < MOD_COUNT; id++) {
        for (size_t k = 0; k < k_ranges[id].n; k++) {
            const ModRange r = k_ranges[id].r[k];
            memcpy(g_rom.file + r.off, out + r.off, r.len);
        }
        s_on[id] = 1;
    }
    s_patched = out;
    /* The ring's Defense: the low six bits of item $37's power byte
     * (ItemTable +3; rings are $80 | Defense), ring_defense in the ini
     * (unset: the patch's own). */
    if (g_config.ring_defense >= 0) {
        uint8_t *power = g_rom.file + 0x1810 + 0x37 * 8 + 3;
        *power = (uint8_t)((*power & 0xc0) | (g_config.ring_defense & 0x3f));
    }
    return NULL;
}

/* ---- The player's own mods ------------------------------------------ */

static UserMod s_user[CONFIG_MAX_USER_MODS];
static int s_user_n;

int mods_user_count(void) { return s_user_n; }
const UserMod *mods_user(int i) { return i >= 0 && i < s_user_n ? &s_user[i] : NULL; }

/* The list as the ini keeps it. */
static void save_user_list(void) {
    g_config.user_mod_n = s_user_n;
    for (int i = 0; i < s_user_n; i++) {
        snprintf(g_config.user_mod[i], sizeof(g_config.user_mod[0]), "%.127s", s_user[i].id);
        g_config.user_mod_on[i] = s_user[i].on;
    }
}

void mods_user_toggle(int i) {
    if (i < 0 || i >= s_user_n) return;
    s_user[i].on = !s_user[i].on;
    save_user_list();
}

void mods_user_move_up(int i) {
    if (s_user_n < 2 || i < 0 || i >= s_user_n) return;
    const int j = i == 0 ? s_user_n - 1 : i - 1;
    const UserMod t = s_user[i];
    s_user[i] = s_user[j];
    s_user[j] = t;
    save_user_list();
}

static int has_ext(const char *name, const char *ext) {
    const size_t n = strlen(name), e = strlen(ext);
    return n > e && SDL_strcasecmp(name + n - e, ext) == 0;
}
static int is_patch(const char *name) { return has_ext(name, ".bps") || has_ext(name, ".ips"); }

/* MOTHER Restored's patch, by its CRC: named and described as such. */
static void mark_restored(UserMod *m) {
    if (!has_ext(m->patch, ".bps")) return;
    size_t n = 0;
    uint8_t *p = read_file(m->patch, &n);
    m->restored = p && is_restored(p, n);
    free(p);
    if (!m->restored) return;
    snprintf(m->name, sizeof(m->name), "MOTHER Restored");
    snprintf(m->desc, sizeof(m->desc), "Fan translation, MOTHER look");
}

static char *trim_ws(char *s) {
    while (*s == ' ' || *s == '\t') s++;
    char *e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' || e[-1] == '\n')) *--e = 0;
    return s;
}

/* mod.ini: name, author, description, patch and script (files in the
 * folder). A ; after a space starts a comment. */
static void read_mod_ini(const char *path, UserMod *m, char *patch, size_t patch_len) {
    char *buf = load_text_file(path);
    if (!buf) return;
    for (char *line = buf, *next; line && *line; line = next) {
        next = strchr(line, '\n');
        if (next) *next++ = 0;
        char *eq = strchr(line, '=');
        if (!eq || line[0] == '#' || line[0] == ';' || line[0] == '[') continue;
        *eq = 0;
        for (char *c = eq + 1; *c; c++)
            if (*c == ';' && (c == eq + 1 || c[-1] == ' ' || c[-1] == '\t')) { *c = 0; break; }
        const char *k = trim_ws(line), *v = trim_ws(eq + 1);
        if (!SDL_strcasecmp(k, "name") && *v) snprintf(m->name, sizeof(m->name), "%s", v);
        else if (!SDL_strcasecmp(k, "author")) snprintf(m->author, sizeof(m->author), "%s", v);
        else if (!SDL_strcasecmp(k, "description")) snprintf(m->desc, sizeof(m->desc), "%s", v);
        else if (!SDL_strcasecmp(k, "patch") && *v) snprintf(patch, patch_len, "%s", v);
        else if (!SDL_strcasecmp(k, "script") && *v) snprintf(m->script, sizeof(m->script), "%s", v);
    }
    SDL_free(buf);
}

typedef struct { UserMod *found; int n; } Scan;
typedef struct { char name[256]; } FirstPatch;

static SDL_EnumerationResult SDLCALL first_patch(void *ud, const char *dir, const char *fname) {
    (void)dir;
    FirstPatch *fp = ud;
    if (is_patch(fname) && (!fp->name[0] || strcmp(fname, fp->name) < 0)) snprintf(fp->name, sizeof(fp->name), "%s", fname);
    return SDL_ENUM_CONTINUE;
}

static SDL_EnumerationResult SDLCALL scan_entry(void *ud, const char *dir, const char *fname) {
    Scan *sc = ud;
    if (sc->n >= CONFIG_MAX_USER_MODS) return SDL_ENUM_SUCCESS;
    for (int i = 0; i < sc->n; i++)
        if (!SDL_strcasecmp(sc->found[i].id, fname)) return SDL_ENUM_CONTINUE; /* in both folders */
    char path[1024];
    snprintf(path, sizeof(path), "%s%s", dir, fname);
    SDL_PathInfo info;
    if (!SDL_GetPathInfo(path, &info)) return SDL_ENUM_CONTINUE;
    UserMod m;
    memset(&m, 0, sizeof(m));
    snprintf(m.id, sizeof(m.id), "%s", fname);
    if (info.type == SDL_PATHTYPE_FILE) {
        if (!is_patch(fname)) return SDL_ENUM_CONTINUE;
        snprintf(m.name, sizeof(m.name), "%.*s", (int)(strlen(fname) - 4), fname);
        snprintf(m.patch, sizeof(m.patch), "%s", path);
        mark_restored(&m);
    } else if (info.type == SDL_PATHTYPE_DIRECTORY) {
        char ini[1100], patch[256] = "";
        snprintf(m.name, sizeof(m.name), "%s", fname);
        snprintf(ini, sizeof(ini), "%s/mod.ini", path);
        read_mod_ini(ini, &m, patch, sizeof(patch));
        if (!patch[0]) {
            FirstPatch fp = { "" };
            SDL_EnumerateDirectory(path, first_patch, &fp);
            snprintf(patch, sizeof(patch), "%s", fp.name);
        }
        /* A script: mod.ini's, or main.lua. */
        int no_script = 0;
        char script[2048 + 8];
        const int sn = snprintf(script, sizeof(script), "%s/%s", path, m.script[0] ? m.script : "main.lua");
        SDL_PathInfo si;
        /* (A path too long to keep is taken as no script.) */
        if (sn > 0 && sn < (int)sizeof(m.script) && SDL_GetPathInfo(script, &si) && si.type == SDL_PATHTYPE_FILE)
            memcpy(m.script, script, (size_t)sn + 1);
        else no_script = m.script[0] != 0;
        const int main_lua = !SDL_strcasecmp(m.script, "main.lua");
        if (no_script) {
            m.script[0] = 0;
            /* (Named Main.lua, say, where file names tell case apart.) */
            const int mn = snprintf(script, sizeof(script), "%s/main.lua", path);
            if (main_lua && mn > 0 && mn < (int)sizeof(m.script) && SDL_GetPathInfo(script, &si) && si.type == SDL_PATHTYPE_FILE) {
                memcpy(m.script, script, (size_t)mn + 1);
                no_script = 0;
            }
        }
        m.data = moddata_present(path);
        char music[1100];
        snprintf(music, sizeof(music), "%s/music", path);
        SDL_PathInfo mi;
        m.music = SDL_GetPathInfo(music, &mi) && mi.type == SDL_PATHTYPE_DIRECTORY;
        const int other = patch[0] || m.data || m.music;
        /* (mod.ini may name main.lua in a mod that has none, as the
         * guide's does, when there is something else to it.) */
        m.no_main = no_script && main_lua && other;
        if (no_script && !m.no_main) snprintf(m.problem, sizeof(m.problem), "Can't find the script mod.ini names");
        if (!other && !m.script[0] && !m.problem[0]) return SDL_ENUM_CONTINUE; /* not a mod */
        if (patch[0]) snprintf(m.patch, sizeof(m.patch), "%s/%s", path, patch);
        if (patch[0]) mark_restored(&m);
        snprintf(m.dir, sizeof(m.dir), "%s", path);
    } else {
        return SDL_ENUM_CONTINUE;
    }
    sc->found[sc->n++] = m;
    return SDL_ENUM_CONTINUE;
}

/* The mods folders: next to the program, and the working directory's. */
static void scan_user_mods(void) {
    static UserMod found[CONFIG_MAX_USER_MODS];
    Scan sc = { found, 0 };
    const char *base = SDL_GetBasePath();
    char dir[1024];
    snprintf(dir, sizeof(dir), "%smods", base ? base : "");
    SDL_EnumerateDirectory(dir, scan_entry, &sc);
    SDL_EnumerateDirectory("mods", scan_entry, &sc);
    /* A copy built into the exe is listed too, unless the folder has one;
     * new, it starts on (it was built in to be played). */
    size_t en = 0;
    int listed = 0;
    for (int i = 0; i < sc.n; i++) listed |= found[i].restored;
    if (!listed && embedded_restored(&en) && sc.n < CONFIG_MAX_USER_MODS) {
        UserMod m;
        memset(&m, 0, sizeof(m));
        snprintf(m.id, sizeof(m.id), "MOTHER Restored (built in)");
        snprintf(m.name, sizeof(m.name), "MOTHER Restored");
        snprintf(m.desc, sizeof(m.desc), "Fan translation, MOTHER look");
        m.restored = m.on = 1;
        found[sc.n++] = m;
    }
    /* The ini's order and choices first, then new mods, off. */
    s_user_n = 0;
    int used[CONFIG_MAX_USER_MODS] = { 0 };
    for (int c = 0; c < g_config.user_mod_n; c++)
        for (int i = 0; i < sc.n; i++)
            if (!used[i] && !SDL_strcasecmp(found[i].id, g_config.user_mod[c])) {
                used[i] = 1;
                s_user[s_user_n] = found[i];
                s_user[s_user_n++].on = g_config.user_mod_on[c];
            }
    for (int i = 0; i < sc.n; i++)
        if (!used[i]) s_user[s_user_n++] = found[i];
    save_user_list();
    /* Debug: M1_USER_MOD=<path to a .bps/.ips> applies that patch too, on,
     * for this run only (not listed in the ini): playtest sweeps of a mod
     * without touching the player's mods folder and settings. */
    const char *extra = getenv("M1_USER_MOD");
    if (extra && *extra && s_user_n < CONFIG_MAX_USER_MODS && is_patch(extra)) {
        UserMod m;
        memset(&m, 0, sizeof(m));
        const char *base = extra + strlen(extra);
        while (base > extra && base[-1] != '/' && base[-1] != '\\') base--;
        snprintf(m.id, sizeof(m.id), "%s", base);
        snprintf(m.name, sizeof(m.name), "%.*s", (int)(strlen(base) - 4), base);
        snprintf(m.patch, sizeof(m.patch), "%s", extra);
        mark_restored(&m);
        m.on = 1;
        s_user[s_user_n++] = m;
    }
}

/* One mod's patch: applied to a copy of the clean ROM, and the bytes it
 * changed copied to `to`, and `to2` if given (the header is left alone). */
static const char *apply_patch(const UserMod *m, const uint8_t *clean, uint8_t *to, uint8_t *to2, size_t size) {
    size_t psz = 0;
    uint8_t *patch = read_file(m->patch, &psz);
    if (!patch) return "Can't read the patch";
    uint8_t *base = malloc(size), *out = NULL;
    if (!base) { free(patch); return "Out of memory"; }
    memcpy(base, clean, size);
    const char *err = NULL;
    size_t osz = size;
    if (has_ext(m->patch, ".bps")) {
        if (psz >= 12 && !fit_header(base, size, bps_source_crc(patch, psz))) err = "Made for another ROM";
        else if (bps_apply(base, size, patch, psz, &out, &osz)) err = "Patch didn't apply";
        else if (osz != size) err = "Changes the ROM's size";
    } else {
        out = malloc(size);
        if (!out) err = "Out of memory";
        else {
            memcpy(out, base, size);
            const char *e = ips_apply(out, size, patch, psz);
            if (e) err = !strcmp(e, "patch makes the ROM bigger") ? "Changes the ROM's size" : "Patch didn't apply";
        }
    }
    if (!err)
        for (size_t k = 16; k < size; k++)
            if (out[k] != base[k]) {
                to[k] = out[k];
                if (to2) to2[k] = out[k];
            }
    free(out);
    free(base);
    free(patch);
    return err;
}

/* A mod's patch and data files, all of them or none: a mistake in one
 * leaves the game as it was. (MOTHER Restored's patch is in already.) */
static const char *apply_user(const UserMod *m, const uint8_t *orig, const uint8_t *clean, uint8_t *bare, size_t size) {
    uint8_t *keep = malloc(size * 2);
    if (!keep) return "Out of memory";
    memcpy(keep, g_rom.file, size);
    memcpy(keep + size, bare, size);
    const char *err = m->patch[0] && !m->restored ? apply_patch(m, clean, g_rom.file, bare, size) : NULL;
    if (!err && m->data) err = moddata_apply(m->dir, orig);
    if (err) {
        memcpy(g_rom.file, keep, size);
        memcpy(bare, keep + size, size);
    }
    free(keep);
    return err;
}

/* On, or MOTHER Restored turned on for this run (M1_MODS). */
static int mod_is_on(const UserMod *m, int forced) { return m->on || (m->restored && forced); }

const char *mods_apply(void) {
    static char msg[512];
    scan_user_mods();
    for (int i = 0; i < s_user_n; i++) s_user[i].started_on = s_user[i].on;
    /* Debug: M1_MODS (any 1) turns MOTHER Restored on for this run. */
    const char *force = getenv("M1_MODS");
    const int forced = force && strchr(force, '1');
    /* The ROM before any mod: data files change what differs from it. */
    uint8_t *orig = malloc(g_rom.file_size);
    if (orig) memcpy(orig, g_rom.file, g_rom.file_size);
    /* MOTHER Restored first (one copy): the other mods go over it. */
    for (int i = 0; i < s_user_n; i++) {
        UserMod *m = &s_user[i];
        if (!m->restored || m->problem[0] || !mod_is_on(m, forced)) continue;
        const char *e = s_on[MOD_RESTORED_FIXES] ? "Another copy is on" : apply_restored(m);
        if (e) snprintf(m->problem, sizeof(m->problem), "%s", e);
    }
    uint8_t *clean = malloc(g_rom.file_size);
    if (clean) memcpy(clean, g_rom.file, g_rom.file_size);
    /* For moddata.c: the image as the patches alone leave it so far, and
     * as they all will. */
    uint8_t *bare = malloc(g_rom.file_size), *patched = malloc(g_rom.file_size);
    if (bare) memcpy(bare, g_rom.file, g_rom.file_size);
    if (patched) memcpy(patched, g_rom.file, g_rom.file_size);
    for (int i = 0; i < s_user_n; i++)
        if (s_user[i].on && !s_user[i].problem[0] && !s_user[i].restored && s_user[i].patch[0] && clean && patched)
            apply_patch(&s_user[i], clean, patched, NULL, g_rom.file_size);
    moddata_begin(orig, bare, patched);
    s_applied = s_on[MOD_RESTORED_FIXES] != 0;
    for (int i = 0; i < s_user_n; i++) {
        UserMod *m = &s_user[i];
        if (!mod_is_on(m, forced)) continue;
        if (!m->problem[0] && ((m->patch[0] && !m->restored) || m->data)) {
            const char *e = orig && clean && bare ? apply_user(m, orig, clean, bare, g_rom.file_size) : "Out of memory";
            if (e) snprintf(m->problem, sizeof(m->problem), "%s", e);
        }
        if (m->problem[0]) fprintf(stderr, "[mods] %s: %s\n", m->name, m->problem);
        else s_applied++; /* (its music and script: below) */
        if (m->no_main) fprintf(stderr, "[mods] %s: there is no main.lua, so no script\n", m->name);
    }
    free(clean);
    /* Music files, in load order (a later mod's song wins). */
    music_files_clear();
    for (int i = 0; i < s_user_n; i++)
        if (mod_is_on(&s_user[i], forced) && !s_user[i].problem[0] && s_user[i].music) music_files_scan(s_user[i].dir);
    /* Scripts, once every patch is in (not one of a mod that isn't). */
    for (int i = 0; i < s_user_n; i++)
        if (mod_is_on(&s_user[i], forced) && !s_user[i].problem[0] && s_user[i].script[0]) {
            const char *e = scripting_load(s_user[i].name, s_user[i].dir, s_user[i].script);
            if (e) snprintf(s_user[i].problem, sizeof(s_user[i].problem), "%s", e);
        }
    moddata_end();
    free(patched);
    free(bare);
    free(orig);
    int applied = 0, failed = 0;
    for (int i = 0; i < s_user_n; i++)
        if (mod_is_on(&s_user[i], forced)) *(s_user[i].problem[0] ? &failed : &applied) += 1;
    if (!s_user_n) return NULL;
    snprintf(msg, sizeof(msg), "%d mod(s) found, %d applied, %d failed%s", s_user_n, applied, failed,
             s_on[MOD_RESTORED_FIXES] ? " (MOTHER Restored on)" : "");
    return msg;
}

/* ---- Making a mod --------------------------------------------------- */

int mods_make(const char *edited_rom, const char *name, int ips, char *msg, size_t msg_len) {
    char err[700];
    uint8_t *edited;
    if (!rom_read_image(edited_rom, &edited, err, sizeof(err))) {
        snprintf(msg, msg_len, "%s", err);
        return 0;
    }
    const size_t size = g_rom.file_size;
    memcpy(edited, g_rom.file, 16); /* header differences are not changes */
    if (!memcmp(edited, g_rom.file, size)) {
        free(edited);
        snprintf(msg, msg_len, "%s is the same as the original ROM: nothing to make.", edited_rom);
        return 0;
    }
    /* A folder name: no characters Windows forbids. */
    char folder[128];
    size_t n = 0;
    for (const char *c = name; *c && n < sizeof(folder) - 1; c++)
        folder[n++] = strchr("<>:\"/\\|?*", *c) || (unsigned char)*c < 32 ? '_' : *c;
    folder[n] = 0;
    if (!n) snprintf(folder, sizeof(folder), "My mod");
    uint8_t *patch = NULL;
    size_t psz = 0;
    const char *file = ips ? "patch.ips" : "patch.bps";
    const char *e = (ips ? ips_create : bps_create)(g_rom.file, edited, size, &patch, &psz);
    free(edited);
    if (e) { snprintf(msg, msg_len, "%s", e); return 0; }
    char path[512];
    SDL_CreateDirectory("mods");
    snprintf(path, sizeof(path), "mods/%s", folder);
    SDL_CreateDirectory(path);
    snprintf(path, sizeof(path), "mods/%s/%s", folder, file);
    const int ok = SDL_SaveFile(path, patch, psz);
    free(patch);
    if (!ok) { snprintf(msg, msg_len, "Could not write %s", path); return 0; }
    /* Made again in the other format: the old patch goes, and mod.ini's
     * patch line names the new one (the other details are kept). */
    snprintf(path, sizeof(path), "mods/%s/%s", folder, ips ? "patch.bps" : "patch.ips");
    SDL_RemovePath(path);
    snprintf(path, sizeof(path), "mods/%s/mod.ini", folder);
    char *ini = load_text_file(path);
    FILE *f = NULL;
    if (ini) {
        if ((f = fopen_utf8(path, "w")) != NULL) {
            for (char *line = ini, *next; line && *line; line = next) {
                next = strchr(line, '\n');
                if (next) *next++ = 0;
                const char *k = line;
                while (*k == ' ' || *k == '\t') k++;
                if (!SDL_strncasecmp(k, "patch", 5) && strchr(k, '=')) {
                    char key[16];
                    snprintf(key, sizeof(key), "%.*s", (int)(strchr(k, '=') - k), k);
                    if (!SDL_strcasecmp(trim_ws(key), "patch")) { fprintf(f, "patch = %s\n", file); continue; }
                }
                fprintf(f, "%s\n", line);
            }
            fclose(f);
        }
        SDL_free(ini);
    } else if ((f = fopen_utf8(path, "w")) != NULL) {
        fprintf(f, "# Shown in Settings > Mods.\nname = %s\nauthor = \ndescription = \npatch = %s\n", name, file);
        fclose(f);
    }
    snprintf(msg, msg_len, "Made mods/%s (%s, %u bytes). Fill in mod.ini, then turn it on in Settings > Mods.",
             folder, file, (unsigned)psz);
    return 1;
}
