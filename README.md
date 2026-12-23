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

Project Pollyanna lets you play MOTHER, the 1989 NES game known in the West as
EarthBound Beginnings, on Windows, Linux, macOS and Android. The whole game is
playable, from the intro to the credits.

It's a port, not an emulator. An emulator pretends to be the old console so it
can run the original game. Here, the game's code has been rewritten in C to run
directly on modern systems, using a
[fan-made breakdown of the original code](https://github.com/Nathan-R-Og/mother)
as the guide. It plays like the original, but in widescreen. You can also turn
on extras borrowed from EarthBound: enemies you can see on the map, HP that
rolls down, item storage over the phone and more.

**You need your own ROM of the game**, which is a copy of the game as a `.nes`
file. The downloads don't include any of the game's data. The port reads it
from your ROM each time it starts. See [Supported ROMs](#supported-roms) for
the versions that work.

> [!NOTE]
> **Made with AI.** This project was built entirely with an AI coding
> assistant ([Claude Code](https://claude.com/claude-code)), directed and
> play-tested by a person. There will be bugs, so please
> [report any you find](../../issues/new/choose).

## Features

Anything that changes how the game plays is off until you turn it on, so you
can play the original game or add as much as you like. The
[settings guide](docs/SETTINGS.md) explains every option.

<table>
  <tr>
    <td align="center"><img src="docs/screenshots/enemies.png" width="400" alt="UFOs, an eagle, a hippie and a stump near Ninten and Lloyd"><br><b>Visible enemies</b>: see them coming, or sneak up on them</td>
    <td align="center"><img src="docs/screenshots/rolling.gif" width="400" alt="Lloyd's HP rolling down after big hits, then up again as Ninten heals him"><br><b>Rolling HP</b>: heal before it reaches 0</td>
  </tr>
</table>

**More from EarthBound** (in Settings > Gameplay > EarthBound Features)

- Beat weak enemies instantly, without going into a battle.
- Call Minnie to store items or get them back.
- Talk to people and check things with one button, instead of using the menu.
- See how a piece of equipment will change your stats before you buy it.
- Take equipment off without having to swap it for something else.
- When someone's Goods are full, pass new items to whoever has room.
- Pick from preset names for the party.

**Gameplay**

- Use a new, more detailed map that works nearly everywhere, even indoors.
- Let the game save for you in new areas, after battles and every five minutes.
- Choose how often random battles happen, or turn them off, and earn more or
  less EXP and money.
- Speed up battles, with much less waiting between moves.
- Buy several of the same item at once.
- Have Ana, Lloyd and Teddy join you close to Ninten's level, so they don't
  have to catch up.

**Picture and sound**

- Play in widescreen, or in any shape from 4:3 (an old TV) to 21:9 (an
  extra-wide monitor).
- See a live map, stats and items on a second monitor, or on the other screen
  of a dual-screen Android handheld.
- Make the game look like it's on an old TV or a handheld, and choose its
  colours.
- Get smoother scrolling as you walk, if your screen is faster than 60 Hz.
- Stop characters from flickering when there are a lot of them on screen.
- Hear the music in stereo, and keep the drums playing while menus are open.

**Controls and accessibility**

- Play with a keyboard, gamepad, touchscreen or mouse. You can change the
  buttons, turn on rumble and fast-forward through slow parts.
- Turn down the flashing, turn off screen shake, use filters for colour
  blindness, or press once to run instead of holding the button.

## Getting started

### 1. Get the port

Go to [Releases](../../releases) and download the file for your system. If
you'd rather make it from the source code, see [Building](#building).

| System | Download | Runs on |
|---|---|---|
| Windows | `ProjectPollyanna-windows-x64.zip` | 64-bit Windows |
| Linux | `ProjectPollyanna-linux-x64.tar.gz` | 64-bit Ubuntu 22.04, or anything as recent |
| macOS | `ProjectPollyanna-macos.tar.gz` | macOS 11 or later, Apple Silicon or Intel |
| Android | `ProjectPollyanna-android.apk` | Android 5.0 or later |

- **On a computer**, unpack the download into a folder of its own. The game
  keeps your save and settings in that folder.
- **On Android**, open the `.apk` file to install the app.

<details>
<summary>If your system won't open it</summary>

Your system may show a warning the first time you open the game. That's because
the downloads don't come from a developer registered with Microsoft, Apple or
Google. To open it anyway:

- **Windows**: choose **More info**, then **Run anyway**.
- **macOS**: go to **System Settings > Privacy & Security** and choose
  **Open Anyway**.
- **Android**: allow your browser or file manager to install apps when it
  asks.

</details>

### 2. Add your ROM

- **On a computer**, put your `.nes` file in the same folder as the program.
  It doesn't matter what the file is called. If the game can't find a ROM that
  works, it asks you to choose one and remembers it for next time.
- **On Android**, the app asks you to choose the file the first time you open
  it. It keeps its own copy, so you only have to do this once.

### 3. Play

Open **ProjectPollyanna** and play. If you'd like to turn on some extras, open
Settings:

- **Keyboard**: press Esc at any time.
- **Gamepad**: press Select on the title screen or the file select screen. Once
  you're in a game, choose **Setup** in the command menu.
- **Android**: use Back, or tap the SETTINGS button on the screen.

### Your save

**On a computer**, your save is a file called `pollyanna.srm`, next to the
program. Your settings are in `pollyanna.ini`. Back up both if you want to keep
them safe.

If you've been playing in an emulator, you can carry on from where you were:

1. Find the emulator's save file. Its name ends in `.srm`.
2. Copy it into the same folder as the program.
3. Rename the copy `pollyanna.srm`, then start the game.

**On Android**, your save and settings are kept inside the app. They stay when
you update the app, but uninstalling it deletes them.

### Supported ROMs

You can use the US release, the US prototype, EarthBound Zero or the original
Japanese MOTHER.

<details>
<summary>The exact versions</summary>

You only need this if the game doesn't accept your ROM. An MD5 is a code worked
out from a file's contents, like a fingerprint, so you can use it to check
exactly which version you have.

Your ROM's MD5 may be different if its header is missing or wrong. The header is
a few bytes at the start of the file that describe the cartridge. That's fine,
because the port checks the rest of the file.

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

**On a computer**, put the Japanese ROM in the program's folder instead of a US
one. If you've already played another version, open `pollyanna.ini` in a text
editor and set `rom = ...` to the Japanese ROM's file name.

**On Android**, choose the Japanese ROM when the app first asks for one.

A few things are different in this version:

- Settings is in Japanese.
- B shows the party's stats, and Start and Select do nothing on the map.
- There's no running unless you turn it on under Settings > Gameplay > Running.
  Then you hold Start or Select to run.
- There's no Setup command, so on a gamepad you open Settings with the top
  button (Y on an Xbox controller).
- Some extras only work in the US version. The settings guide
  [lists them](docs/SETTINGS.md#mother-japan).

[MOTHER (Japan)](docs/JAPANESE.md) has more about this version and how it was
tested.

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

You can change any of these keys and buttons under **Settings > Controls**.
Once you're in a game, you can also choose what B, Start and Select do, under
**Settings > Gameplay**.

### Playing with touch or a mouse

You can play the whole game by tapping or clicking, without a keyboard or a
gamepad.

- **Walk**: tap or click where you want to go, and the party finds its own way
  there. To keep them walking, hold and drag, and they follow.
- **Talk or check**: tap a person or a thing.
- **Go inside**: tap a door or some stairs.
- **Menus, shops and battles**: tap the choice you want. To go back, tap outside
  the windows or right-click.
- **Messages**: tap to continue.

Once you start playing this way, three buttons appear along the top of the
screen: MENU opens the command menu, SETTINGS opens Settings, and TURBO
fast-forwards.

Android also has a D-pad and buttons on the screen. They hide when you use a
gamepad. If you'd like them always on or always off, change
**Settings > Controls > Touch controls**.

## Mods

Mods are changes to the game made by fans, such as new graphics, a new
translation or harder battles. They work in the Windows, Linux and macOS
versions. To add one:

1. Make a folder called `mods` next to the program, and put the mod in it.
2. Turn the mod on under **Settings > Mods**.
3. Restart the game.

A mod can be a patch, which is a single file ending in `.bps` or `.ips`. It can
also be a folder with changed data, music or scripts in it. Mods never change
your ROM file. Most mods aren't made to work together, so it's safest to use one
at a time.

Two big ones are known to work:

- **MOTHER 25th Anniversary Edition** has new graphics and rebalanced battles.
  To play it as its author meant, leave Encounters, EXP and Money on Normal.
  ([More about this mod](docs/MOD_NOTES.md))
- **MOTHER Restored** has a new translation and restored graphics.
  ([More about this mod](docs/MOTHER_RESTORED.md))

**Making your own** doesn't take any special tools. The port can save the US
game's enemies, items, battles, dialogue, graphics and map as ordinary files
that you can open and change. You can also replace the music, and add new
features by writing scripts in a language called Lua. The
[modding guide](docs/MODDING.md) shows you how, and there are
[examples](examples/mods) to start from.

**Translating** Settings and the other text the port adds only takes one text
file per language. See the [translation guide](docs/TRANSLATING.md).

## Building

You only need this section if you want to make the program from its source code.
To just play the game, use the [downloads](../../releases).

You need Git, CMake 3.22 or later, and the tools for your system. SDL3 and the
other libraries are downloaded for you.

| System | You also need | Command |
|---|---|---|
| Windows | Visual Studio 2022 Build Tools (C++), Ninja | `build.cmd` |
| Linux | A C compiler and the packages listed in [`build-linux.sh`](build-linux.sh) | `./build-linux.sh` |
| macOS | Xcode command line tools | `cmake -S . -B build && cmake --build build` |
| Android | JDK 17, and the Android SDK with its NDK and CMake 3.22.1 | `cd android && ./gradlew assembleRelease` |

The program ends up in `build/bin`, and the Android app in
`android/app/build/outputs/apk/release`.

If you want to work on the code, see [docs/DEVELOPING.md](docs/DEVELOPING.md).
For a list of things to try on real devices, see
[docs/TESTING.md](docs/TESTING.md).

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
- RetroArch's [libretro-common](https://github.com/libretro/libretro-common)
  (MIT licence): the Enhanced tone is rebuilt from its audio filters.
- MOTHER Restored by pancakes, with Tomato's MOTHER 1+2 fan translation and
  Easy Ring design. It's supported as a mod; its patch isn't included and
  comes from [Romhacking.net](https://www.romhacking.net/).
- The Earth in the icon and logo is from MOTHER's 1989 box art, which is in
  the public domain on
  [Wikimedia Commons](https://commons.wikimedia.org/wiki/File:MOTHER_1989_Boxart_(Nintendo).png):
  it's NASA's Blue Marble photo, upside down. The lettering is Poster Gothic
  ATF, the typeface used in MOTHER's logo.

## Legal

This is a free fan project and is not for sale. The downloads don't include any
of the game's data (graphics, music, text or maps). All of that comes from your
own legally obtained copy. The screenshots show the game running. Please don't
ask for ROMs or share them.

Project Pollyanna's own code is under the [MIT licence](LICENSE). The
libraries listed in Credits keep their own licences.

MOTHER and EarthBound are trademarks of Nintendo. This project is not
affiliated with or endorsed by Nintendo, Ape, HAL Laboratory or Shigesato
Itoi.
