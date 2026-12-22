# Modding guide

A mod is a folder in `mods` (next to the program) with any of these:

- **Data files** that change the game's enemies, items, battle groups,
  PSI, characters, dialogue, graphics, map and music: text files and PNG pictures you can edit in any editor. See
  [Data files](#data-files) below.
- **A patch** (`.bps` or `.ips`) that changes the game's data: graphics,
  text, maps, enemies, items, music. See [Making a patch](#making-a-patch).
- **A script** (`main.lua`) that adds new mechanics, written in
  [Lua 5.4](https://www.lua.org/manual/5.4/).
- **Images** (`.png`) the script draws on the map.
- **`mod.ini`**, shown under Settings > Mods:

  ```ini
  name = My mod
  author = Me
  description = One line shown in Settings
  patch = patch.bps   ; optional
  script = main.lua   ; optional (main.lua is used when present)
  ```

Turn the mod on under Settings > Mods and restart the game. Messages from
scripts (`print`, and any errors) go to the console and the log.

## Making a mod from data files

The simplest way needs no patch and no ROM editor:

1. Run:

   ```sh
   ProjectPollyanna --export-data "My data"
   ```

   This writes the game's data from your ROM as files you can open and
   edit: `enemies.txt`, `items.txt`, `battles.txt` (who you fight),
   `psi.txt`, `growth.txt` and `characters.txt` (every value by name),
   `text.txt` (the dialogue as it reads), `graphics/` (the tiles as PNG
   pictures), `map/` (the world as grids of numbers) and `music/` (the
   list of songs: put `.ogg`, `.mp3` or `.wav` files there to replace
   them). Any mods you have turned on are included, so you can start from
   one.
2. Make a folder in `mods` (say `mods/My mod`) and copy in only the files
   you change. Within a file you can also delete everything you didn't
   change; anything left as it was in the original game is ignored.
3. Edit them and turn the mod on under Settings > Mods. If a file has a
   mistake, the mod isn't applied and Settings > Mods shows the file and
   line.

[examples/mods/Tougher start](../examples/mods/Tougher%20start) is a
small mod made this way.

## Making a patch

From a ROM edited in any NES ROM editor:

1. Make a copy of your ROM and edit it.
2. Run:

   ```sh
   ProjectPollyanna --make-mod "edited.nes" "My mod"
   ```

   This compares your edited copy with your original ROM (the one the
   port normally loads) and creates `mods/My mod/` with `patch.bps`,
   holding only your changes, and a `mod.ini`. Add `--ips` to the end to
   make `patch.ips` instead.
3. Fill in `mod.ini` (above), which is what Settings > Mods shows.

To share a mod, share its folder. It contains none of the original game,
only your changes.

## Data files

`ProjectPollyanna --export-data "My data"` writes all of these from your
ROM (with the mods you have on), ready to edit. Put the ones you change in
your mod's folder. A file only needs what you change: an entry left as it
is in the original game is ignored, so two mods can change different
things in the same file and both apply. If any file has a mistake (an
unknown field, a number out of range, a name that's too long), the mod is
not applied at all and Settings > Mods shows the file and line; the
console says what is wrong with every line.

The data files are for EarthBound Beginnings (US).

### enemies.txt and items.txt

One block per enemy or item, by number, with each value by name:

```ini
[enemy 48]
name = Megapede
hp = 40
exp = 25
money = 8

[item 2]
cost = 80
```

- **Enemies:** `hp`, `pp`, `offense` and `defense` are 0-1023; `fight`,
  `speed`, `wisdom`, `strength`, `force`, `item` (what it drops),
  `status`, `flags` and `action1` to `action8` are 0-255; `exp` and `money`
  are 0-65535. The others are packed fields of the disassembly's
  `enemy_struct` (`tools/disasm/src/global/enemy_stats.asm`).
- **Items:** `cost` is 0-65535; `users` is who can use it, adding up 1
  Ninten, 2 Ana, 4 Lloyd, 8 Teddy, 16 Pippi and 32 EVE; `data` is an
  equipment item's power; `key` 1 means it can't be dropped or sold;
  `food` 1 marks food. `field_action` and `battle_action` are the
  disassembly's (`items.asm`).
- **Names** can be as long as the original name, no longer.

### battles.txt, psi.txt, growth.txt and characters.txt

The same kind of file, for the rest of the game's tables. The export puts
a comment after each heading to read it by (a group's enemies, a
character's name).

- **`battles.txt`**, `[battle n]`: a battle group, the enemies that fight
  together. `enemy1` to `enemy4` are numbers from enemies.txt (255 = none)
  and `letter1` to `letter4` the letter after each name (0 none, 1 A, 2 B,
  ...); `music` and `palette` set the battle music and backdrop colours.
  The places you walk choose groups by these numbers, so changing a group
  changes who you meet there. `position` and `encounter` are the
  disassembly's (`battles.asm`).
- **`psi.txt`**, `[psi n]`: each PSI power's `name`, `cost` in PP, and
  `ninten_level` and `ana_level`, the level past which each learns it (255
  = never). The actions are the disassembly's (`psi_data.asm`).
- **`growth.txt`**, `[growth n]` (1 Ninten, 2 Ana, 3 Lloyd, 4 Teddy, 5
  Pippi, 6 EVE, 7 Flying Man): the growth of `fight`, `speed`, `wisdom`,
  `strength` and `force` at each level up, and `exp`, how fast they level
  (the disassembly gives the rate as 256 / `exp`). `pp_level` and `arg1`
  are the disassembly's (`character_rates.asm`).
- **`characters.txt`**, `[character n]` (the same numbers from 1): what
  each character has when they join: `max_hp`, `hp`, `max_pp`, `pp`,
  `offense`, `defense`, the five stats, `level`, `item1` to `item8`
  (numbers from items.txt, 0 = none), `weapon`, `coin`, `ring` and
  `pendant`. It applies to games started with the mod on; a game already
  under way keeps its own.

### text.txt

The game's dialogue, each message under a `[number NAME]` heading
(either one is enough), written line by line as the game shows it:

```
[4 MYHOME_JUICE]
*{nintenName}, here's
 some juice.
{pause}*You are thirsty,
 aren't you?
```

- Battle messages are here too: the ones named `B_`, such as `B_APPROACH`
  ("... draws near!") and `B_YOU_WIN`. The battle box's lines hold 22
  characters as well.
- A line of a dialogue box holds 22 characters (a name like
  `{nintenName}` takes as many as the name has); a longer line runs over
  the box's edge.
- `*` starts a speaker's line, `#` is the "..." character and `>` the
  arrow.
- `{pause}` waits for a button, `{wait}` waits and then clears the box.
- `{playerName}`, `{nintenName}`, `{anaName}`, `{lloydName}`,
  `{teddyName}`, `{favFood}`, `{item}`, `{price}`, `{currentCash}` and the
  others in the exported file print names and numbers.
- `{br}` is an extra line break, and `{end}` at the very end leaves out the
  last one (the game shows a message's lines with a break after each).
- `{XX}` (two hex digits) is the game's character XX; `{goto XXXX}` and
  the other commands in the exported file are the game's own, kept as
  they are.

A message may be longer than the original: changed messages are put in
the ROM's unused space, which has room for about 45,000 characters of
changed dialogue in all.

### graphics/

`chr_00.png` to `chr_1F.png`: each is one 8 KB bank of the game's tile
graphics, 128 x 256 pixels, as 512 tiles of 8 x 8 (16 to a row). They use
four greys from black to white; the game colours them with its palettes
when it draws them. Any picture editor works: other colours are read as
the nearest grey by brightness, and transparent pixels as black. Banks
$10-$19 hold the dialogue and $1C-$1F are empty, so the export leaves them
out.

### map/

The world is 256 x 256 chunks of 64 x 64 pixels; separate maps (towns,
buildings, caves) are parts of it.

- **`chunks.txt`**: the world, a row of 256 chunk numbers (hex) per line,
  rows 32-255. A chunk is 00-3F from its sector's first tileset, 40-7F from
  its second; 80 and up take it from the save (doors that open and close).
- **`sectors.txt`**: the world in sectors of 4 x 4 chunks, 64 per line,
  each `palette/area/tileset1/tileset2` (hex, 00-3F). Sectors with another
  palette are another map; the area sets the music and enemies.
- **`tilesets.txt`**: what the chunks and metatiles of tilesets 00-1F are
  made of. `chunk XX` lists its 4 x 4 cells as `metatile/palette`, and
  `metatile XX` its 4 tiles (top left, top right, bottom left, bottom right)
  from the tileset's graphics, then `/` and how it is walked on: 00 is open
  ground and 10 is solid; the other values are the game's own (walls on one
  side, doors, stairs, counters), so copy one from a metatile that behaves
  the way you want.
- **`palettes.txt`**: the map palettes 00-1F that sectors.txt names, each 4
  palettes of 4 NES colours (hex 00-3F). Numbers above 3F are the game's own
  (some colours change as the story goes on); leave those as they are.

To see the map the files describe, `tools/map_preview.py` (in the source,
with Python, Pillow and numpy) draws it as a picture:

```sh
ProjectPollyanna --export-data "My data"
python tools/map_preview.py "My data" world.png
python tools/map_preview.py "My data" room.png --area 6 46 13 51 --grid
```

The first draws the whole world at a quarter of its size (a chunk is 16 x
16 pixels: pixel x, y is chunk column x / 16, row y / 16 + 32). `--area`
draws chunk columns and rows (as chunks.txt numbers them) at full size, and
`--grid` outlines each chunk, with sectors in magenta. Export with your mod
turned on to see its changes. The picture is only for looking at; the game
doesn't read it.

### music/

Your own music in place of the game's: put `.ogg`, `.mp3` or `.wav` files
in a `music` folder in your mod, each named after the song it replaces, by
number (`1F.ogg`), by name (`Level_Up.mp3`) or both (`1F Level_Up.wav`).
The export's `music/music.txt` lists every song. While the game plays a
song, its file plays instead and loops; the sound effects play over it as
usual, and the game's own song comes back when the next one has no file.
The Music volume setting applies to it.

A short song the game plays once (Level Up, Recovery, a fanfare) is played
for as long as the game's own would last, so a longer file is cut off and
a shorter one leaves silence.

In `music/music.txt` (lines starting with `#` are ignored):

```
Home = 12.5            # at the end, loop back to 12.5 seconds
Mt_Itoi = 8 95.25      # loop from 95.25 seconds back to 8
volume = 0.8           # all of this mod's songs (1 = as they are)
```

With several mods on, a later mod's file for a song wins.

## Changing the game's data from a script

A script can read the same data at any time, and change it while it loads
(in the main body of `main.lua`, not in an event; the game reads its data
as it plays):

| Function | Does |
|---|---|
| `game.enemy(n)` / `game.item(n)` | A table of the enemy's or item's values, the names enemies.txt and items.txt use, and `name`. |
| `game.set_enemy(n, t)` / `game.set_item(n, t)` | Sets the values in table `t`, for example `game.set_enemy(48, { hp = 40, name = "Megapede" })`. |
| `game.group(n)` / `game.psi(n)` / `game.growth(n)` / `game.character(n)` | The same for battles.txt, psi.txt, growth.txt and characters.txt. |
| `game.set_group(n, t)` / `game.set_psi(n, t)` / `game.set_growth(n, t)` / `game.set_character(n, t)` | Sets their values, for example `game.set_group(5, { enemy1 = 44 })`. |
| `game.text(m)` / `game.set_text(m, s)` | A message (by number or name) as text.txt writes it; sets a new one. |
| `game.tile(bank, n)` / `game.set_tile(bank, n, t)` | Tile n (0-511) of graphics bank 0-31 as 64 pixels of 0-3, row by row. |
| `game.chunk(x, y)` / `game.set_chunk(x, y, c)` | The map's chunk at chunk column x (0-255), row y (32-255). |

A bad value stops the script with an error that says why.

Two complete examples are in `examples/mods`; copy a folder into `mods` to
try it:

- [Tougher start](../examples/mods/Tougher%20start) is made only of data
  files: stronger early enemies, cheaper food and two new lines of text.
- [Visible enemies](../examples/mods/Visible%20enemies) is a script: random
  battles become enemies on the map that chase you. Read `main.lua` as a
  starting point.

## How scripts run

The script runs once when the game starts. It sets things up and tells
the game which events it wants with `game.on`. After that, the game calls
those functions as things happen.

```lua
game.on("battle_end", function(group, result)
  if result == "won" then
    game.set_money(game.money() + 10)
  end
end)
```

Scripts are sandboxed: they can't read or write files, run programs or use
the network, so a downloaded mod can't harm your computer. A script stuck
in an endless loop is stopped with an error instead of freezing the game.
Each mod has its own global variables.

Positions are in **pixels on the world map**. The party's position is the
point under its feet; one map cell is 16 by 16 pixels.

## Events

| Event | Arguments | Return |
|---|---|---|
| `frame` | | Called 60 times a second while the party can walk freely (not in menus, text, battles or scenes). |
| `step` | | Called every step (about 4 times a second), even while standing still. |
| `area` | area number | A new area was entered (a door, stairs or teleport). |
| `encounter` | enemy group | The game rolled a random battle. Return `false` to cancel it, or another group number to fight that instead. |
| `battle_start` | enemy group | A battle is starting. |
| `battle_end` | enemy group, `"won"` or `"lost"` | A battle ended. (Running away counts as `"won"`.) |
| `enemy_defeated` | enemy id, exp, money | An enemy was defeated. Return new exp and money values to change them, or nothing to keep them. |
| `touch` | actor | The party touched one of the mod's actors (checked every step). |
| `reset` | | The game went back to the title screen. Actors are already gone. |

## Functions

### The party and the map

| Function | Does |
|---|---|
| `game.party()` | The party's position: `x, y`. |
| `game.area()` | The current area number. |
| `game.walkable(x, y)` | `true` if the map cell at that position can be walked on. |

### Doing things

| Function | Does |
|---|---|
| `game.battle(group)` | Starts a battle with that enemy group (1-255) at the next step the party walks freely. |
| `game.message(text)` | Shows a dialogue box with the text at the next free step; the player closes it as usual. Lines wrap by themselves; `"\n"` starts a new one. English letters, digits and common punctuation. |
| `game.flag(n)` / `game.set_flag(n, on)` | Reads or sets one of the game's 256 event flags. |
| `game.money()` / `game.set_money(n)` | The cash on hand (0-65535). |
| `game.read(address)` / `game.write(address, value)` | One byte of the game's memory: RAM `$0000`-`$07FF` or the cartridge RAM `$6000`-`$7FFF` (the save data, objects and flags). For what the API doesn't cover; addresses are in the [disassembly](https://github.com/Nathan-R-Og/mother). |

### Sprites and actors

An **actor** is something a mod draws on the map: an enemy, a person, an
item. It's drawn above the ground and below windows and the game's own
characters.

| Function | Does |
|---|---|
| `game.sprite(file, frame_w, frame_h)` | Loads a PNG from the mod's folder as a sheet of frames (left to right, top to bottom). Returns a sprite (with `width`, `height` and `frames`). |
| `game.enemy_sprite(group, scale)` | The first enemy of a battle group as the game draws it in battle (from the player's own ROM), at full size or `0.5`. `nil` if the group shows no enemy. |
| `game.spawn{ x=, y=, sprite=, ... }` | Puts an actor on the map in the current area and returns it. |
| `game.actors()` | A list of every mod's actors. |

An actor is a Lua table. Change its fields at any time:

| Field | Meaning |
|---|---|
| `x`, `y` | Position (the point under its feet). |
| `sprite` | The sprite it shows. |
| `frame` | Which frame of the sprite (1 = first). |
| `flip` | `true` to mirror it left to right. |
| `visible` | `false` to hide it. |
| `area` | The area it belongs to (set when spawned); it's only drawn and touched there. |
| `actor:remove()` | Takes it off the map. |

Add your own fields as you like (the example keeps an enemy's battle in
`actor.group`).

## Tips

- Use Lua's own `math.random` for randomness. The game's random numbers are
  left alone, so a mod doesn't change what the game would have rolled.
- Actors disappear on a reset; remove your own when the area changes if
  they shouldn't come back (see the example).
- Turn your mod off and on under Settings > Mods to reload it (restart the
  game).
