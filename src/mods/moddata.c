/* Mods as readable files (moddata.h): the game's tables, dialogue,
 * graphics and map as text and PNG, and the same data for scripts. */
#include "mods/moddata.h"
#include "rom/rom.h"
#include "platform/files.h"
#include <SDL3/SDL.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHR_BASE (ROM_HEADER_SIZE + ROM_PRG_SIZE)
/* Where dialogue can be (MSG_pointerList's far addresses: CHR banks
 * $80-$FF of 1KB), and the least run of $FF taken for new text: shorter
 * runs may be tiles. */
#define TEXT_LO 0x20000u
#define TEXT_HI 0x40000u
#define FREE_RUN 256u
#define MAX_TEXT 2048

/* ---- Tables --------------------------------------------------------- */

typedef struct Field {
    const char *name;
    uint8_t off, bytes, shift, bits;
} Field;

/* enemy_struct; hp..unk_param are the packed words of ething1-4. */
static const Field k_enemy[] = {
    { "hp", 3, 2, 0, 10 },        { "pp", 5, 2, 0, 10 },        { "offense", 7, 2, 0, 10 },
    { "defense", 9, 2, 0, 10 },   { "fight", 0xb, 1, 0, 8 },    { "speed", 0xc, 1, 0, 8 },
    { "wisdom", 0xd, 1, 0, 8 },   { "strength", 0xe, 1, 0, 8 }, { "force", 0xf, 1, 0, 8 },
    { "exp", 0x1a, 2, 0, 16 },    { "money", 0x1c, 2, 0, 16 },  { "item", 0x1e, 1, 0, 8 },
    { "status", 1, 1, 0, 8 },     { "flags", 2, 1, 0, 8 },
    { "action1", 0x10, 1, 0, 8 }, { "action2", 0x11, 1, 0, 8 }, { "action3", 0x12, 1, 0, 8 },
    { "action4", 0x13, 1, 0, 8 }, { "action5", 0x14, 1, 0, 8 }, { "action6", 0x15, 1, 0, 8 },
    { "action7", 0x16, 1, 0, 8 }, { "action8", 0x17, 1, 0, 8 },
    { "final_action", 7, 2, 10, 3 }, { "defeat_message", 9, 2, 10, 3 },
    { "palette", 3, 2, 10, 2 },   { "gtile", 3, 2, 12, 4 },     { "gfx", 5, 2, 10, 6 },
    { "altitude", 7, 2, 13, 3 },  { "unk_param", 9, 2, 13, 3 }, { "graphic", 0x1f, 1, 0, 8 },
    { "unk_0", 0, 1, 0, 8 },
};
/* ItemEntry: key, food and users share a byte. */
static const Field k_item[] = {
    { "cost", 6, 2, 0, 16 },          { "users", 2, 1, 0, 6 },          { "data", 3, 1, 0, 8 },
    { "field_action", 4, 1, 0, 8 },   { "battle_action", 5, 1, 0, 8 },  { "key", 2, 1, 7, 1 },
    { "food", 2, 1, 6, 1 },
};
/* A battle group (BATTLES_START, 10 bytes): four enemy/letter pairs,
 * then battlebyte8 (position, encounter) and battlebyte9 (palette,
 * music). */
static const Field k_battle[] = {
    { "enemy1", 0, 1, 0, 8 }, { "letter1", 1, 1, 0, 8 }, { "enemy2", 2, 1, 0, 8 }, { "letter2", 3, 1, 0, 8 },
    { "enemy3", 4, 1, 0, 8 }, { "letter3", 5, 1, 0, 8 }, { "enemy4", 6, 1, 0, 8 }, { "letter4", 7, 1, 0, 8 },
    { "music", 9, 1, 4, 4 },  { "palette", 9, 1, 0, 4 }, { "position", 8, 1, 0, 5 }, { "encounter", 8, 1, 5, 3 },
};
/* psiDef (PSI_Data, 8 bytes): a name, the levels Ninten and Ana learn it
 * past (255: never), its effects and PP cost. */
static const Field k_psi[] = {
    { "cost", 7, 1, 0, 8 },          { "ninten_level", 2, 1, 0, 8 }, { "ana_level", 3, 1, 0, 8 },
    { "field_action", 4, 1, 0, 8 },  { "battle_action", 5, 1, 0, 8 }, { "arg5", 6, 1, 0, 8 },
};
/* CharacterRates (8 bytes): exp (the rate is 256/exp), arg1, ppLevel and
 * the five stats' growth. */
static const Field k_growth[] = {
    { "fight", 3, 1, 0, 8 },  { "speed", 4, 1, 0, 8 },    { "wisdom", 5, 1, 0, 8 }, { "strength", 6, 1, 0, 8 },
    { "force", 7, 1, 0, 8 },  { "exp", 0, 1, 0, 8 },      { "pp_level", 2, 1, 0, 8 }, { "arg1", 1, 1, 0, 8 },
};
/* party_data (starting_characters.asm, ram.asm's party_info, 64 bytes):
 * what each character has when they join. */
static const Field k_char[] = {
    { "max_hp", 3, 2, 0, 16 },  { "max_pp", 5, 2, 0, 16 },  { "hp", 0x14, 2, 0, 16 },   { "pp", 0x16, 2, 0, 16 },
    { "offense", 7, 2, 0, 16 }, { "defense", 9, 2, 0, 16 }, { "fight", 0xb, 1, 0, 8 },  { "speed", 0xc, 1, 0, 8 },
    { "wisdom", 0xd, 1, 0, 8 }, { "strength", 0xe, 1, 0, 8 }, { "force", 0xf, 1, 0, 8 }, { "level", 0x10, 1, 0, 8 },
    { "item1", 0x20, 1, 0, 8 }, { "item2", 0x21, 1, 0, 8 }, { "item3", 0x22, 1, 0, 8 }, { "item4", 0x23, 1, 0, 8 },
    { "item5", 0x24, 1, 0, 8 }, { "item6", 0x25, 1, 0, 8 }, { "item7", 0x26, 1, 0, 8 }, { "item8", 0x27, 1, 0, 8 },
    { "weapon", 0x28, 1, 0, 8 }, { "coin", 0x29, 1, 0, 8 }, { "ring", 0x2a, 1, 0, 8 }, { "pendant", 0x2b, 1, 0, 8 },
};
/* The labels the disassembly gives party_data's and CharacterRates'
 * rows (CharacterRates starts with an unused one). */
static const char *const k_people[] = { "unused", "Ninten", "Ana", "Lloyd", "Teddy", "Pippi", "EVE", "Flying Man" };

typedef struct Table {
    const char *file, *head;   /* enemies.txt, [enemy n] */
    const Field *f;
    int nf, first, name_off;   /* first number; the name pointer's offset, or -1 */
    unsigned stride;
    const char *help;
} Table;
#define FIELDS(a) a, (int)(sizeof(a) / sizeof(a[0]))
static const Table k_tables[MD_TABLES] = {
    [MD_ENEMY] = { "enemies.txt", "enemy", FIELDS(k_enemy), 0, 0x18, 32,
                   "# Enemy stats. hp, pp, offense, defense: 0-1023. fight..force, item (what it\n"
                   "# drops), status, flags, action1-8: 0-255. exp, money: 0-65535. The rest are\n"
                   "# the disassembly's packed fields (enemy_stats.asm).\n" },
    [MD_ITEM] = { "items.txt", "item", FIELDS(k_item), 0, 0, 8,
                  "# Items. users: who can use it, adding up 1 Ninten, 2 Ana, 4 Lloyd, 8 Teddy,\n"
                  "# 16 Pippi, 32 EVE (63 = everyone). data: an equipment item's power. key: 1 =\n"
                  "# can't be dropped or sold. food: 1 = food. cost: 0-65535. The actions are\n"
                  "# the disassembly's (items.asm).\n" },
    [MD_BATTLE] = { "battles.txt", "battle", FIELDS(k_battle), 0, -1, 10,
                    "# Battle groups: which enemies fight together (the numbers in enemies.txt;\n"
                    "# 255 = none) and the letter after each name (0 none, 1 A, 2 B, ...), the\n"
                    "# battle music and backdrop palette. position and encounter are the\n"
                    "# disassembly's (battles.asm). Areas pick groups by these numbers.\n" },
    [MD_PSI] = { "psi.txt", "psi", FIELDS(k_psi), 0, 0, 8,
                 "# PSI. cost: PP. ninten_level, ana_level: the level past which they learn it\n"
                 "# (255 = never). The actions are the disassembly's (psi_data.asm).\n" },
    [MD_GROWTH] = { "growth.txt", "growth", FIELDS(k_growth), 0, -1, 8,
                    "# How the characters grow: fight..force, each stat's growth at a level up;\n"
                    "# exp, how fast they level (the disassembly: the rate is 256/exp, so a\n"
                    "# bigger number needs less EXP). pp_level and arg1 are the disassembly's\n"
                    "# (character_rates.asm).\n" },
    [MD_CHAR] = { "characters.txt", "character", FIELDS(k_char), 1, -1, 64,
                  "# What each character starts with when they join: stats, level, items (the\n"
                  "# numbers in items.txt, 0 = none) and equipment. A game started before the\n"
                  "# mod was turned on keeps its own.\n" },
};

static unsigned table_base(int t) {
    switch (t) {
    case MD_ENEMY: return ROM_STATS_START;
    case MD_ITEM: return ROM_ItemTable;
    case MD_BATTLE: return ROM_BATTLES_START;
    case MD_PSI: return ROM_PSI_Data;
    case MD_GROWTH: return ROM_CharacterRates;
    default: return ROM_party_data;
    }
}
int md_count(int t) {
    switch (t) {
    case MD_ENEMY: return g_enemy_count;
    case MD_ITEM: return g_item_count;
    case MD_BATTLE: return g_battle_count;
    case MD_PSI: return g_psi_count;
    case MD_GROWTH: return 8;
    default: return 7;
    }
}
int md_first(int t) { return k_tables[t].first; }
static int valid_id(int t, int id) { return id >= md_first(t) && id < md_first(t) + md_count(t); }
static unsigned row(int t, int id) { return table_base(t) + (unsigned)(id - md_first(t)) * k_tables[t].stride; }
#define NFIELDS(t) (k_tables[t].nf)
static const Field *fields(int t) { return k_tables[t].f; }
const char *md_table_head(int t) { return k_tables[t].head; }

int md_field_count(int t) { return NFIELDS(t); }
const char *md_field_name(int t, int f) { return f >= 0 && f < NFIELDS(t) ? fields(t)[f].name : NULL; }
int md_field_find(int t, const char *name) {
    for (int f = 0; f < NFIELDS(t); f++)
        if (!SDL_strcasecmp(fields(t)[f].name, name)) return f;
    return -1;
}

static long field_in(const uint8_t *img, int t, int id, int f) {
    const Field *d = &fields(t)[f];
    const unsigned at = row(t, id) + d->off;
    unsigned v = img[at];
    if (d->bytes == 2) v |= (unsigned)img[at + 1] << 8;
    return (long)((v >> d->shift) & ((1u << d->bits) - 1u));
}
long md_get(int t, int id, int f) {
    if (!valid_id(t, id) || f < 0 || f >= NFIELDS(t)) return -1;
    return field_in(g_rom.file, t, id, f);
}
const char *md_set(int t, int id, int f, long v) {
    if (!valid_id(t, id)) return "no such number";
    if (f < 0 || f >= NFIELDS(t)) return "no such field";
    const Field *d = &fields(t)[f];
    const unsigned mask = (1u << d->bits) - 1u;
    if (v < 0 || (unsigned long)v > mask) return "out of range";
    const unsigned at = row(t, id) + d->off;
    unsigned w = g_rom.file[at] | (d->bytes == 2 ? (unsigned)g_rom.file[at + 1] << 8 : 0u);
    w = (w & ~(mask << d->shift)) | ((unsigned)v << d->shift);
    g_rom.file[at] = (uint8_t)w;
    if (d->bytes == 2) g_rom.file[at + 1] = (uint8_t)(w >> 8);
    return NULL;
}

/* ---- Text ----------------------------------------------------------- */

static char s_code_char[256];
static void init_chars(void) {
    if (s_code_char[0xa0]) return;
    for (int a = 0; a < 128; a++)
        if (g_text_code[a]) s_code_char[g_text_code[a]] = (char)a;
}

/* The text ends in a {goto}: the message carries on elsewhere, so it
 * has no stopText or last line break of its own. */
static int ends_with_goto(const char *s) {
    const size_t n = strlen(s);
    const char *b = strrchr(s, '{');
    return n && s[n - 1] == '}' && b && !SDL_strncasecmp(b, "{goto", 5);
}

static void put(char *out, size_t n, size_t *k, const char *s) {
    while (*s && *k + 1 < n) out[(*k)++] = *s++;
    out[*k < n ? *k : n - 1] = 0;
}

/* Game text at `p` (at most `max` bytes) as the files write it: the
 * characters, a line break for newLine, {commands} for the rest. Stops
 * at stopText or after a goto. Returns the bytes read. */
static size_t decode(const uint8_t *p, size_t max, char *out, size_t n) {
    init_chars();
    size_t i = 0, k = 0;
    char t[48];
    out[0] = 0;
    while (i < max) {
        const uint8_t c = p[i];
        const size_t left = max - i;
        if (c == 0) { i++; break; }
        if (c == 1) { put(out, n, &k, "\n"); i++; continue; }
        if (c == 2) { put(out, n, &k, "{wait}"); i++; continue; }
        if (c == 3) { put(out, n, &k, "{pause}"); i++; continue; }
        if (c == 5) { put(out, n, &k, "{nop}"); i++; continue; }
        if (c == 4 && left >= 3) {
            snprintf(t, sizeof(t), "{goto %04X}", p[i + 1] | p[i + 2] << 8);
            put(out, n, &k, t);
            i += 3;
            break;
        }
        if ((c == 0x21 && left >= 3) || (c == 0x23 && left >= 5)) {
            const int len = c == 0x21 ? 3 : 5;
            int named = 0;
            for (int j = 0; j < g_text_cmd_count && !named; j++)
                if (g_text_cmd[j].n == len && !memcmp(g_text_cmd[j].b, p + i, (size_t)len)) {
                    snprintf(t, sizeof(t), "{%s}", g_text_cmd[j].name);
                    named = 1;
                }
            if (!named && c == 0x21) snprintf(t, sizeof(t), "{string %04X}", p[i + 1] | p[i + 2] << 8);
            else if (!named) snprintf(t, sizeof(t), "{number %04X %d %d}", p[i + 1] | p[i + 2] << 8, p[i + 3], p[i + 4]);
            put(out, n, &k, t);
            i += (size_t)len;
            continue;
        }
        if (c == 0x20 && left >= 3) {
            snprintf(t, sizeof(t), "{pos %d %d}", p[i + 1], p[i + 2]);
            put(out, n, &k, t);
            i += 3;
            continue;
        }
        if (c == 0x22 && left >= 3) {
            snprintf(t, sizeof(t), "{repeat %02X %d}", p[i + 1], p[i + 2]);
            put(out, n, &k, t);
            i += 3;
            continue;
        }
        if (s_code_char[c]) {
            t[0] = s_code_char[c];
            t[1] = 0;
        } else {
            snprintf(t, sizeof(t), "{%02X}", c);
        }
        put(out, n, &k, t);
        i++;
    }
    return i;
}

/* The files' text back to game bytes (stopText added unless it ends in
 * a goto). Returns the length, or -1 with err set. */
static int encode(const char *s, uint8_t *out, int max, char *err, size_t errn) {
    int k = 0, ends_goto = 0;
#define EMIT(v) do { if (k >= max) { snprintf(err, errn, "too long"); return -1; } out[k++] = (uint8_t)(v); } while (0)
    for (const char *c = s; *c; c++) {
        ends_goto = 0;
        if (*c == '\r') continue;
        if (*c == '\n') { EMIT(1); continue; }
        if (*c == '{') {
            const char *e = strchr(c, '}');
            if (!e || e - c > 40) { snprintf(err, errn, "a { without its }"); return -1; }
            char tok[48], word[24];
            snprintf(tok, sizeof(tok), "%.*s", (int)(e - c - 1), c + 1);
            unsigned a = 0, b = 0, d = 0;
            word[0] = 0;
            sscanf(tok, "%23s", word);
            int done = 1;
            if (!SDL_strcasecmp(tok, "wait")) EMIT(2);
            else if (!SDL_strcasecmp(tok, "pause")) EMIT(3);
            else if (!SDL_strcasecmp(tok, "nop")) EMIT(5);
            else if (!SDL_strcasecmp(tok, "br")) EMIT(1);
            else if (!SDL_strcasecmp(word, "goto") && sscanf(tok + 4, "%x", &a) == 1) { EMIT(4); EMIT(a); EMIT(a >> 8); ends_goto = 1; }
            else if (!SDL_strcasecmp(word, "pos") && sscanf(tok + 3, "%u %u", &a, &b) == 2) { EMIT(0x20); EMIT(a); EMIT(b); }
            else if (!SDL_strcasecmp(word, "repeat") && sscanf(tok + 6, "%x %u", &a, &b) == 2) { EMIT(0x22); EMIT(a); EMIT(b); }
            else if (!SDL_strcasecmp(word, "string") && sscanf(tok + 6, "%x", &a) == 1) { EMIT(0x21); EMIT(a); EMIT(a >> 8); }
            else if (!SDL_strcasecmp(word, "number") && sscanf(tok + 6, "%x %u %u", &a, &b, &d) == 3) {
                EMIT(0x23); EMIT(a); EMIT(a >> 8); EMIT(b); EMIT(d);
            } else if (strlen(tok) == 2 && isxdigit((unsigned char)tok[0]) && isxdigit((unsigned char)tok[1])) {
                EMIT(strtoul(tok, NULL, 16));
            } else {
                done = 0;
                for (int j = 0; j < g_text_cmd_count && !done; j++)
                    if (!SDL_strcasecmp(g_text_cmd[j].name, tok)) {
                        for (int q = 0; q < g_text_cmd[j].n; q++) EMIT(g_text_cmd[j].b[q]);
                        done = 1;
                    }
            }
            if (!done) { snprintf(err, errn, "unknown {%s}", tok); return -1; }
            c = e;
            continue;
        }
        const unsigned char ch = (unsigned char)*c;
        if (ch >= 128 || !g_text_code[ch]) { snprintf(err, errn, "can't write '%c'", ch >= 32 && ch < 127 ? ch : '?'); return -1; }
        EMIT(g_text_code[ch]);
    }
    if (!ends_goto) EMIT(0);
#undef EMIT
    return k;
}

static unsigned msg_slot(int id) { return ROM_MSG_pointerList + (unsigned)id * 3u; }
/* A message's CHR offset, or -1 when its entry is empty. */
static long msg_at(const uint8_t *img, int id) {
    const uint8_t *e = img + msg_slot(id);
    if (!e[0] && !e[1] && !e[2]) return -1;
    return (long)(TEXT_LO + ((unsigned)(e[2] & 1) << 16) + ((unsigned)e[1] << 8) + e[0]);
}

int md_msg_find(const char *s) {
    char *end;
    const long v = strtol(s, &end, 10);
    if (end != s && !*end) return v >= 0 && v < g_msg_count ? (int)v : -1;
    for (int i = 0; i < g_msg_count; i++)
        if (g_msg_name[i] && !SDL_strcasecmp(g_msg_name[i], s)) return i;
    return -1;
}

/* A message that ends (stopText or a goto) within MAX_TEXT bytes: an
 * entry pointing at empty space ($FF) does not, and is not text. */
static int msg_ends(const uint8_t *img, int id) {
    const long at = msg_at(img, id);
    if (at < 0) return 0;
    for (long i = at; i < (long)TEXT_HI && i < at + MAX_TEXT; i++) {
        const uint8_t c = img[CHR_BASE + i];
        if (c == 0 || c == 4) return 1;
        if (c == 0x20 || c == 0x21 || c == 0x22) i += 2;
        else if (c == 0x23) i += 4;
    }
    return 0;
}

static void text_in(const uint8_t *img, int id, char *out, size_t n) {
    const long at = id >= 0 && id < g_msg_count ? msg_at(img, id) : -1;
    if (at < 0) { if (n) out[0] = 0; return; }
    const size_t max = TEXT_HI - (size_t)at < MAX_TEXT ? TEXT_HI - (size_t)at : MAX_TEXT;
    decode(img + CHR_BASE + at, max, out, n);
}
static void md_text(int id, char *out, size_t n) { text_in(g_rom.file, id, out, n); }

static const uint8_t *s_orig, *s_bare, *s_patched; /* moddata_begin's */

/* Empty: $FF, in the ROM with every patch too (one put on after this mod
 * would write over the text). */
static int empty_at(unsigned i) { return g_rom.chr[i] == 0xff && (!s_patched || s_patched[CHR_BASE + i] == 0xff); }

/* Room for len bytes of new text: the first run of $FF at least
 * FREE_RUN long (and len) in the dialogue's CHR, after its first byte
 * (so text before it keeps its end). -1 when there is none. */
static long find_room(int len) {
    for (unsigned i = TEXT_LO; i < TEXT_HI;) {
        if (!empty_at(i)) { i++; continue; }
        unsigned j = i;
        while (j < TEXT_HI && empty_at(j)) j++;
        /* Text is read 64 bytes at a time: none in the last 64 of CHR. */
        const unsigned end = j == TEXT_HI ? TEXT_HI - 64 : j;
        if (j - i >= FREE_RUN && end > i + 1 && end - (i + 1) >= (unsigned)len) return (long)(i + 1);
        i = j;
    }
    return -1;
}

static const char *set_text(int id, const char *s, char *err, size_t errn) {
    uint8_t b[MAX_TEXT];
    const int n = encode(s, b, (int)sizeof(b), err, errn);
    if (n < 0) return err;
    const long at = find_room(n);
    if (at < 0) return "no room left for new text";
    memcpy(g_rom.file + CHR_BASE + at, b, (size_t)n);
    const unsigned rel = (unsigned)at - TEXT_LO;
    uint8_t *e = g_rom.file + msg_slot(id);
    e[0] = (uint8_t)rel;
    e[1] = (uint8_t)(rel >> 8);
    e[2] = (uint8_t)((e[2] & ~1u) | ((rel >> 16) & 1u));
    return NULL;
}

/* A message as text.txt writes it, to what the game's bytes say: {end} at
 * its end leaves out the last line's break, which is there without it
 * (a goto goes on elsewhere). Room for one more character needed. */
static void as_written(char *s, size_t max) {
    const size_t n = strlen(s);
    if (n >= 5 && !SDL_strcasecmp(s + n - 5, "{end}")) s[n - 5] = 0;
    else if ((!n || s[n - 1] != '\n') && !ends_with_goto(s) && n + 1 < max) { s[n] = '\n'; s[n + 1] = 0; }
}

void md_message(int id, char *out, size_t n) {
    md_text(id, out, n);
    if (msg_at(g_rom.file, id) < 0) return; /* none: "" */
    const size_t k = strlen(out);
    if ((!k || out[k - 1] != '\n') && !ends_with_goto(out) && k + 5 < n) memcpy(out + k, "{end}", 6);
}
const char *md_set_message(int id, const char *s) {
    static char err[96], t[MAX_TEXT * 4];
    if (id < 0 || id >= g_msg_count) return "no such message";
    if (!*s && msg_at(g_rom.file, id) < 0) return NULL; /* none, as md_message has it: still none */
    if (strlen(s) + 2 > sizeof(t)) return "too long";
    memcpy(t, s, strlen(s) + 1);
    as_written(t, sizeof(t));
    return set_text(id, t, err, sizeof(err));
}

/* ---- Names ---------------------------------------------------------- */

/* A name's file offset (in PRG0, $8000-$9FFF) and its room: the bytes
 * up to its stopText in orig. 0 when the pointer is elsewhere. */
static unsigned name_at(const uint8_t *img, int t, int id, int *room) {
    if (k_tables[t].name_off < 0) return 0;
    const unsigned r = row(t, id) + (unsigned)k_tables[t].name_off;
    const unsigned p = img[r] | (unsigned)img[r + 1] << 8;
    if (p < 0x8000 || p >= 0xa000) return 0;
    const unsigned at = ROM_HEADER_SIZE + (p - 0x8000);
    if (room) {
        int k = 0;
        while (k < 32 && img[at + (unsigned)k]) k++;
        *room = k;
    }
    return at;
}
static void name_in(const uint8_t *img, int t, int id, char *out, size_t n) {
    const unsigned at = valid_id(t, id) ? name_at(img, t, id, NULL) : 0;
    if (!at) { if (n) out[0] = 0; return; }
    decode(img + at, 32, out, n);
}
void md_name(int t, int id, char *out, size_t n) { name_in(g_rom.file, t, id, out, n); }

/* A table points at a name that starts in bytes lo to hi of img. */
static int name_starts_in(const uint8_t *img, unsigned lo, unsigned hi) {
    for (int t = 0; t < MD_TABLES; t++)
        for (int k = 0; k < md_count(t); k++) {
            const unsigned at = name_at(img, t, md_first(t) + k, NULL);
            if (at && at >= lo && at <= hi) return 1;
        }
    return 0;
}

/* In place, where the table points now (a patch may have moved it), and
 * no longer than the game or a patch has it there: measured in s_bare, as
 * an earlier mod's shorter name takes no room from a later one. Nor does
 * a patch's, unless it put another name in what it left. */
static const char *set_name(int t, int id, const char *s, char *err, size_t errn) {
    int room = 0, was = 0;
    const unsigned at = valid_id(t, id) ? name_at(s_bare ? s_bare : g_rom.file, t, id, &room) : 0;
    if (!at) return "this one has no name";
    if (s_orig && s_bare && name_at(s_orig, t, id, &was) == at && was > room &&
        !name_starts_in(s_bare, at + 1, at + (unsigned)was)) room = was;
    uint8_t b[64];
    const int n = encode(s, b, (int)sizeof(b), err, errn);
    if (n < 0) return err;
    if (n - 1 > room) { snprintf(err, errn, "at most %d letters", room); return err; }
    memcpy(g_rom.file + at, b, (size_t)n);
    return NULL;
}
const char *md_set_name(int t, int id, const char *s) {
    static char err[96];
    return set_name(t, id, s, err, sizeof(err));
}

/* ---- Graphics ------------------------------------------------------- */

static unsigned tile_at(int bank, int tile) { return CHR_BASE + ((unsigned)(bank & 31) << 13) + ((unsigned)(tile & 511) << 4); }
static void tile_in(const uint8_t *img, int bank, int tile, uint8_t px[64]) {
    const uint8_t *p = img + tile_at(bank, tile);
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x++)
            px[y * 8 + x] = (uint8_t)(((p[y] >> (7 - x)) & 1) | (((p[y + 8] >> (7 - x)) & 1) << 1));
}
void md_tile(int bank, int tile, uint8_t px[64]) { tile_in(g_rom.file, bank, tile, px); }
void md_set_tile(int bank, int tile, const uint8_t px[64]) {
    uint8_t *p = g_rom.file + tile_at(bank, tile);
    for (int y = 0; y < 8; y++) {
        uint8_t lo = 0, hi = 0;
        for (int x = 0; x < 8; x++) {
            lo |= (uint8_t)((px[y * 8 + x] & 1) << (7 - x));
            hi |= (uint8_t)(((px[y * 8 + x] >> 1) & 1) << (7 - x));
        }
        p[y] = lo;
        p[y + 8] = hi;
    }
}

/* The banks the export writes: tiles, not dialogue ($10-$19) or the
 * empty $1C-$1F. */
static int graphics_bank(int b) { return b < 0x10 || b == 0x1a || b == 0x1b; }

/* ---- Map ------------------------------------------------------------ */

/* map.h's layout, as file offsets. Chunk rows 0-31 would be PRG0 (the
 * item table and names), so the grid starts at row 32. */
static unsigned chunk_cell(int cx, int cy) {
    return ROM_HEADER_SIZE + ((unsigned)((cy >> 4) & 0x0e) << 13) + ((unsigned)(cy & 0x1f) << 8) + (unsigned)cx;
}
static unsigned sector_at(int sx, int sy) {
    return ROM_HEADER_SIZE + ((unsigned)(((sy >> 2) & 0x0e) | 1) << 13) + 0x1800u + ((unsigned)(sy & 7) << 8) + (unsigned)sx * 4u;
}
/* Tileset ts (0-31): a chunk's 16 cells, and a metatile's 4 tiles. */
static unsigned ts_base(int ts) { return ROM_HEADER_SIZE + ((unsigned)((ts >> 1) | 1) << 13); }
static unsigned chunk_def(int ts, int sel, int cell) { return ts_base(ts) + (unsigned)(ts & 3) * 0x400u + (unsigned)sel * 16u + (unsigned)cell; }
static unsigned metatile_at(int ts, int mt, int q) { return ts_base(ts) + 0x1000u + (unsigned)(ts & 3) * 0x200u + (unsigned)mt * 4u + (unsigned)q; }
/* A metatile's Map_TileProperties byte (collision; GetMapTileProperty:
 * page (ts >> 1), half (ts & 1)), and map palette id's 16 colours
 * (Map_Palettes, as GetScreenMapData reads them; 32 of them). */
static unsigned tile_prop_at(int ts, int mt) { return ROM_Map_TileProperties + (unsigned)ts * 0x80u + (unsigned)mt; }
static unsigned map_palette_at(int id, int i) { return ROM_Map_Palettes + (unsigned)id * 16u + (unsigned)i; }

int md_chunk(int cx, int cy) {
    if (cx < 0 || cx > 255 || cy < 32 || cy > 255) return -1;
    return g_rom.file[chunk_cell(cx, cy)];
}
const char *md_set_chunk(int cx, int cy, int sel) {
    if (cx < 0 || cx > 255 || cy < 32 || cy > 255) return "outside the map";
    if (sel < 0 || sel > 255) return "out of range";
    g_rom.file[chunk_cell(cx, cy)] = (uint8_t)sel;
    return NULL;
}

/* ---- Files ---------------------------------------------------------- */

static char *trim(char *s) {
    while (*s == ' ' || *s == '\t') s++;
    char *e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' || e[-1] == '\n')) *--e = 0;
    return s;
}

static int exists(const char *dir, const char *name) {
    char path[1300];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    return SDL_GetPathInfo(path, NULL);
}

int moddata_present(const char *dir) {
    for (int t = 0; t < MD_TABLES; t++)
        if (exists(dir, k_tables[t].file)) return 1;
    return exists(dir, "text.txt") || exists(dir, "graphics") || exists(dir, "map");
}

/* The first problem, for Settings; each one goes to stderr. */
static char s_problem[128];
static int s_problems;
static void problem(const char *file, int line, const char *what) {
    char at[200];
    if (line) snprintf(at, sizeof(at), "%s line %d", file, line);
    else snprintf(at, sizeof(at), "%s", file);
    fprintf(stderr, "[mods] %s: %s\n", at, what);
    if (!s_problems++) snprintf(s_problem, sizeof(s_problem), "%.60s: %.60s", at, what);
}

/* A data file, or NULL when the mod has none (one that is there but can't
 * be read is a problem). */
static char *load_text(const char *dir, const char *name) {
    char path[1300];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    char *b = load_text_file(path);
    if (!b && exists(dir, name)) problem(name, 0, "can't read it");
    return b;
}

/* A value: a whole number, in decimal or as 0x and hex. */
static long number(const char *v, int *ok) {
    char *end;
    const char *d = v + (*v == '-' || *v == '+');
    const long n = strtol(v, &end, d[0] == '0' && (d[1] == 'x' || d[1] == 'X') ? 16 : 10);
    *ok = end != v && !*trim(end);
    return n;
}

static void apply_table(const char *dir, int t) {
    const char *file = k_tables[t].file, *what = k_tables[t].head;
    char *buf = load_text(dir, file);
    if (!buf) return;
    int id = -1, line = 0, headed = 0;
    char err[96];
    for (char *ln = buf, *next; ln && *ln; ln = next) {
        next = strchr(ln, '\n');
        if (next) *next++ = 0;
        line++;
        char *s = trim(ln);
        if (!*s || *s == '#' || *s == ';') continue;
        if (*s != '[' && !headed++) problem(file, line, "no [heading] above it");
        if (*s == '[') {
            headed = 1;
            char kind[16];
            unsigned n = 0;
            id = sscanf(s, "[%15s %u", kind, &n) == 2 && !SDL_strcasecmp(kind, what) && valid_id(t, (int)n) ? (int)n : -1;
            if (id < 0) problem(file, line, "not a known heading");
            continue;
        }
        char *eq = strchr(s, '=');
        if (!eq || id < 0) {
            if (id >= 0) problem(file, line, "expected name = value");
            continue;
        }
        *eq = 0;
        const char *k = trim(s), *v = trim(eq + 1);
        if (!SDL_strcasecmp(k, "name") && k_tables[t].name_off >= 0) {
            char was[64];
            name_in(s_orig, t, id, was, sizeof(was));
            if (strcmp(was, v)) {
                const char *e = set_name(t, id, v, err, sizeof(err));
                if (e) problem(file, line, e);
            }
            continue;
        }
        const int f = md_field_find(t, k);
        int ok = 0;
        const long n = number(v, &ok);
        if (f < 0) problem(file, line, "unknown field");
        else if (!ok) problem(file, line, "not a number");
        else if (n != field_in(s_orig, t, id, f)) {
            const char *e = md_set(t, id, f, n);
            if (e) problem(file, line, e);
        }
    }
    SDL_free(buf);
}

/* A comment in text.txt. In a message # is a character of the game's, so
 * only one alone, before a space, or in a rule (####) is one. */
static int text_comment(const char *s) { return s[0] == '#' && (!s[1] || s[1] == ' ' || s[1] == '\t' || !strncmp(s, "####", 4)); }

/* text.txt: [number name] headings, each followed by its text. A
 * message is its lines with a line break after each (newLine), ending
 * with stopText; {end} at the very end leaves out the last break. A
 * heading with a # before it is a message left out, with the lines like
 * it under it. */
static void apply_text(const char *dir) {
    char *buf = load_text(dir, "text.txt");
    if (!buf) return;
    static char body[MAX_TEXT * 4], was[MAX_TEXT * 4];
    int id = -1, line = 0, start = 0, headed = 0, cut = 0, left_out = 0;
    size_t k = 0;
    char err[96];
    for (char *ln = buf, *next;; ln = next) {
        const int at_end = !ln || !*ln;
        char *s = NULL;
        if (!at_end) {
            next = strchr(ln, '\n');
            if (next) *next++ = 0;
            line++;
            s = ln;
            const size_t n = strlen(s);
            if (n && s[n - 1] == '\r') s[n - 1] = 0;
        }
        if (at_end || (s[0] == '[' && strchr(s, ']'))) {
            if (id >= 0 && cut) problem("text.txt", start, "too long");
            else if (id >= 0) {
                /* Trailing blank lines are the gap before the next one. */
                while (k && body[k - 1] == '\n') k--;
                body[k] = 0;
                as_written(body, sizeof(body));
                text_in(s_orig, id, was, sizeof(was));
                /* Debug: M1_MODDATA_FORCE writes every message (a test of
                 * the file's reading). */
                if (strcmp(was, body) || getenv("M1_MODDATA_FORCE")) {
                    const char *e = set_text(id, body, err, sizeof(err));
                    if (e) problem("text.txt", start, e);
                }
            }
            if (at_end) break;
            char head[160];
            snprintf(head, sizeof(head), "%.*s", (int)(strchr(s, ']') - s - 1), s + 1);
            char *h = trim(head), *sp = strchr(h, ' ');
            if (sp) *sp = 0; /* "number name": the number decides */
            id = md_msg_find(h);
            if (id < 0) problem("text.txt", line, "no such message");
            start = line;
            k = 0;
            cut = left_out = 0;
            headed = 1;
            continue;
        }
        if (!headed) {
            if (s[0] != '#' && s[strspn(s, " \t")]) { problem("text.txt", line, "no [heading] above it"); headed = 1; }
            continue;
        }
        if (s[0] == '#' && s[1] == '[') left_out = 1;
        if (id < 0 || text_comment(s) || (left_out && s[0] == '#')) continue;
        const size_t n = strlen(s);
        if (left_out == 1 && s[strspn(s, " \t")]) {
            fprintf(stderr, "[mods] text.txt line %d: under a heading left out with #, but it has none: it goes to the message above\n", line);
            left_out = 2; /* (said once) */
        }
        if (k + n + 2 < sizeof(body)) {
            memcpy(body + k, s, n);
            k += n;
            body[k++] = '\n';
        } else {
            cut = 1;
        }
    }
    SDL_free(buf);
}

/* A PNG's pixel as 0-3: four greys from black to white, by brightness
 * (transparent is 0). */
static uint8_t shade(const SDL_Surface *s, int x, int y) {
    const uint32_t p = ((const uint32_t *)((const uint8_t *)s->pixels + y * s->pitch))[x];
    const unsigned a = p >> 24, r = (p >> 16) & 255, g = (p >> 8) & 255, b = p & 255;
    if (a < 128) return 0;
    const unsigned l = (r * 3 + g * 6 + b) / 10;
    return (uint8_t)((l + 42) / 85 > 3 ? 3 : (l + 42) / 85);
}

static void apply_graphics(const char *dir) {
    char path[1400];
    for (int b = 0; b < 32; b++) {
        snprintf(path, sizeof(path), "%s/graphics/chr_%02X.png", dir, b);
        SDL_PathInfo info;
        if (!SDL_GetPathInfo(path, &info)) continue;
        char name[32];
        snprintf(name, sizeof(name), "graphics/chr_%02X.png", b);
        SDL_Surface *png = SDL_LoadPNG(path);
        SDL_Surface *s = png ? SDL_ConvertSurface(png, SDL_PIXELFORMAT_ARGB8888) : NULL;
        SDL_DestroySurface(png);
        if (!s || s->w != 128 || s->h != 256) {
            problem(name, 0, s ? "must be 128 x 256 pixels" : "can't read it");
            SDL_DestroySurface(s);
            continue;
        }
        for (int t = 0; t < 512; t++) {
            uint8_t px[64], was[64];
            for (int y = 0; y < 8; y++)
                for (int x = 0; x < 8; x++) px[y * 8 + x] = shade(s, (t & 15) * 8 + x, (t >> 4) * 8 + y);
            tile_in(s_orig, b, t, was);
            if (memcmp(px, was, sizeof(px))) md_set_tile(b, t, px);
        }
        SDL_DestroySurface(s);
    }
}

/* Hex bytes from s into out (at most max); returns how many. */
static int hex_list(const char *s, unsigned *out, int max, const char *sep) {
    int n = 0;
    while (*s && n < max) {
        while (*s && (strchr(sep, *s) || *s == ' ' || *s == '\t')) s++;
        if (!*s) break;
        char *end;
        const unsigned long v = strtoul(s, &end, 16);
        if (end == s) return -1;
        out[n++] = (unsigned)v;
        s = end;
    }
    return n;
}

/* Writes the bits `mask` of a map byte when they differ from orig. */
static void map_bits(unsigned at, unsigned v, unsigned mask) {
    if (((s_orig[at] ^ v) & mask) == 0) return;
    g_rom.file[at] = (uint8_t)((g_rom.file[at] & ~mask) | (v & mask));
}

static void apply_map(const char *dir) {
    char *buf = load_text(dir, "map/chunks.txt");
    int line = 0;
    unsigned v[256 * 4];
    if (buf) {
        for (char *ln = buf, *next; ln && *ln; ln = next) {
            next = strchr(ln, '\n');
            if (next) *next++ = 0;
            line++;
            char *s = trim(ln), *colon = strchr(s, ':');
            if (!*s || *s == '#') continue;
            const int cy = atoi(s);
            if (!colon || cy < 32 || cy > 255 || hex_list(colon + 1, v, 256, "") != 256) { problem("map/chunks.txt", line, "expected a row (32-255): 256 chunks"); continue; }
            for (int cx = 0; cx < 256; cx++) {
                if (v[cx] > 255) { problem("map/chunks.txt", line, "out of range"); break; }
                map_bits(chunk_cell(cx, cy), v[cx], 0xff);
            }
        }
        SDL_free(buf);
    }
    if ((buf = load_text(dir, "map/sectors.txt")) != NULL) {
        line = 0;
        for (char *ln = buf, *next; ln && *ln; ln = next) {
            next = strchr(ln, '\n');
            if (next) *next++ = 0;
            line++;
            char *s = trim(ln), *colon = strchr(s, ':');
            if (!*s || *s == '#') continue;
            const int sy = atoi(s);
            if (!colon || sy < 0 || sy > 63 || hex_list(colon + 1, v, 256, "/") != 256) { problem("map/sectors.txt", line, "expected a row (0-63): 64 sectors"); continue; }
            for (int i = 0; i < 256; i++) {
                if (v[i] > 63) { problem("map/sectors.txt", line, "out of range (0-3F)"); break; }
                map_bits(sector_at(i / 4, sy) + (unsigned)(i & 3), v[i], 0x3f);
            }
        }
        SDL_free(buf);
    }
    if ((buf = load_text(dir, "map/tilesets.txt")) != NULL) {
        line = 0;
        int ts = -1;
        for (char *ln = buf, *next; ln && *ln; ln = next) {
            next = strchr(ln, '\n');
            if (next) *next++ = 0;
            line++;
            char *s = trim(ln);
            if (!*s || *s == '#') continue;
            unsigned n = 0;
            char kind[16];
            if (*s == '[') {
                ts = sscanf(s, "[tileset %x", &n) == 1 && n < 32 ? (int)n : -1;
                if (ts < 0) problem("map/tilesets.txt", line, "expected [tileset 00-1F]");
                continue;
            }
            char *eq = strchr(s, '=');
            if (ts < 0 || !eq || sscanf(s, "%15s %x", kind, &n) != 2) { problem("map/tilesets.txt", line, "expected chunk XX = ... or metatile XX = ..."); continue; }
            if (!SDL_strcasecmp(kind, "chunk") && n < 64) {
                if (hex_list(eq + 1, v, 32, "/") != 32) { problem("map/tilesets.txt", line, "expected 16 cells, metatile/palette"); continue; }
                for (int c = 0; c < 16; c++) {
                    if (v[c * 2] > 255 || v[c * 2 + 1] > 3) { problem("map/tilesets.txt", line, "out of range"); break; }
                    map_bits(chunk_def(ts, (int)n, c), v[c * 2], 0xff);
                    map_bits(chunk_def(ts, (int)n, c) + 0x1000u, v[c * 2 + 1] << 6, 0xc0);
                }
            } else if (!SDL_strcasecmp(kind, "metatile") && n < 128) {
                /* 4 tiles, then "/ property" (left out: unchanged). */
                const int k = hex_list(eq + 1, v, 5, "/");
                if (k != 4 && k != 5) { problem("map/tilesets.txt", line, "expected 4 tiles / property"); continue; }
                for (int q = 0; q < 4; q++) {
                    if (v[q] > 63) { problem("map/tilesets.txt", line, "out of range (0-3F)"); break; }
                    map_bits(metatile_at(ts, (int)n, q), v[q], 0x3f);
                }
                if (k == 5 && v[4] > 255) problem("map/tilesets.txt", line, "property out of range (0-FF)");
                else if (k == 5) map_bits(tile_prop_at(ts, (int)n), v[4], 0xff);
            } else {
                problem("map/tilesets.txt", line, "expected chunk 00-3F or metatile 00-7F");
            }
        }
        SDL_free(buf);
    }
    if ((buf = load_text(dir, "map/palettes.txt")) != NULL) {
        line = 0;
        for (char *ln = buf, *next; ln && *ln; ln = next) {
            next = strchr(ln, '\n');
            if (next) *next++ = 0;
            line++;
            char *s = trim(ln), *eq = strchr(s, '=');
            unsigned n = 0;
            if (!*s || *s == '#') continue;
            if (!eq || sscanf(s, "palette %x", &n) != 1 || n >= 32 || hex_list(eq + 1, v, 16, "") != 16) {
                problem("map/palettes.txt", line, "expected palette 00-1F = 16 colours");
                continue;
            }
            for (int i = 0; i < 16; i++) {
                if (v[i] > 255) { problem("map/palettes.txt", line, "out of range"); break; }
                map_bits(map_palette_at((int)n, i), v[i], 0xff);
            }
        }
        SDL_free(buf);
    }
}

void moddata_begin(const uint8_t *orig, const uint8_t *bare, const uint8_t *patched) {
    s_orig = orig;
    s_bare = bare;
    s_patched = patched;
}
void moddata_end(void) { s_orig = s_bare = s_patched = NULL; }

const char *moddata_apply(const char *dir, const uint8_t *orig) {
    if (VER_JP) return "Made for EarthBound Beginnings";
    s_orig = orig;
    s_problems = 0;
    for (int t = 0; t < MD_TABLES; t++) apply_table(dir, t);
    /* Graphics before text: new text goes where nothing else is. */
    apply_graphics(dir);
    apply_map(dir);
    apply_text(dir);
    return s_problems ? s_problem : NULL;
}

/* ---- Export --------------------------------------------------------- */

static FILE *create(const char *dir, const char *name) {
    char path[1300];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    return fopen_utf8(path, "w");
}

static int export_table(const char *dir, int t) {
    const Table *tb = &k_tables[t];
    FILE *f = create(dir, tb->file);
    if (!f) return 0;
    fprintf(f, "%s# From your ROM. Change any value and keep only what you change: the\n"
               "# rest is left as it is in the game.%s\n",
            tb->help, tb->name_off >= 0 ? " A name can be as long as the original." : "");
    for (int id = md_first(t); id < md_first(t) + md_count(t); id++) {
        fprintf(f, "\n[%s %d]", tb->head, id);
        if (t == MD_GROWTH || t == MD_CHAR) fprintf(f, " # %s", k_people[id]);
        if (t == MD_BATTLE) {
            /* The enemies' names, to read the group by. */
            const char *sep = " #";
            for (int e = 0; e < 4; e++) {
                const long en = md_get(t, id, md_field_find(t, e == 0 ? "enemy1" : e == 1 ? "enemy2" : e == 2 ? "enemy3" : "enemy4"));
                char nm[64];
                if (en < 0 || en >= g_enemy_count) continue;
                md_name(MD_ENEMY, (int)en, nm, sizeof(nm));
                fprintf(f, "%s %s", sep, nm[0] ? nm : "?");
                sep = ",";
            }
        }
        fputc('\n', f);
        if (tb->name_off >= 0) {
            char name[64];
            md_name(t, id, name, sizeof(name));
            fprintf(f, "name = %s\n", name);
        }
        for (int k = 0; k < tb->nf; k++) fprintf(f, "%s = %ld\n", tb->f[k].name, md_get(t, id, k));
    }
    fclose(f);
    return 1;
}

static int export_text(const char *dir) {
    FILE *f = create(dir, "text.txt");
    if (!f) return 0;
    fprintf(f, "# The game's dialogue, from your ROM. Each [number NAME] heading is\n"
               "# followed by its text, line by line as the game shows it. Keep only\n"
               "# the messages you change (the rest are left as they are). A # alone,\n"
               "# or with a space after it, starts a comment, and so does ####.\n"
               "#\n"
               "# Special characters: * starts a speaker's line, # is \"..\", > is the\n"
               "# arrow. In braces: {pause} waits for a button, {wait} ends a battle\n"
               "# message (what the export has after it is the next message's: change\n"
               "# it there), {br} is an extra line break, {end} at the very end leaves\n"
               "# out the last line break, {XX} is the game's character XX.\n"
               "# {playerName} {nintenName} {favFood} {currentCash} and the like print\n"
               "# names and numbers. {item} {price} {user} {recipient} {result} and the\n"
               "# battle's ({attacker}, ...) only work in messages that have them here.\n");
    static char t[MAX_TEXT * 4];
    for (int id = 0; id < g_msg_count; id++) {
        if (!msg_ends(g_rom.file, id)) continue;
        md_text(id, t, sizeof(t));
        if (g_msg_name[id]) fprintf(f, "\n[%d %s]\n", id, g_msg_name[id]);
        else fprintf(f, "\n[%d]\n", id);
        size_t n = strlen(t);
        const int brk = n && t[n - 1] == '\n';
        if (brk) t[--n] = 0;
        /* More breaks at the end than the one each line has: {br}. */
        size_t extra = 0;
        while (n && t[n - 1] == '\n') { t[--n] = 0; extra++; }
        fputs(t, f);
        while (extra--) fputs("{br}", f);
        if (!brk && !ends_with_goto(t)) fputs("{end}", f);
        fputc('\n', f);
    }
    fclose(f);
    return 1;
}

static int export_graphics(const char *dir) {
    char path[1400];
    snprintf(path, sizeof(path), "%s/graphics", dir);
    SDL_CreateDirectory(path);
    SDL_Palette *pal = SDL_CreatePalette(4);
    const SDL_Color greys[4] = { { 0, 0, 0, 255 }, { 85, 85, 85, 255 }, { 170, 170, 170, 255 }, { 255, 255, 255, 255 } };
    if (!pal) return 0;
    SDL_SetPaletteColors(pal, greys, 0, 4);
    int ok = 1;
    for (int b = 0; b < 32 && ok; b++) {
        if (!graphics_bank(b)) continue;
        SDL_Surface *s = SDL_CreateSurface(128, 256, SDL_PIXELFORMAT_INDEX8);
        if (!s) { ok = 0; break; }
        SDL_SetSurfacePalette(s, pal);
        for (int t = 0; t < 512; t++) {
            uint8_t px[64];
            md_tile(b, t, px);
            for (int y = 0; y < 8; y++)
                memcpy((uint8_t *)s->pixels + ((t >> 4) * 8 + y) * s->pitch + (t & 15) * 8, px + y * 8, 8);
        }
        snprintf(path, sizeof(path), "%s/graphics/chr_%02X.png", dir, b);
        ok = SDL_SavePNG(s, path);
        SDL_DestroySurface(s);
    }
    SDL_DestroyPalette(pal);
    return ok;
}

static int export_map(const char *dir) {
    char path[1400];
    snprintf(path, sizeof(path), "%s/map", dir);
    SDL_CreateDirectory(path);
    FILE *f = create(dir, "map/chunks.txt");
    if (!f) return 0;
    fprintf(f, "# The world map, one 64x64-pixel chunk per number (hex), a row of 256\n"
               "# per line: \"row: chunks\". Rows 32-255 (rows 0-31 are not map).\n"
               "# A chunk is 00-3F from the sector's first tileset, +40 from its\n"
               "# second; +80 takes it from the save instead (doors that open).\n");
    for (int cy = 32; cy < 256; cy++) {
        fprintf(f, "%d:", cy);
        for (int cx = 0; cx < 256; cx++) fprintf(f, " %02X", md_chunk(cx, cy));
        fputc('\n', f);
    }
    fclose(f);
    if (!(f = create(dir, "map/sectors.txt"))) return 0;
    fprintf(f, "# The world in 256x256-pixel sectors (4x4 chunks), 64 per line:\n"
               "# \"row: palette/area/tileset1/tileset2 ...\", hex, each 00-3F. The\n"
               "# palette tells separate maps apart; area sets music and enemies.\n");
    for (int sy = 0; sy < 64; sy++) {
        fprintf(f, "%d:", sy);
        for (int sx = 0; sx < 64; sx++) {
            const uint8_t *p = g_rom.file + sector_at(sx, sy);
            fprintf(f, " %02X/%02X/%02X/%02X", p[0] & 0x3f, p[1] & 0x3f, p[2] & 0x3f, p[3] & 0x3f);
        }
        fputc('\n', f);
    }
    fclose(f);
    if (!(f = create(dir, "map/tilesets.txt"))) return 0;
    fprintf(f, "# Tilesets 00-1F. A chunk is 4x4 cells of 16x16 pixels, left to right,\n"
               "# top to bottom, each \"metatile/palette\" (metatile 00-7F from this\n"
               "# tileset, +80 from the sector's other one; palette 0-3). A metatile\n"
               "# is 4 tiles of 8x8 (00-3F; +40 from the other tileset's graphics):\n"
               "# top left, top right, bottom left, bottom right, then / and how it\n"
               "# is walked on (00 open ground, 10 solid; the others are the game's:\n"
               "# walls on one side, doors, stairs, counters).\n");
    for (int ts = 0; ts < 32; ts++) {
        fprintf(f, "\n[tileset %02X]\n", ts);
        for (int sel = 0; sel < 64; sel++) {
            fprintf(f, "chunk %02X =", sel);
            for (int c = 0; c < 16; c++)
                fprintf(f, " %02X/%d", g_rom.file[chunk_def(ts, sel, c)], g_rom.file[chunk_def(ts, sel, c) + 0x1000u] >> 6);
            fputc('\n', f);
        }
        for (int mt = 0; mt < 128; mt++)
            fprintf(f, "metatile %02X = %02X %02X %02X %02X / %02X\n", mt, g_rom.file[metatile_at(ts, mt, 0)] & 0x3f,
                    g_rom.file[metatile_at(ts, mt, 1)] & 0x3f, g_rom.file[metatile_at(ts, mt, 2)] & 0x3f,
                    g_rom.file[metatile_at(ts, mt, 3)] & 0x3f, g_rom.file[tile_prop_at(ts, mt)]);
    }
    fclose(f);
    if (!(f = create(dir, "map/palettes.txt"))) return 0;
    fprintf(f, "# The map palettes 00-1F (sectors.txt's first number): 4 palettes of\n"
               "# 4 NES colours (hex 00-3F). The first colour of each is the backdrop.\n"
               "# Numbers above 3F are the game's own (80 and up: a colour it takes\n"
               "# from the save as the story goes on); leave those as they are.\n");
    for (int id = 0; id < 32; id++) {
        fprintf(f, "palette %02X =", id);
        for (int i = 0; i < 16; i++) fprintf(f, "%s%02X", i && !(i & 3) ? "  " : " ", g_rom.file[map_palette_at(id, i)]);
        fputc('\n', f);
    }
    fclose(f);
    return 1;
}

/* Debug: M1_MODDATA_CHECK makes --export-data also check that every
 * message and name, written as the files write it, reads back to the
 * same bytes. */
static void self_check(void) {
    static char t[MAX_TEXT * 4];
    uint8_t b[MAX_TEXT];
    char err[96];
    int bad = 0, n = 0;
    for (int id = 0; id < g_msg_count; id++) {
        const long at = msg_at(g_rom.file, id);
        if (!msg_ends(g_rom.file, id)) continue;
        const size_t max = TEXT_HI - (size_t)at < MAX_TEXT ? TEXT_HI - (size_t)at : MAX_TEXT;
        const size_t used = decode(g_rom.file + CHR_BASE + at, max, t, sizeof(t));
        const int k = encode(t, b, (int)sizeof(b), err, sizeof(err));
        n++;
        if (k != (int)used || memcmp(b, g_rom.file + CHR_BASE + at, used)) {
            if (bad++ < 10) fprintf(stderr, "[check] message %d differs (%d vs %d bytes)%s%s\n", id, k, (int)used, k < 0 ? ": " : "", k < 0 ? err : "");
        }
    }
    for (int t2 = 0; t2 < MD_TABLES; t2++)
        for (int id = md_first(t2); id < md_first(t2) + md_count(t2); id++) {
            int room = 0;
            const unsigned at = name_at(g_rom.file, t2, id, &room);
            if (!at) continue;
            md_name(t2, id, t, sizeof(t));
            const int k = encode(t, b, (int)sizeof(b), err, sizeof(err));
            n++;
            if (k != room + 1 || memcmp(b, g_rom.file + at, (size_t)k)) {
                if (bad++ < 20) fprintf(stderr, "[check] %s %d name differs\n", k_tables[t2].head, id);
            }
        }
    fprintf(stderr, "[check] %d texts, %d differ\n", n, bad);
}

/* music/music.txt: the songs a mod can replace, and how. */
static int export_music(const char *dir) {
    char path[1400];
    snprintf(path, sizeof(path), "%s/music", dir);
    SDL_CreateDirectory(path);
    FILE *f = create(dir, "music/music.txt");
    if (!f) return 0;
    fprintf(f, "# Put .ogg, .mp3 or .wav files in this folder, each named after the\n"
               "# song it replaces: by number (1F.ogg), name (Level_Up.mp3) or both\n"
               "# (1F Level_Up.wav). While the game plays that song, the file plays\n"
               "# instead, looped; the sound effects play as usual.\n"
               "#\n"
               "# Lines here (without the #) set where a song loops, in seconds, and\n"
               "# how loud this mod's songs are (1 = as they are):\n"
               "#   Home = 12.5          # loop back to 12.5 s at the end\n"
               "#   Home = 12.5 80.25    # loop from 80.25 s back to 12.5 s\n"
               "#   volume = 0.8\n"
               "#\n"
               "# The songs:\n");
    for (int n = 1; n < 64; n++)
        if (g_song_name[n]) fprintf(f, "#   %02X %s\n", n, g_song_name[n]);
    fclose(f);
    return 1;
}

int moddata_export(const char *dir, char *msg, size_t msg_len) {
    if (getenv("M1_MODDATA_CHECK")) self_check();
    if (VER_JP) {
        snprintf(msg, msg_len, "--export-data is for EarthBound Beginnings (US).");
        return 0;
    }
    SDL_CreateDirectory(dir);
    int ok = 1;
    for (int t = 0; t < MD_TABLES && ok; t++) ok = export_table(dir, t);
    ok = ok && export_text(dir) && export_graphics(dir) && export_map(dir) && export_music(dir);
    if (!ok) snprintf(msg, msg_len, "Could not write the files in %s", dir);
    else
        snprintf(msg, msg_len, "Wrote the game's data to %s: enemies, items, battles, psi, growth, characters and text (.txt), graphics/, map/ and music/ (the song list). "
                 "Copy what you change into a folder in mods (see docs/MODDING.md).", dir);
    return ok;
}
