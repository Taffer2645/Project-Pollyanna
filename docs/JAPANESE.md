# MOTHER (Japan)

The original 1989 version works too. The
[README](../README.md#supported-roms) says how to choose it and which ROMs
are supported, and the [settings guide](SETTINGS.md#mother-japan) lists the
options it doesn't have.

## Known differences from the original

- The original slows down when it's busy, such as when a door opens or a
  window is drawn. The port doesn't, so some things happen a few frames
  sooner, and people may wander differently.

## How it was tested

The port and an emulator were given the same button presses from the same
save, and the game's memory was compared.

| What | Result |
|---|---|
| The intro, naming, Ninten's house and the first battle | Same, apart from timing and random numbers |
| 43 places across the world, 200 random actions in each | 35 the same to the end. In the other 8, people's random movements drifted apart. |
| All 401 people, signs, presents and shops that stay in one place | Same |
| The Live House show, Giegue's battle (won and lost), the ending and the credits | Same |

The comparisons also found two bugs that affected both versions, now fixed.

## For developers

- The [mother-main disassembly](https://github.com/Nathan-R-Og/mother) builds
  this version too. The port has a second table of addresses for it, and
  picks one when the ROM loads (`g_sym`; see
  [DEVELOPING.md](DEVELOPING.md#symbols-from-the-disassembly)).
- Code that differs checks `VER_JP`, like the disassembly's `.ifdef VER_JP`.
- Settings is drawn with the game's own kana. Its text comes from
  `tools/mods/gen_options_jp.py`.
- The original has no running, so its option is saved apart, as
  `running_jp`.
- The anti-piracy checks are left out.
- To repeat the comparisons, turn off the menu's random rolls:
  `M1_NO_MENU_RNG=1` in the port, and Game Genie code `GXZYAE` in the
  emulator.
