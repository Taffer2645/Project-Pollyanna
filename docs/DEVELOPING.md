# Developing

## Layout

- `src/rom` – ROM loading and verification.
- `src/game` – game state and the ported game logic (one C function per
  disassembly routine, named after it).
- `src/gfx` – the native renderer and the Settings screens.
- `src/audio` – the sound driver and APU.
- `src/platform` – SDL3 window, input, config and test scripts.
- `src/mods` – mod loading (BPS/IPS) and MOTHER Restored support.
- `src/generated` – label addresses from the disassembly
  (`tools/gen_symbols.py`).
- `assets/icon` – the program icon.
- `tools/` – the symbol generator and playtest sweeps; `tools/disasm` and
  `tools/cc65-src` are local, untracked copies used to rebuild the symbols.
- `tests/` – input scripts for headless runs.

`STATUS.md` logs what was done and checked; `docs/ROADMAP.md` is the plan.

## Symbols from the disassembly

`src/generated/rom_symbols.h`, `rom_symbols_us.c` and `rom_symbols_jp.c`
are generated from byte-matching builds of the mother-main disassembly
(https://github.com/Nathan-R-Og/mother), which builds both the US ROM and
MOTHER (Japan). `ROM_`, `CPU_` and `BANK_` names (and the few `RAM_` that
moved) read `g_sym`, the table of the loaded ROM; rom_load picks it.
To regenerate:

1. Build ca65/ld65 from cc65 git master (Ubuntu's 2.19 lacks `.LITERAL`):
   on Windows `msbuild src\common.vcxproj`, then `src\ca65.vcxproj` and
   `src\ld65.vcxproj`, each with `/p:Configuration=Release /p:Platform=Win32
   /p:PlatformToolset=v143`; on Linux `make bin`. Binaries land in `bin`.
2. Copy mother-main to `tools/disasm`, put the US ROM there as `ebb_us.nes`
   and the Japanese one as `mother_jp.nes`, then with cc65's `bin` on PATH
   run `python configure.py`, then
   - `python build.py` (`mother_rebuilt.nes` must have MD5
     `54387b6e68142d69083a38b437196450`), copy `linked_m.dbg` to
     `linked_m_us.dbg`;
   - `python build.py -j` (MD5 `bf1e0bc9c390fdbb2b3ca22d784db7d2`), copy
     `linked_m.dbg` to `linked_m_jp.dbg`.
3. `python tools/gen_symbols.py`.

## Headless test runs

```bat
build\bin\ProjectPollyanna.exe --headless --rom tools\disasm\ebb_us.nes --script tests\start.txt
```

Script commands: `WAIT n`, `HOLD btn`, `RELEASE btn`, `SCREENSHOT path.bmp`,
`DUMP_RAM start len` (hex), `KEY name` (one key-press event, for
rebinding tests; an SDL key name without spaces), `EXIT [code]`. The
second screen (`src/gfx/companion.c`) is drawn without a window for
tests: `SIZE2 w h` (default 427 240), `SCREENSHOT2 path.bmp`, and the
pointer in its pixels: `TAP2 x y`, `DRAG2 x0 y0 x1 y1`, `WHEEL2 x y dy`.
Headless runs wait for its map to finish building (it builds on a
thread otherwise). Arguments are split on spaces, so
screenshot paths must not contain any (use paths relative to the checkout).

Debug environment variables:

- `M1_WARP=x,y` (hex world units, with `--slot`) starts somewhere else; a
  door's target (object data +4/+6, minus $200/$1C0) works as is.
- `M1_ASPECT=0..4` (auto, 4:3, 16:9, 16:10, 21:9) forces the aspect for
  one run without touching pollyanna.ini.
- `M1_USER_MOD=<path>` applies that .bps/.ips too, on, for one run (not
  written to the ini), and `M1_INI=<path>` reads the settings from that
  file and saves none: sweeps of a mod, with chosen settings, that leave
  your own mods folder and pollyanna.ini alone.
- `M1_DUMP_ROM=<path>` writes the ROM image with the mods in, after they
  are applied. With `--export-data`, `M1_MODDATA_CHECK=1` also checks that
  every message and name, written as text.txt and the tables write it,
  reads back to the same bytes, and `M1_MODDATA_FORCE=1` (in a game) moves
  every message in a mod's text.txt even when it is unchanged (a test of
  reading the file). `tools/gen_modtext.py` writes
  `src/generated/mod_text_us.c` (message names, characters, text commands)
  from the disassembly.
- `M1_MODS=1` turns MOTHER Restored on for one run (its patch must be
  in a mods folder or built in) without touching pollyanna.ini.
- `M1_PRESENT_SHOT=<path>` (windowed) saves the window's picture, filters
  included, at game frame `M1_PRESENT_FRAME` (default 300).
  `M1_SMOOTH_ALPHA=0..1` fixes the smooth-motion blend, and
  `M1_SMOOTH_STATS=1` prints how many presents were drawn as layers.
  Without a display, `SDL_VIDEO_DRIVER=offscreen` with a software Vulkan
  driver (Mesa's lavapipe) runs the CRT filter too.
- `M1_LOLA_DUMP=<pass>` (CRT) saves that Lola Retro pass's output as
  half floats to `lola_pass<n>.raw` (a `width height` line, then RGBA) at
  `M1_PRESENT_FRAME`.
- The CRT's shaders (`src/platform/lola_shaders.c`) are made by
  `tools/lola/make_shaders.py` from `third_party/lola-retro`; it needs
  glslangValidator, spirv-cross and dxc.
- `M1_CAMERA_TRACE=<path>` logs the field camera (pixels) at every
  rendered frame. `tests/camera_cadence.py <path>` summarises it: pixels
  moved per frame, camera cuts, and still frames in the middle of a walk
  (smooth motion keeps any uneven cadence the game has). Example:
  `set M1_CAMERA_TRACE=build\out\camera.txt` then
  `build\bin\ProjectPollyanna.exe --headless --rom tools\disasm\ebb_us.nes --slot 1 --script tests\walk_cadence.txt`.
- `M1_MAP_DUMP=<path>` saves the whole new map (Settings > Gameplay >
  Map: New) as a PPM picture when it opens (with `M1_MAP=1`).
- `M1_TOUCH=1` draws the touch controls on a desktop (with
  `M1_PRESENT_SHOT` to see them).
- `M1_HEADLESS_SAVES=1` lets a headless run without `--save` write
  pollyanna.srm (next to the program) when the game saves (autosave
  tests).
- `M1_BATTLE=<hex group>` starts that battle on the first step
  (`tests/battle_fight.txt` fights it with A presses); `M1_NOENC=1` turns
  random battles off.
- Text checks (with `--slot`): `M1_TEXTSWEEP=<from>-<to>` prints those
  messages (hex numbers into the message table) one after another in the
  map's dialogue on the first step; `M1_BATTLESWEEP=<from>-<to>` prints
  battle messages there as an instant win does; `M1_OBJRUN=<bank>:<addr>`
  runs an object's talk script (an `OBJ_` symbol's BANK_ and CPU_ values:
  a shop, a nurse) without going there (`M1_OBJRUN_TALK=1`: as a talk
  started with the Talk button). `M1_TEXTCHECK=1` logs every
  dialogue row whose letters pass the box's frame (screen column 30).
  Press A every few frames in the script to page through.
- `M1_TRACE=<n>` prints field state every n frames; `M1_DEBUG=1` prints
  step, battle, Repel Ring, autosave and rumble traces; `M1_OBJDUMP=1` lists the object
  records at each screenshot.
- Scene shortcuts (with `--slot` and usually `M1_WARP`):
  `M1_TRANSITION=n` plays overworld transition n (2-7) at the first door;
  `M1_CUTSCENE=1` / `2` plays the Live House / tombstone on the first
  step; `M1_TELEPORT=n` PSI-teleports to destination n (0-7);
  `M1_ENDING=1` plays Giegue's outro and the credits;
  `M1_BATTLE=A2` starts Giegue's battle with its intro;
  `M1_SCENE=n` plays transition n (2-7) on the first step, no door
  needed; `M1_MELODY=<hex frames>` plays the melody scene there (`C0` is
  a full one); `M1_MAP=1` opens the town map (outdoors only).
- For emulator comparisons: `M1_NO_MENU_RNG=1` skips the random-number
  roll the menu cursor loop makes every frame it waits (B31_0f88), so the
  random number no longer depends on how many frames a menu took to draw
  (the original's lag frames make that differ); the same patch in an
  emulator is Game Genie `GXZYAE` for MOTHER (Japan) ($F0A0: JSR to BIT)
  and `GXLVKN` for the US release ($EFBC).
- `M1_WAV=<path>` (headless) writes the audio to a WAV file;
  `M1_APU_TRACE=<path>` logs every APU register write (frame, addr, val)
  for diffing against the recomp's `NESRECOMP_APU_TRACE`.

## Playtest sweeps

`tools/playtest/playtest.py` runs many headless games in parallel from a
save (slot 1) and reports problems; see the script's header for details.

```bat
python tools\playtest\playtest.py doors   path\to\save.srm
python tools\playtest\playtest.py ws      path\to\save.srm
python tools\playtest\playtest.py battles path\to\save.srm
python tools\playtest\playtest.py monkey  path\to\save.srm 5000 1
```

- `doors`: every door, stairs and hole destination in the ROM (557), idle
  and walking each way: hangs, teleports without input (loops), stuck.
- `ws`: the 4:3 frame against the centre of the 21:9 frame, standing and
  walking. Background differences are bugs; NPCs at the edge of the 4:3
  object window may stand differently.
- `battles`: every enemy group with A presses, at 21:9.
- `monkey`: random input with encounters on at every destination.

`PT_MOD=<.ips>` sweeps with a mod on (the door and people scans read the
patched ROM), and `PT_INI=<file>` with those settings, for example every
EarthBound feature on:

```bat
set PT_MOD=path\to\Mother 25th Anniversary Edition.ips
set PT_INI=path\to\all_features.ini
python tools\playtest\playtest.py talk path\to\save.srm
```
