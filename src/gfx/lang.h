#pragma once
#include <stddef.h>

/* Translations of the port's own text (Settings, its hints and notes, the
 * second screen): one file per language in a `lang` folder next to the
 * program (or in the working directory), lang/<code>.txt, UTF-8:
 *
 *     # comments
 *     language = Español
 *     Aspect ratio = Relación de aspecto
 *
 * Each line is the English text, " = ", and its translation; text left
 * out stays in English. `--export-lang file` writes every string with
 * the language in use (a starting point), `--check-lang file` reports
 * what won't fit or can't be drawn. The game's own text (dialogue,
 * items) is a mod's text.txt (docs/MODDING.md), not this.
 *
 * Settings > Language picks one: Auto (English, or Japanese with MOTHER
 * (Japan): built in, gfx/options_jp.c), English, or a file. */

/* Finds the files and selects the configured language (g_config.language). */
void lang_init(void);

/* The choices Settings offers: 0 Auto, 1 English, then the files. */
int lang_choices(void);
const char *lang_choice_name(int i);
int lang_choice_current(void);
void lang_choose(int i);

/* The translation of an English string in the language chosen; NULL to
 * show it as it is. */
const char *lang_text(const char *en);
/* The same, or the English when there is none. */
const char *lang_tr(const char *en);

/* Every translatable string (the built-in Japanese table's English). */
int lang_catalogue_count(void);
const char *lang_catalogue(int i);

/* --export-lang and --check-lang: 0 on success (check: no problems). */
int lang_export(const char *path);
int lang_check(const char *path);

/* Characters (8-pixel cells) a UTF-8 string takes, and whether the port
 * can draw a code point in the font of the ROM loaded. */
int lang_cells(const char *s);
int lang_drawable(unsigned cp);
/* A hint shows whole on its two lines, wrapped as Settings does. */
int lang_hint_fits(const char *s);
