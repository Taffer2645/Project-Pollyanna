# Developing

This page is for people who want to work on the port's code. If you only want to
play, or to make mods, you don't need any of it: see
[the README](../README.md) or [the modding guide](MODDING.md).

To build the port, see [Building](../README.md#building) in the README.

## Where things are

| Folder | What's in it |
|---|---|
| `src/rom` | Loading and checking the ROM |
| `src/engine` | Running the game frame by frame, and the NES memory it draws to |
| `src/game` | The game itself: one C function per routine in the disassembly, with the same name |
| `src/gfx` | Drawing, and the Settings screens |
| `src/audio` | The music driver and the NES's sound chip |
| `src/platform` | The game's window, input, the settings file and test scripts (SDL3) |
| `src/mods` | Mods, and MOTHER Restored |
| `src/generated` | Addresses from the disassembly, made by scripts |
| `tools` | Scripts that make those files, and the playtest sweeps |
| `tests` | Button presses for headless runs |

`tools/disasm` and `tools/cc65-src` are your own copies of the disassembly and
its assembler. They aren't in the repository.

## Running tests without a window

```bat
build\bin\ProjectPollyanna.exe --headless --rom tools\disasm\ebb_us.nes --script tests\start.txt
```

`--save file.srm` uses that save, and `--slot 1` starts straight from a slot.

A script has one command per line. File names can't have spaces.

| Command | Does |
|---|---|
| `WAIT n` | Waits n frames |
| `HOLD button`, `RELEASE button` | Holds or lets go of `A`, `B`, `START`, `SELECT`, `UP`, `DOWN`, `LEFT`, `RIGHT`, `RUN`, `TALK` or `OPTIONS` |
| `KEY name` | Presses a key for the Controls page, when it asks for one (SDL name, no spaces) |
| `TAP x y` | Taps the game's picture |
| `SCREENSHOT file.bmp` | Saves the picture |
| `DUMP_RAM start length` | Prints memory (hex numbers) |
| `DUMP_FULL file` | Saves all of the game's memory, to compare with an emulator |
| `EXIT code` | Quits |
| `SIZE2 w h`, `SCREENSHOT2 file.bmp` | Sets the second screen's size, or saves its picture |
| `TAP2 x y`, `DRAG2 x0 y0 x1 y1`, `WHEEL2 x y dy` | Taps, drags or zooms on the second screen |

## Debug switches

Set these as environment variables. None of them change `pollyanna.ini`.

**Where to start** (with `--slot`). Battles, scenes, the map and teleports
start on your first step, so make the script walk.

| Switch | Does |
|---|---|
| `M1_WARP=x,y` | Starts at that place (hex). A door's target works: object data +4 and +6, minus $200 and $1C0. |
| `M1_BATTLE=group` | Starts that battle (hex). `A2` is Giegue, with his intro. |
| `M1_BATTLE_STEPS=n` | Waits n steps before that battle. |
| `M1_NOENC=1` | Turns random battles off. |
| `M1_MSG_SPEED=0..4` | Sets the message speed, slowest first. |
| `M1_MAP=1` | Opens the map. |
| `M1_TELEPORT=0..7` | Teleports to that place. |
| `M1_CUTSCENE=1` or `2` | Plays the Live House or the tombstone scene. |
| `M1_SCENE=2..7` | Plays that transition. `M1_TRANSITION` plays it at the first door. |
| `M1_MELODY=frames` | Plays the melody scene (hex; `C0` is all of it). |
| `M1_ENDING=1` | Plays the ending and credits. |

**Settings and mods**

| Switch | Does |
|---|---|
| `M1_INI=file` | Uses that settings file, and saves nothing to it. |
| `M1_ASPECT=0..4` | Auto, 4:3, 16:9, 16:10 or 21:9. |
| `M1_TOUCH=1` | Shows the touch controls on a computer. |
| `M1_USER_MOD=file` | Turns on that `.bps` or `.ips`. |
| `M1_MODS=1` | Turns on MOTHER Restored. |
| `M1_HEADLESS_SAVES=1` | Lets a headless run without `--save` write `pollyanna.srm`. |

**Text** (the first three need `--slot`, and start on your first step)

| Switch | Does |
|---|---|
| `M1_TEXTSWEEP=from-to` | Shows those messages one after another (hex). Press A in the script to go on. |
| `M1_BATTLESWEEP=from-to` | The same for battle messages. |
| `M1_OBJRUN=bank:address` | Talks to a person or shop from anywhere. Use its `OBJ_` symbol's `BANK_` and `CPU_` values. `M1_OBJRUN_TALK=1` does it as the Talk button would. |
| `M1_TEXTCHECK=1` | Logs dialogue that runs over its box. |
| `M1_FITCHECK=1` | Logs Settings text that runs over its box. |
| `M1_LANGCHECK=1` | Logs text shown that can't be translated yet. |

**Logs and files**

| Switch | Does |
|---|---|
| `M1_TRACE=n` | Prints the game's state every n frames. |
| `M1_DEBUG=1` | Prints steps, battles, the Repel Ring, autosave and rumble. |
| `M1_OBJDUMP=1` | Lists the objects at each screenshot. |
| `M1_WALK=1`, `M1_MENUTAP=1` | Print what taps on the map, or in menus, are doing. |
| `M1_RINGCHECK=1` | Checks the game's map memory against the ROM at each screenshot. |
| `M1_ROLL_TRACE=file` | Logs rolling HP. `tools/roll_check.py` checks the log. |
| `M1_CAMERA_TRACE=file` | Logs the camera. `tests/camera_cadence.py` sums it up. |
| `M1_WAV=file` | Saves the sound (headless). |
| `M1_APU_TRACE=file` | Logs every write to the sound chip. |
| `M1_AUDIOLOG=1` | Logs how much sound is waiting to play (in a window). |
| `M1_MAP_DUMP=file` | Saves the whole map as a picture (PPM), with `M1_MAP=1` and **Map** set to New. |
| `M1_DUMP_ROM=file` | Saves the ROM with your mods in it. |
| `M1_MODDATA_CHECK=1` | With `--export-data`, checks that all the text reads back the same. |
| `M1_MODDATA_FORCE=1` | Puts every message from a mod's `text.txt` in, even unchanged ones. |

**Drawing** (in a window)

| Switch | Does |
|---|---|
| `M1_PRESENT_SHOT=file` | Saves the window's picture, with filters, at frame `M1_PRESENT_FRAME` (300 if not set). |
| `M1_SMOOTH_ALPHA=0..1` | Holds motion smoothing at one point between frames. |
| `M1_SMOOTH_STATS=1`, `M1_SMOOTH_TRACE=file` | Count, or log, what motion smoothing draws. |
| `M1_LOLA_DUMP=n` | Saves step n of the CRT filter to `lola_pass<n>.raw`, at frame `M1_PRESENT_FRAME`. |

Without a display, set `SDL_VIDEO_DRIVER=offscreen`. With Mesa's lavapipe
installed, that runs the CRT filter too.

**Comparing with an emulator**

`M1_NO_MENU_RNG=1` stops menus from rolling a random number on every frame
they wait. Do the same in the emulator with a Game Genie code: `GXLVKN` for
the US version, `GXZYAE` for MOTHER (Japan).

## Playtest sweeps

`tools/playtest/playtest.py` plays many headless games at once from a save,
and reports problems. Slot 1 must be in use; the save isn't changed.

```bat
python tools\playtest\playtest.py doors path\to\save.srm
```

| Sweep | Tries |
|---|---|
| `doors` | Every door, staircase and hole |
| `ws` | Widescreen against 4:3. People at the edge may differ; the background shouldn't. |
| `battles` | Every enemy group |
| `talk` | Every person, sign and present. Needs the Talk button turned on in the settings file. |
| `monkey` | Random buttons everywhere. You can add a number of frames and a seed. |

Set `PT_MOD` to an `.ips` patch or `PT_INI` to a settings file to sweep with those.
The start of the script lists the rest.

## Making a release

**Once**, make the key that signs the Android app. Keep the file and its
password safe, and never put them in the repository. If you lose them, players
have to uninstall the app to update, which deletes their saves.

1. Install a JDK, then run this in a folder outside the repository. It asks
   for a new password. The name in it can be seen by anyone who has the app.

   ```sh
   keytool -genkeypair -keystore pollyanna.jks -alias pollyanna -keyalg RSA -keysize 4096 -validity 10000 -dname "CN=Project Pollyanna"
   ```

2. Copy the key as text. In PowerShell:

   ```powershell
   [Convert]::ToBase64String([IO.File]::ReadAllBytes("$PWD\pollyanna.jks")) | Set-Clipboard
   ```

3. On GitHub, open **Settings > Secrets and variables > Actions** and add
   these with **New repository secret**:

   | Name | Value |
   |---|---|
   | `ANDROID_KEYSTORE_BASE64` | The text you copied |
   | `ANDROID_KEYSTORE_PASSWORD` | The password |
   | `ANDROID_KEY_ALIAS` | `pollyanna` |
   | `ANDROID_KEY_PASSWORD` | The same password |

**For each release**, open **Actions > Build > Run workflow**, type a new name
such as `v1.0` and run it. When all five jobs are green, it's under
**Releases**. Don't use a name twice.

## Generated files

### Symbols from the disassembly

`src/generated/rom_symbols*` holds each label's address in the US and
Japanese ROMs. To make them again:

1. Build `ca65` and `ld65` from [cc65](https://github.com/cc65/cc65)'s latest
   code. Ubuntu's version is too old.
   - Linux: `make bin`.
   - Windows: run `msbuild` on `src\common.vcxproj`, `src\ca65.vcxproj` and
     `src\ld65.vcxproj`, in that order, each with `/p:Configuration=Release
     /p:Platform=Win32 /p:PlatformToolset=v143`.
2. Copy [mother-main](https://github.com/Nathan-R-Og/mother) to
   `tools/disasm`. Put the US ROM there as `ebb_us.nes` and the Japanese one
   as `mother_jp.nes`.
3. With cc65's `bin` folder on your PATH, run `python configure.py` there,
   then build each version and keep its symbols:

   | Run | `mother_rebuilt.nes` should have this MD5 | Copy `linked_m.dbg` to |
   |---|---|---|
   | `python build.py` | `54387b6e68142d69083a38b437196450` | `linked_m_us.dbg` |
   | `python build.py -j` | `bf1e0bc9c390fdbb2b3ca22d784db7d2` | `linked_m_jp.dbg` |

4. Back in the port's folder, run `python tools/gen_symbols.py`.

### Others

| File | Made by |
|---|---|
| `src/generated/mod_text_us.c` (names used in `text.txt`) | `tools/gen_modtext.py` |
| `src/gfx/options_jp.c` (Settings in Japanese) | `tools/mods/gen_options_jp.py` |
| `src/mods/restored_features.inc` ([MOTHER Restored](MOTHER_RESTORED.md)) | `tools/mods/gen_restored.py` |
| `src/platform/lola_shaders.c` (the CRT filter) | `tools/lola/make_shaders.py`, which needs glslangValidator, spirv-cross and dxc |
