# Translating

You can translate Settings, and the other text the port adds, into your own
language. All of it is in one text file, so you don't need to know any
programming.

This doesn't cover the game's own text, such as dialogue, names and battle
messages. To translate those, you make a mod: see
[the modding guide](MODDING.md#data-files).

## Making a translation

Two of these steps use a terminal, which is a window where you type commands.
It has to be open in the program's folder.
[The modding guide](MODDING.md#opening-a-terminal) shows how to do that. If
you're using Windows' Command Prompt, leave out the `./` at the start of each
command.

1. Create a file with all the text in it. This example calls it `es.txt`, for
   Spanish:

   ```sh
   ./ProjectPollyanna --export-lang es.txt
   ```

2. Open the file in a text editor, and put your language's name on the
   `language = ` line.
3. Every other line has the English text twice, as `English = English`.
   Translate the part after the ` = ` and leave the first part alone. If you
   skip a line, it stays in English.
4. Make a folder called `lang` next to the program, and put your file in it, so
   you have `lang/es.txt`.
5. Check the file for mistakes:

   ```sh
   ./ProjectPollyanna --check-lang lang/es.txt
   ```

6. Start the game, choose your language under **Settings > Language**, and look
   through each page to make sure everything fits.

## Rules

- **Keep it short.** Try to stay close to the length of the English. An
  option's name and its value share one line, so a long name can run into the
  value. Nothing can be longer than 28 characters, except hints.
- **Hints** are the text at the bottom of a Settings page. They have two lines
  of 29 characters each.
- **`Next lv %u`** and **`Start: Unequip`** appear on the same line, so together
  they can have 25 characters. Count `%u` as two.
- **Keep `%s` and `%u`.** The game replaces these with a word or a number.
  Leave them in, in the same order. If you need a real percent sign on one of
  those lines, write `%%`.
- **Save the file as UTF-8**, so accented letters come out right. Most text
  editors do this already. If yours doesn't, look for "Encoding" when you
  choose Save As.

## Letters you can use

The port draws its text with the game's own font, so you can only use the
letters in that font.

- **US version**: A-Z, a-z, 0-9 and `! ? . , : ; - / ( ) " ' $ + %`. You can
  also use accented letters such as `é`, `ñ`, `ü`, `å` and `ç`, as well as `ß`,
  `¡` and `¿`. `æ`, `ø`, `œ` and other alphabets, such as Cyrillic or Greek,
  show up as spaces.
- **MOTHER (Japan)**: kana, capital letters and numbers.

## Japanese

*This part is for people working on the port's code.*

Japanese is built in, and used with MOTHER (Japan). It's in
`tools/mods/gen_options_jp.py`, which also lists every line that can be
translated. If you add text to the port, add it there too (with `None` if
there's no Japanese yet) and run the script. It needs the disassembly; see
[DEVELOPING.md](DEVELOPING.md#symbols-from-the-disassembly).
