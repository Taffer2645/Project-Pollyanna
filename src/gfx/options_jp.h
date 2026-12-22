#pragma once

/* MOTHER (Japan): Settings in Japanese (kana, as the game writes; UTF-8).
 * jp_text returns the translation of an English Settings string, or NULL
 * when it has none (key names, numbers, CRT, VSync...: shown as they are). */
const char *jp_text(const char *en);
/* The game's font code of a kana (UTF-8 code point): $80-$FF a tile, below
 * $40 a dakuten/handakuten kana (control_codes gives its two rows). 0: none. */
unsigned char jp_kana_code(unsigned cp);
/* The table's English strings (every translatable string: gfx/lang.h's
 * catalogue), and whether one is a hint (Settings' bottom lines, which
 * wrap onto two). */
int jp_text_count(void);
const char *jp_text_english(int i);
int jp_text_is_hint(const char *en);
