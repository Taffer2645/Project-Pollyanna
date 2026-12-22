<h1 align="center">
  <img src="docs/logo.png" width="600" alt="Project Pollyanna">
</h1>

<p align="center">
  <b>MOTHER / EarthBound Beginnings</b>, on PC and Android.
</p>

<p align="center">
  <img src="docs/screenshots/widescreen.png" alt="Reindeer in 21:9 widescreen">
</p>

<p align="center">
  <a href="#features">Features</a> ·
  <a href="#getting-started">Getting started</a> ·
  <a href="#controls">Controls</a> ·
  <a href="#mods">Mods</a> ·
  <a href="#building">Building</a> ·
  <a href="docs/SETTINGS.md">Settings guide</a>
</p>

Project Pollyanna is a port of MOTHER, the 1989 NES game known in the West
as EarthBound Beginnings, to Windows, Linux, macOS and Android. The whole
game is playable, from the intro to the credits.

It isn't an emulator: the game's code has been rewritten in C to run
directly on modern systems, following the fan-made
[mother-main disassembly](https://github.com/Nathan-R-Og/mother). It plays
like the original, but in widescreen, and you can turn on extras borrowed
from EarthBound: enemies you can see on the map, HP that rolls down, item
storage over the phone and more.

**You need your own ROM of the game** (a copy of it as a `.nes` file). None
of the game's data is in this repository or the downloads: the port reads
it from your ROM each time it starts. See [Supported ROMs](#supported-roms).

> [!NOTE]
> **Made with AI.** This project was built entirely with an AI coding
> assistant ([Claude Code](https://claude.com/claude-code)), directed and
> play-tested by a person. There will be bugs, so please
> [report any you find](../../issues/new/choose).

<p align="center">
  <img src="docs/screenshots/battle.png" height="220" alt="A battle against Starmen">
  <img src="docs/screenshots/magicant.png" height="220" alt="Magicant">
  <br>
  <img src="docs/screenshots/graveyard.png" height="220" alt="The graveyard">
  <img src="docs/screenshots/settings.png" height="220" alt="The EarthBound Features page in Settings">
</p>

## Features

Anything that changes how the game plays is off until you turn it on. The
[settings guide](docs/SETTINGS.md) explains every option.

<table>
  <tr>
    <td align="center"><img src="docs/screenshots/enemies.png" width="400" alt="UFOs, an eagle, a hippie and a stump near Ninten and Lloyd"><br><b>Visible enemies</b>: see them coming, or sneak up on them</td>
    <td align="center"><img src="docs/screenshots/rolling.gif" width="400" alt="Lloyd's HP rolling down after big hits, then up again as Ninten heals him"><br><b>Rolling HP</b>: heal before it reaches 0</td>
  </tr>
  <tr>
    <td align="center"><img src="docs/screenshots/map.png" width="400" alt="The new map of Reindeer"><br><b>New map</b>: works nearly everywhere, even indoors</td>
    <td align="center"><img src="docs/screenshots/phone.png" width="400" alt="Who would you like to call? Dad or Minnie"><br><b>Phone storage</b>: call Minnie to store items or get them back</td>
  </tr>
  <tr>
    <td align="center" colspan="2"><img src="docs/screenshots/second_screen.png" width="820" alt="Merrysville, and the second screen's map of it"><br><b>Second screen</b>: a live map, stats and items on another monitor,<br>or on the other screen of a dual-screen Android handheld</td>
  </tr>
</table>

**More from EarthBound** (in Settings > Gameplay > EarthBound Features)

- Beat weak enemies at once, without a battle.
- Talk to people and check things with one button.
- See what equipment will do before you buy it.
- Take equipment off without swapping it for something else.
- Pass new items to whoever has room when someone's Goods are full.
- Pick from preset names for the party.

**Gameplay**

- Autosave in new areas, after battles and every five minutes.
- Have more random battles, fewer or none, and more or less EXP and money.
- Speed up battles, with much less waiting between moves.
- Buy several of an item at once.
- Have Ana, Lloyd and Teddy join close to Ninten's level.

**Picture and sound**

- Widescreen, or any shape from 4:3 (an old TV) to 21:9 (an ultrawide
  monitor).
- Filters that make it look like an old TV or a handheld, and a choice of
  colours.
- Smoother scrolling as you walk, on screens faster than 60 Hz.
- No sprite flicker, if you'd rather not have it.
- Stereo, and drums that keep playing in menus.

**Controls and accessibility**

- Play with a keyboard, gamepad, touchscreen or mouse, with rumble,
  fast-forward and buttons you can change.
- Turn down the flashing, turn off screen shake, use colour-blind filters,
  or tap to run instead of holding the button.

## Getting started

### 1. Get the port

Download it from [Releases](../../releases). If nothing is there yet, you
can [build it yourself](#building).

| System | Download | Runs on |
|---|---|---|
| Windows | `ProjectPollyanna-windows-x64.zip` | 64-bit Windows |
| Linux | `ProjectPollyanna-linux-x64.tar.gz` | 64-bit Ubuntu 22.04, or anything as recent |
| macOS | `ProjectPollyanna-macos.tar.gz` | macOS 11 or later, Apple Silicon or Intel |
| Android | `ProjectPollyanna-android.apk` | Android 5.0 or later |

On a computer, unpack it into a folder of its own. On Android, open the
`.apk` to install it.

<details>
<summary>If your system won't open it</summary>

The downloads aren't signed, so your system may not trust them the first
time.

- **Windows**: choose **More info**, then **Run anyway**.
- **macOS**: go to **System Settings > Privacy & Security** and choose
  **Open Anyway**.
- **Android**: allow your browser or file manager to install apps when it
  asks.

</details>

### 2. Add your ROM

- **On a computer**, put your `.nes` file in the same folder as the
  program. The name doesn't matter. If the port can't find a ROM it can
  use, it asks you to choose one, and remembers it.
- **On Android**, the app asks you to choose the file the first time, and
  keeps its own copy.

### 3. Play

Open **ProjectPollyanna** and play. When you want to turn on some extras,
open Settings:

- **Keyboard**: Esc, at any time.
- **Gamepad**: Select on the title screen or the file select. In a game,
  choose **Setup** in the command menu.
- **Android**: Back, or the SETTINGS button on the screen.

### Your save

On a computer, your save is `pollyanna.srm`, next to the program, and your
settings are in `pollyanna.ini`. To carry on from an emulator, copy its save
file (it ends in `.srm`) next to the program and rename it `pollyanna.srm`
before you start.

On Android, both are kept inside the app. Updating the app keeps them;
uninstalling it deletes them.

### Supported ROMs

The US release, the US prototype, EarthBound Zero and the Japanese MOTHER
all work.

<details>
<summary>The exact versions</summary>

An MD5 is a file's fingerprint; you only need it if your ROM isn't accepted.
Yours may differ if its header (the first few bytes, which describe the
cartridge) is missing or wrong. That's fine: the port checks the rest.

| ROM | MD5 |
|---|---|
| EarthBound Beginnings (USA, Europe) (Virtual Console), NES 2.0 | `54387b6e68142d69083a38b437196450` |
| US prototype, iNES | `5bacf7ba94c539a1caf623dbe12059a3` |
| Earthbound Zero (P) (H) | `c38b1cd33c0846528319b8dbf0692f94` |
| MOTHER (Japan), iNES | `bf1e0bc9c390fdbb2b3ca22d784db7d2` |
| MOTHER (Japan) (Virtual Console) | `68f319a580eaded6b4fa73921bad6901` |

</details>

<details>
<summary>Playing MOTHER (Japan)</summary>

On a computer, put it in the program's folder instead of a US ROM. If
you've already played another version, set `rom = ...` in `pollyanna.ini` to
its file name. On Android, choose it when the app first asks.

A few things are different:

- Settings is in Japanese.
- B shows the party's stats, and Start and Select do nothing on the map.
  There's no running unless you turn it on under Settings > Gameplay >
  Running; then hold Start or Select.
- There's no Setup command, so the gamepad's top button (Y on Xbox) opens
  Settings.
- Some extras are only for the US version; the settings guide
  [lists them](docs/SETTINGS.md#mother-japan).

There's more in [docs/JAPANESE.md](docs/JAPANESE.md).

</details>

## Controls

| Action | Keyboard | Gamepad |
|---|---|---|
| Move | Arrow keys or WASD | D-pad or left stick |
| A: confirm, open the command menu | X or Enter | Bottom button (A on Xbox) |
| B: cancel, hold to run | Z or Backspace | Right button (B on Xbox) |
| Start: map (outdoors) | Space | Start |
| Select: party stats | Tab or Right Shift | Select / Back |
| Talk or check (once **Talk button** is on) | C | Left shoulder button |
| Fast-forward (hold) | `` ` `` | Right trigger |
| Fullscreen | F11 | |
| Settings | Esc | See [Play](#3-play) |

You can change the keys and buttons under **Settings > Controls**. While
you're in a game, **Settings > Gameplay** also lets you choose what B, Start
and Select do.

### Playing with touch or a mouse

You can play the whole game without a keyboard or a gamepad.

- **Walk**: tap or click where you want to go, and the party finds its way
  there. Hold and drag, and they follow.
- **Talk or check**: tap a person or a thing.
- **Go inside**: tap a door or stairs.
- **Menus, shops and battles**: tap a choice. Tap outside the windows, or
  right-click, to go back.
- **Messages**: tap to go on.

Once you play this way, three buttons show along the top: MENU (the command
menu), SETTINGS and TURBO (fast-forward).

Android also has an on-screen D-pad and buttons. They hide when you use a
gamepad; **Settings > Controls > Touch controls** can keep them on, or turn
them off.

## Mods

Mods work in the Windows, Linux and macOS versions. To add one:

1. Put it in a folder called `mods`, next to the program.
2. Turn it on under **Settings > Mods**.
3. Restart the game.

A mod can be a `.bps` or `.ips` patch, or a folder with changed data, music
or scripts in it. Your ROM file is never changed. Mods aren't made to go
together, so it's safest to use one at a time.

Two big ones are known to work:

- **MOTHER 25th Anniversary Edition**: new graphics and rebalanced battles.
  Leave Encounters, EXP and Money on Normal to play it as its author meant.
  ([Notes](docs/MOD_NOTES.md))
- **MOTHER Restored**: a new translation and restored graphics.
  ([Notes](docs/MOTHER_RESTORED.md))

**Making your own** doesn't need a ROM editor. The port can write out the US
game's enemies, items, battles, dialogue, graphics and map as files you can
open and edit. You can also replace the music, and add new mechanics with
Lua scripts. The [modding guide](docs/MODDING.md) shows how, and there are
[examples](examples/mods) to start from.

**Translating** Settings and the port's other text takes one text file per
language. See the [translation guide](docs/TRANSLATING.md).

## Building

You need Git, CMake 3.22 or later, and the tools for your system. SDL3 and
the other libraries are downloaded for you.

| System | You also need | Command |
|---|---|---|
| Windows | Visual Studio 2022 Build Tools (C++), Ninja | `build.cmd` |
| Linux | A C compiler and the packages listed in [`build-linux.sh`](build-linux.sh) | `./build-linux.sh` |
| macOS | Xcode command line tools | `cmake -S . -B build && cmake --build build` |
| Android | JDK 17, and the Android SDK with its NDK and CMake 3.22.1 | `cd android && ./gradlew assembleRelease` |

The program ends up in `build/bin`, and the Android app in
`android/app/build/outputs/apk/release`.

For working on the code, see [docs/DEVELOPING.md](docs/DEVELOPING.md). For
what to try on real devices, see [docs/TESTING.md](docs/TESTING.md).

## Credits

- [mother-main](https://github.com/Nathan-R-Og/mother) by Nathan-R-Og and
  contributors: the disassembly this port is based on. The port uses its
  label names, their addresses in each ROM (`src/generated/`) and its kana
  table. The disassembly itself isn't included.
- [Phase Distorter](https://github.com/TheRunaway5/phase-distorter) by
  TheRunaway5 (MIT licence), a native port of EarthBound, and the EarthBound
  disassembly: the references for how Visible enemies and Rolling HP behave.
  No code is copied from them.
- [Lola Retro](https://github.com/zoran123456/lola-retro) by Zoki (MIT
  licence): the CRT filter and TV signals. Its shaders are in
  `third_party/lola-retro`.
- [SDL3](https://libsdl.org/) (zlib licence), including its Android Java
  files in `android/`.
- [Lua](https://www.lua.org/) 5.4 (MIT licence), for mods' scripts.
- [dr_wav and dr_mp3](https://github.com/mackron/dr_libs) by David Reid
  (public domain or MIT-0) and [stb_vorbis](https://github.com/nothings/stb)
  by Sean Barrett (public domain or MIT), for mods' music.
- MOTHER Restored by pancakes, with Tomato's MOTHER 1+2 fan translation and
  Easy Ring design. It's supported as a mod; its patch isn't included and
  comes from [Romhacking.net](https://www.romhacking.net/).
- The Earth in the icon and logo is from MOTHER's 1989 box art, which is in
  the public domain on
  [Wikimedia Commons](https://commons.wikimedia.org/wiki/File:MOTHER_1989_Boxart_(Nintendo).png):
  it's NASA's Blue Marble photo, upside down. The lettering is Poster Gothic
  ATF, the typeface used in MOTHER's logo.

## Legal

This is a free fan project and is not for sale. It includes none of the
game's data (graphics, music, text or maps); all of that comes from your own
legally obtained copy. Please don't ask for ROMs or share them.

Project Pollyanna's own code is under the [MIT licence](LICENSE). The
libraries listed in Credits keep their own licences.

MOTHER and EarthBound are trademarks of Nintendo. This project is not
affiliated with or endorsed by Nintendo, Ape, HAL Laboratory or Shigesato
Itoi.
