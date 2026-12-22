# Modding guide

You can change the game with text files and pictures, and add new things with
scripts. You don't need a ROM editor.

- [Your first mod](#your-first-mod)
- [mod.ini](#modini)
- [Data files](#data-files): [enemies and items](#enemies-and-items),
  [battles, PSI and characters](#battles-psi-and-characters),
  [dialogue](#dialogue), [graphics](#graphics), [the map](#the-map),
  [music](#music)
- [Patches](#patches)
- [Scripts](#scripts): [events](#events), [functions](#functions),
  [sprites and actors](#sprites-and-actors),
  [changing data](#changing-data-from-a-script)

There are two examples to copy into your `mods` folder and try:

- [Tougher start](../examples/mods/Tougher%20start) uses only data files:
  stronger early enemies, cheaper food and new lines of text.
- [Visible enemies](../examples/mods/Visible%20enemies) is a script that puts
  enemies on the map, where they chase you.

## Your first mod

1. Open a terminal in the program's folder and run this. (In Windows' Command
   Prompt, leave out the `./`.)

   ```sh
   ./ProjectPollyanna --export-data "My data"
   ```

   It writes the game's data from your ROM into a folder called `My data`.
   It includes changes from any mods you have on, so turn them off if you want
   the original data.
2. Make a folder called `mods` next to the program, if there isn't one, and a
   folder in it for your mod, such as `mods/My mod`.
3. Copy in only the files you want to change, and edit them. Save text files
   as UTF-8.
4. Turn it on under **Settings > Mods** and restart the game.

If something's wrong, **Settings > Mods** says why the mod didn't load. Start
the game from a terminal to see every error.

To share a mod, share its folder. Leave out files you didn't change, so you
don't share the original game's data.

## mod.ini

This is optional. It's what **Settings > Mods** shows.

```ini
name = My mod
author = Me
description = What it does, in a line or two
patch = patch.bps   ; leave this out if you have no patch
script = other.lua  ; leave this out if it's called main.lua
```

The description has two lines of 29 characters. The author isn't shown in the
game.

## Data files

These work with EarthBound Beginnings (US).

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

You can delete anything in a file that you don't change, but keep each message,
and each line of the map, whole. Two mods can change different things in the
same file.

If a file has a mistake, none of the mod is used, and **Settings > Mods**
shows the file and line. Mistakes in `music/` only show in the terminal.

Some values are the game's own codes. Where it says "see the disassembly", look
in the file named there in [mother-main](https://github.com/Nathan-R-Og/mother),
a readable copy of the game's code.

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

A name can't be longer than the original. Some entries share one name, such as
the items called OrangeJuice, so renaming one renames them all.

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

The exported files have notes that say which enemy or character each entry is.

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

Each message in `text.txt` has a heading, then its lines as the game shows
them:

```
[4 MYHOME_JUICE]
*{nintenName}, I made
 you a sandwich.
{pause}*Eat it before the
 dog does!
```

- A line can have **22 characters**, counting names at their full length.
- Messages can be longer than the original. There's room for about 45,000
  characters of changed text in all.
- Battle messages start with `B_`, such as `B_YOU_WIN`.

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

They're in four greys, because the game adds the colours. Any other colour
becomes the nearest grey, and transparent becomes black.

### The map

The world is a grid of 256 x 256 chunks, each 64 x 64 pixels. Towns, buildings
and caves are all parts of it. The numbers in these files are in hex, except
the row numbers.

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

To see your map as a picture, use `tools/map_preview.py` from the source code.
It needs Python with Pillow and numpy. Export with your mod turned on first.

```sh
python tools/map_preview.py "My data" world.png
python tools/map_preview.py "My data" room.png --area 6 46 13 51 --grid
```

The first draws the whole world at a quarter of its size: each chunk is 16 x 16
pixels, and the top row is row 32. The second draws one part at full size, with
a line around each chunk. Its four numbers are the first column and row, then
the last, in decimal.

### Music

Put `.ogg`, `.mp3` or `.wav` files in a `music` folder in your mod. Name each
after the song it replaces: by number (`1F.ogg`), by name (`Level_Up.mp3`) or
both (`1F Level_Up.wav`). The exported `music/music.txt` lists every song.

Music loops from the start. To change that, make your own `music/music.txt`:

```
Home = 12.5            # at the end, go back to 12.5 seconds
Mt_Itoi = 8 95.25      # at 95.25 seconds, go back to 8
volume = 0.8           # for all of this mod's songs; 1 is normal
```

Short tunes, such as Level Up, last as long as the original. A longer file is
cut off.

## Patches

If you'd rather use a NES ROM editor:

1. Edit a **copy** of your ROM.
2. Run this. It puts only your changes in `mods/My mod`, as a `.bps` patch.
   Add `--ips` for an `.ips` patch.

   ```sh
   ./ProjectPollyanna --make-mod "edited.nes" "My mod"
   ```

3. Fill in the `mod.ini` it made.

A patch can change the game's data: graphics, text, maps, enemies, items and
music. Changes to the game's code do nothing, because the port doesn't run the
ROM's code.

## Scripts

Scripts are written in [Lua 5.4](https://www.lua.org/manual/5.4/). Put yours
in `main.lua`. It runs once when the game starts, and asks to be called when
things happen:

```lua
game.on("battle_end", function(group, result)
  if result == "won" then
    game.set_money(game.money() + 10)
  end
end)
```

- Scripts can't read or write files, start programs or use the internet.
- A script stuck in a loop is stopped with an error.
- `print` writes to the terminal.
- Positions are in **pixels on the world map**, measured at the feet. A map
  cell is 16 x 16 pixels.
- For random numbers, use `math.random`. It doesn't affect the game's own.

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

An **actor** is something you put on the map: an enemy, a person or an item.
It's drawn above the ground, and below windows and the game's own characters.

| Function | Does |
|---|---|
| `game.sprite(file, frame_w, frame_h)` | Loads a PNG from your mod's folder, split into frames of that size. It has `width`, `height` and `frames`. |
| `game.enemy_sprite(group, scale)` | Gives the first enemy of a group as it looks in battle, at full size or `0.5`. `nil` if there's no enemy to show. |
| `game.spawn{ x=, y=, sprite=, ... }` | Puts an actor in the current area, and gives it to you. Use `game.spawn(actor)` to put back one you removed. |
| `game.actors()` | Lists every mod's actors |
| `actor:remove()` | Takes an actor off the map |

You can change these at any time, and add your own (but not `remove` or
`removed`):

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

Reading works at any time. Changing only works while `main.lua` first runs,
not in an event. A bad value stops the script with an error that says why.

| Function | Does |
|---|---|
| `game.enemy(n)`, `game.item(n)`, `game.group(n)`, `game.psi(n)`, `game.growth(n)`, `game.character(n)` | Gives an entry's values, named as in the data files |
| `game.set_enemy(n, t)`, `game.set_item(n, t)`, `game.set_group(n, t)`, `game.set_psi(n, t)`, `game.set_growth(n, t)`, `game.set_character(n, t)` | Changes the values you give, such as `game.set_enemy(48, { hp = 40 })` |
| `game.text(m)`, `game.set_text(m, s)` | Reads or changes a message, by number or name, written as in `text.txt` |
| `game.tile(bank, n)`, `game.set_tile(bank, n, t)` | Reads or changes tile n (0-511) of a graphics bank (0-31), as 64 numbers from 0 to 3 |
| `game.chunk(x, y)`, `game.set_chunk(x, y, c)` | Reads or changes the map chunk at a column (0-255) and row (32-255) |
