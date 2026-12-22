# Translating

Project Pollyanna's own text (Settings, its hints and notes, and the
second screen) can be translated without touching the code: one text
file per language.

The game's own text (dialogue, item and enemy names, battle messages) is
something else: that is a mod's `text.txt` and the rest of the data files
in the [modding guide](MODDING.md#data-files).

## Making a translation

1. Write out every string:

   ```sh
   ProjectPollyanna --export-lang es.txt
   ```

   On Windows, run it from a terminal (a Command Prompt or PowerShell in
   the program's folder), which is where it prints.

   Each line is the English, ` = `, then the text to show. In the file
   written, the right-hand side is the English again (or the language
   in use, if you export with one chosen, so you can carry on with one).

2. Put the name of the language on the `language = ` line (Settings shows
   it), and translate the right-hand side of each line. Lines you delete,
   or leave as they are, show in English.

3. Put the file in a folder named `lang` next to the program, named for
   the language (`lang/es.txt`), and pick it under **Settings > Language**.
   The choice is saved as `language = es` in `pollyanna.ini`.

4. Check it:

   ```sh
   ProjectPollyanna --check-lang lang/es.txt
   ```

   It lists lines that don't match anything the port shows (a typo in
   the English, or text from an older version), a `%s` or `%u` left out,
   characters the game's font can't show, and text that won't fit. Then
   look through Settings in the game: a label and its value share a row,
   so a long label can run into its value.

## What fits

- Settings rows, values and the second screen's labels: about as long as
  the English. Nothing but a hint can be longer than 28 characters (the
  inside of the Settings window).
- Hints (the line or two under the Settings rows): two lines of 29; they
  wrap at spaces, so a long word can leave the first line short.
- `Next lv %u` and `Start: Unequip` share one line of 31 characters, the
  number (up to 6 digits) included.
- `%s` (a key or button name) and `%u` (a number) are filled in by the
  program: keep each one, in the same order. On those lines a percent sign
  is written `%%`. A line that doesn't match shows in English.

## Characters

The text is drawn in the game's own font, so it has what that font has:

- **EarthBound Beginnings (US)**: A-Z, a-z, 0-9, space and
  `! ? . , : ; - / ( ) " ' $ + %`. The port adds accented letters: a, e, i,
  o and u with an acute, grave, circumflex or diaeresis accent; a, o and n
  with a tilde; a with a ring; c with a cedilla; y with a diaeresis; ß;
  and ¡ and ¿ (capitals too, but the accent there is one pixel tall).
  Anything else (Cyrillic, Greek, CJK) shows as a space.
- **MOTHER (Japan)**: kana, capitals and digits. Its Japanese is built in
  (Auto); a file for it is written in kana.

## Japanese

The Japanese that Auto shows with MOTHER (Japan) is built into the
program from `tools/mods/gen_options_jp.py`, which also lists every
string the port translates (what `--export-lang` writes). New text in the
port needs a line there (`None` where there is no Japanese yet: it shows in
English); the script checks every kana is in the game's
font and regenerates `src/gfx/options_jp.c`.
