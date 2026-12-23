# Modding guide

This guide shows you how to make your own mods. You can change a lot of the game
just by editing text files and pictures: enemies, items, dialogue, graphics, the
map and the music. If you know a little programming, or want to learn, you can
add completely new things with scripts. You don't need a ROM editor for any of
it.

If you've never made a mod, start with [Your first mod](#your-first-mod). The
rest is for looking things up when you need them.

- [Your first mod](#your-first-mod): [opening a terminal](#opening-a-terminal)
- [mod.ini](#modini)
- [Data files](#data-files): [enemies and items](#enemies-and-items),
  [battles, PSI and characters](#battles-psi-and-characters),
  [dialogue](#dialogue), [graphics](#graphics), [the map](#the-map),
  [music](#music)
- [Patches](#patches)
- [Scripts](#scripts): [events](#events), [functions](#functions),
  [sprites and actors](#sprites-and-actors),
  [changing data](#changing-data-from-a-script)

There are also two finished examples. Copy one into your `mods` folder to try
it, then open its files to see how it works:

- [Tougher start](../examples/mods/Tougher%20start) only uses text files. It
  makes the first enemies stronger and food cheaper, and changes some of the
  text.
- [Visible enemies](../examples/mods/Visible%20enemies) uses a script to put
  enemies on the map, where they chase you.

## Your first mod

1. Get the game's data as files you can edit. Open a terminal in the program's
   folder ([here's how](#opening-a-terminal)) and run this command:

   ```sh
   ./ProjectPollyanna --export-data "My data"
   ```

   This reads the data from your ROM and puts it in a new folder called
   `My data`. If you have any mods turned on, their changes are included, so
   turn them off first if you want the original data.
2. Make a folder for your mod. It goes inside a folder called `mods`, next to
   the program, so you end up with something like `mods/My mod`.
3. Copy the files you want to change from `My data` into your mod's folder, and
   edit the copies. Leave out any files you aren't changing. If your text editor
   asks about encoding when you save, choose UTF-8.
4. Start the game, turn your mod on under **Settings > Mods**, then restart.

If something's wrong with your mod, **Settings > Mods** tells you why it didn't
load. To see every error, start the game from a terminal.

To share your mod, share its folder. Make sure it only has files you've changed,
so you aren't sharing the original game's data.

### Opening a terminal

A terminal is a window where you type commands. It needs to be open in the
folder where the program is:

- **Windows**: open the folder in File Explorer, click the address bar at the
  top, type `cmd` and press Enter. This opens Command Prompt. Leave out the `./`
  at the start of the commands in these guides.
- **macOS**: open the Terminal app, type `cd` and a space, drag the folder onto
  the window, and press Enter.
- **Linux**: in most file managers, you can right-click inside the folder and
  choose something like **Open in Terminal**.

## mod.ini

This is a small text file with your mod's name and description, which appear
under **Settings > Mods**. You don't have to have one.

```ini
name = My mod
author = Me
description = What it does, in a line or two
patch = patch.bps   ; leave this out if you have no patch
script = other.lua  ; leave this out if it's called main.lua
```

There's room for two lines of 29 characters in the description. The author's name
isn't shown in the game.

## Data files

These are the files you get from `--export-data`. They only work with EarthBound
Beginnings (US).

| File | What's in it |
|---|---|
| `enemies.txt`, `items.txt` | Enemies and items |
| `battles.txt` | Which enemies fight together |
| `psi.txt` | PSI powers |
| `characters.txt`, `growth.txt` | What each character starts with, and how they level up |
| `text.txt` | Dialogue and battle messages |
| `graphics/` | The game's graphics, as PNG pictures |
| `map/` | The world map |
| `music/` | A list of the songs, and your own music |

A file only needs the parts you've changed, so you can delete everything else in
it. The exceptions are messages and lines of the map: keep each of those whole,
even if you only change part of it. Two mods can change different things in the
same file.

If there's a mistake in a file, the whole mod is left out, and
**Settings > Mods** shows you the file and line to look at. Mistakes in `music/`
are different: they only show in the terminal.

Some values are codes that only make sense to the game. Where a table says "see
the disassembly", you can look them up in
[mother-main](https://github.com/Nathan-R-Og/mother), a version of the game's
code that people can read. The table gives the name of the file to look in.

### Enemies and items

```ini
[enemy 48]
name = Megapede
hp = 40
exp = 25
money = 8

[item 2]
cost = 80
```

The number in brackets says which enemy or item it is. This example changes enemy
48 and item 2.

A new name can't be longer than the original one. Some entries share a name, such
as the items called OrangeJuice, so if you rename one, you rename them all.

**Enemies**

| Value | Range | Meaning |
|---|---|---|
| `hp`, `pp`, `offense`, `defense` | 0-1023 | |
| `fight`, `speed`, `wisdom`, `strength`, `force` | 0-255 | |
| `exp`, `money` | 0-65535 | What you get for winning |
| `item` | 0-255 | What it drops, by its number in `items.txt` |
| `status`, `flags`, `action1` to `action8` | 0-255 | See the disassembly (`enemy_stats.asm`), as for any others |

**Items**

| Value | Meaning |
|---|---|
| `cost` | 0-65535 |
| `users` | Who can use it. Add up: 1 Ninten, 2 Ana, 4 Lloyd, 8 Teddy, 16 Pippi, 32 EVE |
| `data` | How strong a piece of equipment is (0-63). Add 64 for a coin, 128 for a ring or 192 for a pendant. |
| `key` | 1 means it can't be dropped or sold |
| `food` | 1 means it's food |
| `field_action`, `battle_action` | See the disassembly (`items.asm`) |

### Battles, PSI and characters

The files you exported have notes in them that say which enemy or character each
entry is.

**`battles.txt`**: `[battle n]` is a group of enemies that fight together. Each
place on the map picks from these groups.

| Value | Meaning |
|---|---|
| `enemy1` to `enemy4` | Numbers from `enemies.txt`; 255 is nobody |
| `letter1` to `letter4` | The letter after each name: 0 none, 1 A, 2 B and so on |
| `music`, `palette` | The battle's music and background colours |
| `position`, `encounter` | See the disassembly (`battles.asm`) |

**`psi.txt`**: `[psi n]` is a PSI power.

| Value | Meaning |
|---|---|
| `name`, `cost` | Its name, and its cost in PP |
| `ninten_level`, `ana_level` | They learn it after this level; 255 is never |
| `field_action`, `battle_action`, `arg5` | See the disassembly (`psi_data.asm`) |

**`characters.txt`**: `[character n]` is what someone has when they join. It
only affects games started with the mod on.

| Value | Meaning |
|---|---|
| `level`, `hp`, `max_hp`, `pp`, `max_pp`, `offense`, `defense`, `fight`, `speed`, `wisdom`, `strength`, `force` | What they start with |
| `item1` to `item8` | Numbers from `items.txt`; 0 is nothing |
| `weapon`, `coin`, `ring`, `pendant` | What they're wearing |

**`growth.txt`**: `[growth n]` is how someone levels up.

| Value | Meaning |
|---|---|
| `fight`, `speed`, `wisdom`, `strength`, `force` | How much each grows |
| `exp` | How much EXP they need for each level. Lower means faster. |
| `pp_level`, `arg1` | See the disassembly (`character_rates.asm`) |

In both, 1 is Ninten, 2 Ana, 3 Lloyd, 4 Teddy, 5 Pippi, 6 EVE and 7 Flying
Man.

### Dialogue

Each message in `text.txt` starts with a heading in brackets. Below it are the
message's lines, laid out as you see them in the game:

```
[4 MYHOME_JUICE]
*{nintenName}, I made
 you a sandwich.
{pause}*Eat it before the
 dog does!
```

- A line can have up to **22 characters**. Names count too, at their full length.
- Your messages can be longer than the originals. Altogether, there's room for
  about 45,000 characters of changed text.
- The headings of battle messages start with `B_`, such as `B_YOU_WIN`.

Some things have to be written in a special way:

| Write | To get |
|---|---|
| `*` | The start of someone's line |
| `#` | The "..." character |
| `>` | The arrow |
| `{pause}` | Wait for a button |
| `{br}` | An extra line break |
| `{end}` | At the very end: no line break after the last line |
| `{playerName}`, `{nintenName}`, `{anaName}`, `{lloydName}`, `{teddyName}`, `{favFood}` | A name you chose |
| `{currentCash}` | The money in the bank |
| `{XX}` | Character number XX (hex) |

Watch out for these:

- **Comments**: a line that's only `#`, or starts with `# ` or `####`, is
  ignored. For "..." at the start of a line, write `#well`, not `# well`. To
  leave out a whole message, put `#` before its heading and each of its lines.
- **`{item}`, `{price}`, `{user}`, `{recipient}`, `{result}`** and the battle
  ones, such as `{attacker}` and `{damageAmount}`, only work in messages that
  already have them. Anywhere else, they can freeze the game.
- **`{wait}`** ends a battle message. Text after it belongs to the next
  message, so change it there.
- **`{goto XXXX}`** and other commands you don't recognise are the game's own.
  Leave them as they are.

### Graphics

The game's graphics are in `chr_00.png` to `chr_0F.png`, `chr_1A.png` and
`chr_1B.png`. Each has 512 tiles of 8 x 8 pixels. Edit them in any picture
editor, and keep the size at 128 x 256.

The pictures only use four shades of grey, because the game adds the colours
itself. If you use any other colour, it becomes the nearest grey. Transparent
areas become black.

### The map

This is the most complicated part of the game to change, so it helps to know how
the map is put together. The whole world is one big grid of 256 x 256 squares
called chunks, and each chunk is 64 x 64 pixels. Towns, buildings and caves are
all somewhere on this grid.

Except for the row numbers, the numbers in these files are in hexadecimal (hex).
That's a way of counting that goes from 0 to 9, then A to F, so 0A is 10, 10 is
16 and FF is 255. Most calculator apps can convert them for you.

| File | What's in it |
|---|---|
| `chunks.txt` | The world: a line for each row of chunks, from row 32 down |
| `sectors.txt` | Blocks of 4 x 4 chunks, as `palette/area/tileset1/tileset2` |
| `tilesets.txt` | What chunks are made of |
| `palettes.txt` | The map's colours |

- **Chunks**: 00-3F come from the sector's first tileset and 40-7F from its
  second. From 80 up, the chunk changes as the story goes on, such as a door
  that opens.
- **Sectors**: the area sets the music and enemies. A sector with another
  palette counts as another map.
- **Tilesets**: a metatile is a block of 16 x 16 pixels. `chunk XX` lists the
  4 x 4 metatiles in a chunk, as `metatile/palette`. `metatile XX` lists its
  four tiles (top left, top right, bottom left, bottom
  right), then `/` and how you walk on it: 00 is open and 10 is solid. For
  doors, stairs and counters, copy the number from one that works the way you
  want.
- **Palettes**: each has 4 sets of 4 NES colours (00-3F). Leave higher numbers
  alone; those colours change during the story.

To see your map as a picture, you can use `tools/map_preview.py`, which comes with
the source code. You need Python, with its Pillow and numpy packages installed.
Turn your mod on and export the data again first, so the picture has your
changes in it.

```sh
python tools/map_preview.py "My data" world.png
python tools/map_preview.py "My data" room.png --area 6 46 13 51 --grid
```

The first command draws the whole world at a quarter of its size, so each chunk
is 16 x 16 pixels. The top row of the picture is row 32.

The second command draws just one part at full size, with a line around each
chunk. The four numbers are the first column and row, then the last column and
row. These are ordinary numbers, not hex.

### Music

You can replace any song with your own `.ogg`, `.mp3` or `.wav` file. Make a
folder called `music` inside your mod's folder, and put your files there. Each
file's name says which song it replaces. You can use the song's number
(`1F.ogg`), its name (`Level_Up.mp3`) or both (`1F Level_Up.wav`). For a list of
every song, look in the `music/music.txt` you exported.

When your music reaches the end, it starts again from the beginning. If you'd
rather it went back to a different point, or you want to change the volume, make
your own `music/music.txt`:

```
Home = 12.5            # at the end, go back to 12.5 seconds
Mt_Itoi = 8 95.25      # at 95.25 seconds, go back to 8
volume = 0.8           # for all of this mod's songs; 1 is normal
```

Short tunes, such as Level Up, always last as long as the original. If your file
is longer, the end is cut off.

## Patches

If you already use a NES ROM editor, you can turn your changes into a mod. A
patch is a small file that holds only the differences between two versions of a
ROM, so you can share it without sharing the game.

1. Edit a **copy** of your ROM, not the original.
2. Run this command, with your edited ROM's name and a name for your mod. It
   makes `mods/My mod`, with your changes in it as a `.bps` patch. Add `--ips` if
   you'd rather have an `.ips` patch.

   ```sh
   ./ProjectPollyanna --make-mod "edited.nes" "My mod"
   ```

3. Open the `mod.ini` it made, and fill in your mod's details.

A patch can change the game's data: graphics, text, maps, enemies, items and
music. It can't change how the game works, because the port has its own code and
doesn't run the code in the ROM. For that, use a script.

## Scripts

Scripts let you add new things to the game, instead of only changing what's
already there. They're written in Lua, a programming language that's fairly easy
to learn. If you haven't used it before, its
[manual](https://www.lua.org/manual/5.4/) covers everything, but a beginner's
tutorial is a better place to start. This part of the guide assumes you know the
basics.

Put your script in a file called `main.lua`. It runs once, when the game starts.
In it, you tell the game which events you're interested in and what to do when
they happen. This one gives you $10 extra each time you win a battle:

```lua
game.on("battle_end", function(group, result)
  if result == "won" then
    game.set_money(game.money() + 10)
  end
end)
```

Some things to know:

- For safety, scripts can't read or write files, start other programs or use the
  internet.
- If a script gets stuck in a loop, the game stops it and shows an error.
- `print` writes to the terminal, which is handy for finding out what your script
  is doing.
- Positions are in **pixels on the world map**, measured from a character's feet.
  A map cell is 16 x 16 pixels.
- For random numbers, use `math.random`. It doesn't affect the game's own random
  numbers.

### Events

| Event | Gives you | When |
|---|---|---|
| `frame` | | 60 times a second, while the party can walk around |
| `step` | | About 4 times a second, even standing still, and 8 while running. To time something, count `frame`s. |
| `area` | area number | You arrive somewhere by a door, stairs or teleport, or wake up after losing. Not when you walk from one area into the next; check `game.area()` in `step` for that. |
| `encounter` | enemy group | A random battle is about to start. Return `false` to stop it, or another group (1-164) to fight. |
| `battle_start` | enemy group | A battle starts |
| `battle_end` | enemy group, `"won"` or `"lost"` | A battle ends. Running away counts as `"won"`. |
| `enemy_defeated` | enemy number, EXP, money | An enemy is beaten. Return new EXP and money to change them. |
| `touch` | actor | The party touches one of your mod's actors. It repeats every `step` until they move apart. |
| `reset` | | The game goes back to the title screen. Your actors are already gone. |

### Functions

| Function | Does |
|---|---|
| `game.party()` | Gives the party's position, `x, y` |
| `game.area()` | Gives the area number |
| `game.walkable(x, y)` | `true` if you can walk there |
| `game.battle(group)` | Starts a battle (1-164) as soon as the party can walk around |
| `game.message(text)` | Shows a message as soon as the party can walk around. Lines wrap by themselves. `"\n"` starts a new line, and `"\n*"` a new speaker. Up to 1000 characters, with up to 16 messages waiting. Codes such as `{nintenName}` don't work here. |
| `game.flag(n)`, `game.set_flag(n, on)` | Reads or sets one of the game's 256 event flags |
| `game.money()`, `game.set_money(n)` | Reads or sets the money in hand (0-65535) |
| `game.read(address)`, `game.write(address, value)` | Reads or sets a byte of the game's memory: `$0000`-`$07FF` or `$6000`-`$7FFF`. The addresses are in the [disassembly](https://github.com/Nathan-R-Og/mother). |

### Sprites and actors

An **actor** is anything your script puts on the map, such as an enemy, a person
or an item. Actors are drawn on top of the ground, but behind windows and the
game's own characters. A **sprite** is the picture an actor uses.

| Function | Does |
|---|---|
| `game.sprite(file, frame_w, frame_h)` | Loads a PNG from your mod's folder, split into frames of that size. It has `width`, `height` and `frames`. |
| `game.enemy_sprite(group, scale)` | Gives the first enemy of a group as it looks in battle, at full size or `0.5`. `nil` if there's no enemy to show. |
| `game.spawn{ x=, y=, sprite=, ... }` | Puts an actor in the current area, and gives it to you. Use `game.spawn(actor)` to put back one you removed. |
| `game.actors()` | Lists every mod's actors |
| `actor:remove()` | Takes an actor off the map |

Every actor has the fields below, and you can change them at any time. You can
also add fields of your own, with any name except `remove` or `removed`:

| Field | Meaning |
|---|---|
| `x`, `y` | Where it is |
| `sprite`, `frame` | What it shows, and which frame (the first is 1) |
| `flip` | `true` mirrors it |
| `visible` | `false` hides it, but it can still be touched |
| `area` | The area it's in. It's only drawn and touched there. |

Actors stay in their area until you remove them or the game goes back to the
title screen.

### Changing data from a script

A script can also change the same data as the text files. You can read a value at
any time, but you can only change one while `main.lua` first runs, not later in
an event. If you give a value that isn't allowed, the script stops with an error
that says why.

| Function | Does |
|---|---|
| `game.enemy(n)`, `game.item(n)`, `game.group(n)`, `game.psi(n)`, `game.growth(n)`, `game.character(n)` | Gives an entry's values, named as in the data files |
| `game.set_enemy(n, t)`, `game.set_item(n, t)`, `game.set_group(n, t)`, `game.set_psi(n, t)`, `game.set_growth(n, t)`, `game.set_character(n, t)` | Changes the values you give, such as `game.set_enemy(48, { hp = 40 })` |
| `game.text(m)`, `game.set_text(m, s)` | Reads or changes a message, by number or name, written as in `text.txt` |
| `game.tile(bank, n)`, `game.set_tile(bank, n, t)` | Reads or changes tile n (0-511) of a graphics bank (0-31), as 64 numbers from 0 to 3 |
| `game.chunk(x, y)`, `game.set_chunk(x, y, c)` | Reads or changes the map chunk at a column (0-255) and row (32-255) |
