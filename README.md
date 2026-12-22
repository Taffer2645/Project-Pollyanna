<h1 align="center">
  <img src="docs/logo.png" width="600" alt="Project Pollyanna">
</h1>

<p align="center">
  <b>MOTHER / EarthBound Beginnings</b>, ported to PC and Android.
</p>

<p align="center">
  <img src="docs/screenshots/widescreen.png" alt="Reindeer in 21:9 widescreen">
</p>

Project Pollyanna is a native PC and Android port of MOTHER, the 1989 NES
game released in the West as EarthBound Beginnings. It isn't an emulator:
the game's code has been translated into C from the
[mother-main disassembly](https://github.com/Nathan-R-Og/mother) and runs
on SDL3. It plays just like the original, but without the NES's limits, so
you get widescreen, no sprite flicker and plenty of optional extras.

**You'll need your own ROM of the game.** Nothing from it is included in
this repository or the downloads. The port reads everything it needs from
your ROM each time it starts. The US release, the US prototype, EarthBound
Zero and the original Japanese MOTHER all work; see Supported ROMs under
[Getting started](#getting-started).

> [!NOTE]
> **Made with AI.** This project was built entirely with an AI coding
> assistant ([Claude Code](https://claude.com/claude-code)), directed and
> play-tested by a person. There will be bugs, so please report any you
> find.

<p align="center">
  <img src="docs/screenshots/battle.png" height="240" alt="A battle against Starmen">
  <img src="docs/screenshots/magicant.png" height="240" alt="Magicant">
  <br>
  <img src="docs/screenshots/graveyard.png" height="240" alt="The graveyard">
  <img src="docs/screenshots/settings.png" height="240" alt="The Graphics settings">
</p>

## Features

Anything that changes how the game plays is an option, and it's off until
you turn it on. The [settings guide](docs/SETTINGS.md) covers each one.

- **Gameplay**: autosave, a full map of every area, a choice of how
  running works, adjustable encounter rate, EXP and money, and party
  members who join near your level.
- **EarthBound features**: enemies you can see on the map, a rolling HP
  meter, a Talk button, item storage with Minnie over the phone, instant
  wins against weak enemies, unequipping, buying several items at once, an
  info bar in menus and preset names.
- **Second screen**: on another monitor, or a dual-screen Android
  handheld's other screen: a live map you can drag and zoom, your party's
  stats, melodies and EXP to the next level, and their items and money.
  Items used from there show their messages there too.
- **Graphics**: any aspect ratio from 4:3 to 21:9, pixel-perfect or
  fit-to-window scaling, scanline, CRT, rounded-edge and LCD filters, TV-accurate colours,
  composite video, EarthBound-style window colours, smooth motion on high refresh rate screens, and no
  sprite flicker.
- **Audio**: stereo, softer or richer tone, and drums that keep playing in
  menus.
- **Controls**: remappable keyboard and gamepad, rumble, fast-forward
  and on-screen touch controls.
- **Touch and mouse**: tap or click where you want to go and the party
  walks there; tap people to talk, doors to go in, and menus, shops and
  battles to choose. See [Playing with touch or a mouse](#playing-with-touch-or-a-mouse).
- **Accessibility**: reduced flashing, no screen shake, colour-blind
  filters and toggle running.
- **Mods**: patches, readable data files, replacement music and Lua
  scripts; see [Mods](#mods).
- **Translations**: Settings and the port's own text, from a plain text
  file.

### New in this port

<table>
  <tr>
    <td align="center"><img src="docs/screenshots/enemies.png" width="400" alt="UFOs, a hippie and a stump near Ninten and Lloyd"><br><b>Visible enemies</b>: EarthBound's enemies on the map</td>
    <td align="center"><img src="docs/screenshots/rolling.gif" width="400" alt="Lloyd's HP rolling down after big hits, then up again as Ninten heals him"><br><b>Rolling HP</b>: heal before it reaches 0</td>
  </tr>
  <tr>
    <td align="center"><img src="docs/screenshots/map.png" width="400" alt="The new map of Reindeer"><br><b>Map</b>: every area, drawn from the game</td>
    <td align="center"><img src="docs/screenshots/phone.png" width="400" alt="Who would you like to call? Dad or Minnie"><br><b>Phone storage</b>: Minnie keeps your items</td>
  </tr>
  <tr>
    <td align="center" colspan="2"><img src="docs/screenshots/second_screen.png" width="820" alt="Merrysville, and the second screen's map of it"><br><b>Second screen</b>: a live map, stats and items on another screen</td>
  </tr>
</table>

## Getting started

1. **Get the port.** Download it for Windows, Linux, macOS or Android from
   [Releases](../../releases) (once
   the first one is out), or [build it yourself](#building).
2. **Choose your ROM.** On a computer, put your `.nes` file in the same
   folder as the program, under any name: the port finds it and checks it's
   a supported ROM. If it can't find one, it asks you to pick the file, and
   remembers it.
3. **Play.** Open Settings with **Esc** (or Android's **Back**), or on a
   gamepad with **Select** on the title and file select, and **Setup** in
   the game's command menu.

Your save is kept next to the program in `pollyanna.srm`, the same format
emulators use, so you can carry on from an existing save. Settings are kept
in `pollyanna.ini`.

<details>
<summary>Supported ROMs</summary>

The port recognises a ROM by its contents, so it doesn't matter if the
header is missing or wrong.

| Dump | MD5 |
|---|---|
| EarthBound Beginnings (USA, Europe) (Virtual Console), NES 2.0 | `54387b6e68142d69083a38b437196450` |
| US prototype, iNES | `5bacf7ba94c539a1caf623dbe12059a3` |
| Earthbound Zero (P) (H) | `c38b1cd33c0846528319b8dbf0692f94` |
| MOTHER (Japan), iNES | `bf1e0bc9c390fdbb2b3ca22d784db7d2` |
| MOTHER (Japan) (Virtual Console) | `68f319a580eaded6b4fa73921bad6901` |

To play MOTHER (Japan), pick it the first time you start the port, or set
`rom = ...` in `pollyanna.ini`. The menus switch to Japanese; see
[docs/JAPANESE.md](docs/JAPANESE.md).

</details>

## Controls

| Action | Keyboard | Gamepad |
|---|---|---|
| Move | Arrows / WASD | D-pad / left stick |
| A (confirm) | X / Enter | South button |
| B (cancel) | Z / Backspace | East button |
| Start | Space | Start |
| Select (map) | Tab / Right Shift | Back |
| Talk | C | Left shoulder |
| Fast-forward (hold) | ` | Right trigger |
| Fullscreen | F11 | |
| Settings | Esc (anywhere), or Select on the title and file select | Back on the title and file select |

In a game, Settings is also the game menu's Setup command. MOTHER (Japan)
has no Setup, so there the gamepad's top face button (Y on Xbox) opens it
anywhere. You can change any of these under Settings > Controls.

### Playing with touch or a mouse

You can play the whole game without a keyboard or gamepad:

- **Walk** by tapping or clicking a spot; the party finds its way round
  walls and people. Hold and drag to keep them following.
- **Talk or check** by tapping a person or thing. The party walks up to
  them, across a shop's counter if need be.
- **Go through doors and stairs** by tapping them.
- **Menus, shops, battles and naming**: tap a choice. Tap outside the
  windows to go back (or right-click), and tap to go on through messages.
- **MENU, SETTINGS and TURBO** buttons appear along the top: the game's
  command menu, the port's settings and fast-forward.

On Android the on-screen D-pad and buttons show too; Settings > Controls >
Touch controls keeps them on for good, or turns them off. Any key or
gamepad button takes over at once.

## Mods

Put a mod in a `mods` folder next to the program, turn it on under
Settings > Mods and restart. A mod is a `.bps` or `.ips` patch, or a
folder of readable data files, a patch, a Lua script, or a mix. Your ROM
file is never changed: patches are applied in memory each time the game
starts.

- **MOTHER 25th Anniversary Edition** works, rebalance and all, fitted to
  widescreen ([notes](docs/MOD_NOTES.md)). Leave Encounters, EXP and Money
  on Normal to play a mod's balance as intended.
- **MOTHER Restored** (the fan translation and restored graphics) works
  too ([notes](docs/MOTHER_RESTORED.md)).

**Making mods** needs no ROM editor: `ProjectPollyanna --export-data
"My data"` writes the game's enemies, items, battles, dialogue, graphics,
map and music list as files you can edit, and a `music` folder of
`.ogg`, `.mp3` or `.wav` files replaces songs. Lua scripts add new
mechanics. The [modding guide](docs/MODDING.md) covers all of it, with
[examples](examples/mods).

**Translating** the port's own text (Settings and the second screen) takes
a plain text file per language: see [TRANSLATING.md](docs/TRANSLATING.md).

## Building

SDL3 is downloaded and built automatically.

| Platform | Needs | Command |
|---|---|---|
| Windows | Visual Studio 2022 Build Tools, CMake 3.24+, Ninja, Git | `build.cmd` |
| Linux | C compiler, CMake 3.24+, Git, SDL3's dev packages (see `build-linux.sh`) | `./build-linux.sh` |
| macOS | Xcode command line tools, CMake 3.24+, Git | `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build` |
| Android | Android SDK and NDK | `cd android && ./gradlew assembleRelease` |

The program ends up in `build/bin` (on Android, as an APK).
[docs/DEVELOPING.md](docs/DEVELOPING.md) covers the code layout, symbol
regeneration and headless testing, and [docs/TESTING.md](docs/TESTING.md)
is what to try on real devices.

## Credits

- [mother-main](https://github.com/Nathan-R-Og/mother) by Nathan-R-Og and
  contributors, the disassembly this port is based on. `src/generated/`
  contains its label names and their addresses in each ROM, and the
  Japanese menus use its kana table. The disassembly itself isn't included.
- [Phase Distorter](https://github.com/TheRunaway5/phase-distorter) by
  TheRunaway5 (MIT licence), a native port of EarthBound, and the
  EarthBound disassembly: the references for how Visible enemies and
  Rolling HP behave. No code is copied from them.
- [Lua](https://www.lua.org/) 5.4 (MIT licence) for mod scripts.
- [dr_wav and dr_mp3](https://github.com/mackron/dr_libs) by David Reid
  (public domain or MIT-0) and [stb_vorbis](https://github.com/nothings/stb)
  by Sean Barrett (public domain or MIT), to play mods' music files.
- [Lola Retro](https://github.com/zoran123456/lola-retro) by Zoki (MIT
  licence), the CRT filter. Its shaders are in `third_party/lola-retro`
  and built for the GPU by `tools/lola/make_shaders.py`.
- MOTHER Restored by pancakes, with Tomato's MOTHER 1+2 fan translation and
  Easy Ring design: supported as a mod; its patch is not included and
  comes from [Romhacking.net](https://www.romhacking.net/).
- [SDL3](https://libsdl.org/) (zlib licence), including its Android Java
  files in `android/`.
- The icon and logo use the Earth from MOTHER's 1989 box art, which is in
  the public domain on [Wikimedia Commons](https://commons.wikimedia.org/wiki/File:MOTHER_1989_Boxart_(Nintendo).png):
  it's NASA's Blue Marble photo, upside down. The lettering is set in
  Poster Gothic ATF, the typeface used in MOTHER's logo.

## Legal

Project Pollyanna's own code is under the [MIT licence](LICENSE); the
libraries in Credits keep their own licences. This is a free fan project and is not for sale. None of the game's data
(graphics, music, text or maps) is included; it all comes from your own
legally obtained copy. Please don't ask for ROMs or share them.

MOTHER and EarthBound are trademarks of Nintendo. This project is not
affiliated with or endorsed by Nintendo, Ape, HAL Laboratory or Shigesato
Itoi.
