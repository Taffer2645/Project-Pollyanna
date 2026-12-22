# Translating

You can translate Settings and the port's other text with one text file per
language. You don't need to touch the code.

The game's own text (dialogue, names and battle messages) is different: that
takes a mod. See [the modding guide](MODDING.md#data-files).

## Making a translation

You need a terminal, opened in the program's folder. In Windows' Command
Prompt, leave out the `./`.

1. Write out all the text:

   ```sh
   ./ProjectPollyanna --export-lang es.txt
   ```

2. Put your language's name on the `language = ` line.
3. Each other line is `English = English`. Translate the part after ` = `.
   Lines you skip stay in English.
4. Put the file in a folder called `lang`, next to the program, as
   `lang/es.txt`.
5. Check it for mistakes:

   ```sh
   ./ProjectPollyanna --check-lang lang/es.txt
   ```

6. Choose it under **Settings > Language**, and look through each page.

## Rules

- **Length**: stay close to the English. A row and its value share one line,
  so a long name can run into its value. Nothing can be over 28 characters,
  except hints.
- **Hints** (the text at the bottom of a Settings page) have two lines of 29
  characters.
- **`Next lv %u`** and **`Start: Unequip`** share a line. Together they can
  have 25 characters, counting `%u` as two.
- **`%s`** and **`%u`** are filled in by the game. Keep them, in the same
  order. On those lines, write a percent sign as `%%`.
- Save the file as UTF-8.

## Letters you can use

The text uses the game's own font.

- **US version**: A-Z, a-z, 0-9 and `! ? . , : ; - / ( ) " ' $ + %`, plus
  accented letters such as `é`, `ñ`, `ü`, `å` and `ç`, and `ß`, `¡` and `¿`.
  `æ`, `ø`, `œ` and other alphabets, such as Cyrillic or Greek, show as
  spaces.
- **MOTHER (Japan)**: kana, capitals and digits.

## Japanese

Japanese is built in, and used with MOTHER (Japan). It's in
`tools/mods/gen_options_jp.py`, which also lists every line that can be
translated. If you add text to the port, add it there (with
`None` if there's no Japanese yet) and run the script. It needs the
disassembly; see [DEVELOPING.md](DEVELOPING.md#symbols-from-the-disassembly).
