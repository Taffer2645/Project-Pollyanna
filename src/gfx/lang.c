/* Translations of the port's own text (lang.h). */
#include "gfx/lang.h"
#include "gfx/options_jp.h"
#include "platform/config.h"
#include "platform/files.h"
#include "rom/rom.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MAX_FILES = 32, MAX_ENTRIES = 1024 };

static struct { char code[32]; char name[48]; char path[1100]; } s_file[MAX_FILES];
static int s_files;
static int s_choice; /* 0 Auto, 1 English, 2.. a file */

/* The loaded file's pairs (pointers into s_buf). */
static char *s_buf;
static struct { const char *en, *tr; } s_entry[MAX_ENTRIES];
static int s_entries;

/* "English = translation" lines; `language = Name` names it (the export
 * leaves the name to fill in). Returns the
 * number of pairs; *name gets the language's name, if given. A line
 * that isn't one is reported (line numbers in *bad, at most nbad). */
static int parse(char *buf, char *name, size_t name_n, int *bad, int nbad, int *bad_n) {
    int n = 0, line = 0;
    if (bad_n) *bad_n = 0;
    s_entries = 0;
    for (char *ln = buf, *next; ln && *ln; ln = next) {
        next = strchr(ln, '\n');
        if (next) *next++ = 0;
        line++;
        size_t len = strlen(ln);
        while (len && (ln[len - 1] == '\r' || ln[len - 1] == ' ' || ln[len - 1] == '\t')) ln[--len] = 0;
        while (*ln == ' ' || *ln == '\t') ln++;
        if (!*ln || *ln == '#') continue;
        char *eq = strstr(ln, " = ");
        if (!eq) {
            if (!strcmp(ln, "language =")) continue;
            if (bad && bad_n && *bad_n < nbad) bad[(*bad_n)++] = line;
            continue;
        }
        *eq = 0;
        const char *tr = eq + 3;
        if (!strcmp(ln, "language")) {
            if (name) snprintf(name, name_n, "%s", tr);
            continue;
        }
        if (n < MAX_ENTRIES && *tr) {
            s_entry[n].en = ln;
            s_entry[n].tr = tr;
            n++;
        }
    }
    s_entries = n;
    return n;
}

/* What a text fills in ("%s: change  %s: clear": "ss"), in order. Returns
 * how many, or -1 when it has a % that isn't %s or %u ("%%" shows one). */
static int fill_ins(const char *s, char *out, int max) {
    int n = 0;
    for (; *s; s++) {
        if (*s != '%') continue;
        s++;
        if (*s == '%') continue;
        if ((*s != 's' && *s != 'u') || n + 1 >= max) return -1;
        out[n++] = *s;
    }
    out[n] = 0;
    return n;
}

/* The program fills in an English text with %s or %u in it, so its
 * translation must have the same ones, in the same order, and no other %:
 * anything else would have it read what isn't there. (Without one, a % is
 * only a character.) */
static int fills_alike(const char *en, const char *tr) {
    char a[8], b[8];
    return fill_ins(en, a, sizeof(a)) <= 0 || (fill_ins(tr, b, sizeof(b)) >= 0 && !strcmp(a, b));
}

/* UTF-8 throughout: a file saved in an editor's own ("ANSI") encoding has
 * other bytes for its accents. */
static int is_utf8(const char *s) {
    while (*s)
        if (SDL_StepUTF8(&s, NULL) == SDL_INVALID_UNICODE_CODEPOINT) return 0;
    return 1;
}

static void unload(void) {
    SDL_free(s_buf);
    s_buf = NULL;
    s_entries = 0;
}

static int load(const char *path) {
    unload();
    s_buf = load_text_file(path);
    if (!s_buf) return 0;
    if (!is_utf8(s_buf)) fprintf(stderr, "[lang] %s: not UTF-8 text, so accents are missing (save it as UTF-8)\n", path);
    parse(s_buf, NULL, 0, NULL, 0, NULL);
    /* A line that would go wrong is left in English. */
    int n = 0;
    for (int i = 0; i < s_entries; i++) {
        if (fills_alike(s_entry[i].en, s_entry[i].tr)) s_entry[n++] = s_entry[i];
        else fprintf(stderr, "[lang] %s: \"%s\" stays in English: its translation needs the same %%s or %%u\n", path, s_entry[i].en);
    }
    s_entries = n;
    return 1;
}

typedef struct { const char *dir; } Scan;

static SDL_EnumerationResult SDLCALL scan_file(void *ud, const char *dir, const char *f) {
    (void)ud;
    const size_t len = strlen(f);
    if (len < 5 || SDL_strcasecmp(f + len - 4, ".txt") || s_files >= MAX_FILES) return SDL_ENUM_CONTINUE;
    char code[32];
    snprintf(code, sizeof(code), "%.*s", (int)(len - 4), f);
    for (int i = 0; i < s_files; i++)
        if (!SDL_strcasecmp(s_file[i].code, code)) return SDL_ENUM_CONTINUE; /* next to the program wins */
    snprintf(s_file[s_files].code, sizeof(s_file[s_files].code), "%s", code);
    snprintf(s_file[s_files].path, sizeof(s_file[s_files].path), "%s%s", dir, f);
    /* Its name: the language = line (else the file's name). */
    snprintf(s_file[s_files].name, sizeof(s_file[s_files].name), "%s", code);
    char *buf = load_text_file(s_file[s_files].path);
    if (buf) {
        char name[48] = "";
        parse(buf, name, sizeof(name), NULL, 0, NULL);
        if (name[0]) snprintf(s_file[s_files].name, sizeof(s_file[s_files].name), "%s", name);
        SDL_free(buf);
        s_entries = 0;
    }
    s_files++;
    return SDL_ENUM_CONTINUE;
}

void lang_init(void) {
    s_files = 0;
    const char *base = SDL_GetBasePath();
    char dir[1024];
    snprintf(dir, sizeof(dir), "%slang", base ? base : "");
    SDL_EnumerateDirectory(dir, scan_file, NULL);
    SDL_EnumerateDirectory("lang", scan_file, NULL);
    s_choice = 0;
    if (!SDL_strcasecmp(g_config.language, "en") || !SDL_strcasecmp(g_config.language, "english")) s_choice = 1;
    for (int i = 0; i < s_files; i++)
        if (!SDL_strcasecmp(g_config.language, s_file[i].code)) s_choice = 2 + i;
    if (s_choice >= 2 && !load(s_file[s_choice - 2].path)) s_choice = 0;
}

int lang_choices(void) { return 2 + s_files; }
const char *lang_choice_name(int i) {
    if (i <= 0) return "Auto";
    if (i == 1) return "English";
    return i - 2 < s_files ? s_file[i - 2].name : "?";
}
int lang_choice_current(void) { return s_choice; }

void lang_choose(int i) {
    if (i < 0 || i >= lang_choices()) i = 0;
    s_choice = i;
    unload();
    if (i >= 2 && !load(s_file[i - 2].path)) s_choice = 0;
    snprintf(g_config.language, sizeof(g_config.language), "%s", s_choice == 0 ? "auto" : s_choice == 1 ? "en" : s_file[s_choice - 2].code);
}

const char *lang_text(const char *en) {
    if (s_choice == 1) return NULL;
    if (s_choice >= 2) {
        for (int i = 0; i < s_entries; i++)
            if (!strcmp(s_entry[i].en, en)) return s_entry[i].tr;
        return NULL;
    }
    return VER_JP ? jp_text(en) : NULL;
}

int lang_catalogue_count(void) { return jp_text_count(); }
const char *lang_catalogue(int i) { return jp_text_english(i); }
static int in_catalogue(const char *en) {
    for (int i = 0; i < lang_catalogue_count(); i++)
        if (!strcmp(lang_catalogue(i), en)) return 1;
    return 0;
}

const char *lang_tr(const char *s) {
    const char *t = lang_text(s);
    /* Debug: M1_LANGCHECK=1 prints text shown that isn't in the catalogue
     * (once each), to find what's missing from the table. */
    if (!t && getenv("M1_LANGCHECK") && !in_catalogue(s)) {
        static char seen[64][64];
        static int n;
        int found = 0;
        for (int i = 0; i < n && !found; i++) found = !strcmp(seen[i], s);
        if (!found && n < 64) {
            snprintf(seen[n++], sizeof(seen[0]), "%s", s);
            fprintf(stderr, "[lang] not in the table: \"%s\"\n", s);
        }
    }
    return t ? t : s;
}

/* ------------------------------------------------------------------ */
/* Export and check                                                     */

static void put_line(FILE *f, const char *en, const char *tr) { fprintf(f, "%s = %s\n", en, tr ? tr : en); }

int lang_export(const char *path) {
    FILE *f = fopen_utf8(path, "w");
    if (!f) return 1;
    fprintf(f, "# Project Pollyanna: the port's own text (Settings, its hints, the\n"
               "# second screen) in another language. Put this file in a folder named\n"
               "# lang next to the program, named for the language (say lang/es.txt),\n"
               "# and pick it under Settings > Language.\n#\n"
               "# Each line: the English, \" = \", then its translation. Lines you\n"
               "# delete stay in English. %%s and %%u are filled in by the program\n"
               "# (a key or button name, a number): keep them. Hints wrap onto two\n"
               "# lines; anything else must fit where the English is. Check it with\n"
               "# --check-lang <this file> (docs/TRANSLATING.md).\n#\n"
               "# The game's font has A-Z, a-z, 0-9 and ! ? . , : ; - / ( ) \" ' $ + %%;\n"
               "# the port adds a e i o u with an acute, grave, circumflex or\n"
               "# diaeresis accent, a o n with a tilde, a with a ring, c with a\n"
               "# cedilla, y with a diaeresis, sharp s, and inverted ! and ?.\n"
               "# MOTHER (Japan)'s font has kana and capitals instead.\n\n");
    const int ch = lang_choice_current();
    fprintf(f, "language = %s\n\n", ch >= 2 ? lang_choice_name(ch) : "");
    for (int i = 0; i < lang_catalogue_count(); i++) put_line(f, lang_catalogue(i), lang_text(lang_catalogue(i)));
    fclose(f);
    return 0;
}

static unsigned next_cp(const char **s) {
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

int lang_cells(const char *s) {
    int n = 0;
    while (*s) { next_cp(&s); n++; }
    return n;
}

/* The widest anything but a hint may be: the Settings window's inside. */
enum { LINE_CELLS = 28 };

/* A string's text in the file read last, or the English. */
static const char *entry_text(const char *en) {
    for (int i = 0; i < s_entries; i++)
        if (!strcmp(s_entry[i].en, en)) return s_entry[i].tr;
    return en;
}

int lang_check(const char *path) {
    char *buf = load_text_file(path);
    if (!buf) { fprintf(stderr, "%s: can't read it\n", path); return 1; }
    int bad[16], nbad = 0, problems = 0;
    const int utf8 = is_utf8(buf);
    if (!utf8) { printf("%s: not UTF-8 text (save it as UTF-8)\n", path); problems++; }
    char name[48] = "";
    const int n = parse(buf, name, sizeof(name), bad, 16, &nbad);
    for (int i = 0; i < nbad; i++) { printf("%s line %d: not \"English = translation\"\n", path, bad[i]); problems++; }
    if (!name[0]) { printf("%s: no \"language = <its name>\" line (Settings shows the file's name)\n", path); }
    for (int i = 0; i < n; i++) {
        const char *en = s_entry[i].en, *tr = s_entry[i].tr;
        if (!in_catalogue(en)) { printf("\"%s\": not text the port shows (changed or misspelt?)\n", en); problems++; continue; }
        const int hint = jp_text_is_hint(en);
        const int cells = lang_cells(tr);
        if (hint && !lang_hint_fits(tr))
            { printf("\"%s\": too long: a hint is two lines of 29 characters, ended at a space\n", en); problems++; }
        else if (!hint && cells > LINE_CELLS)
            { printf("\"%s\": %d characters, at most %d fit\n", en, cells, LINE_CELLS); problems++; }
        else if (!hint && cells > lang_cells(en) + 4 && cells > 12)
            printf("\"%s\": %d characters against the English's %d: check it fits on screen\n", en, cells, lang_cells(en));
        if (!fills_alike(en, tr)) { printf("\"%s\": keep its %%s or %%u, as many as the English has and in its order (a percent sign is %%%% there)\n", en); problems++; }
        for (const char *p = tr; utf8 && *p;) {
            const unsigned cp = next_cp(&p);
            if (!lang_drawable(cp)) { printf("\"%s\": can't draw U+%04X in this game's font\n", en, cp); problems++; break; }
        }
    }
    /* The info bar's State line is both, and a number of up to 6 digits
     * for the %u. */
    const int bar = lang_cells(entry_text("Next lv %u")) + 4 + 2 + lang_cells(entry_text("Start: Unequip"));
    if (bar > 31) printf("\"Next lv %%u\" and \"Start: Unequip\" share a line of 31 characters: %d with a long number, so its end can be cut off\n", bar);
    printf("%s: %d translations, %d of %d strings, %d problem%s\n", path, n, n, lang_catalogue_count(), problems, problems == 1 ? "" : "s");
    s_entries = 0;
    SDL_free(buf);
    /* (The loaded language, if any, is read again.) */
    if (s_choice >= 2) load(s_file[s_choice - 2].path);
    return problems ? 1 : 0;
}
