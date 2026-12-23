# MOTHER (Japan)

You can also play MOTHER, the original Japanese game from 1989. This page
covers how it differs from the original console version, and how it was
tested. For everything else:

- [The README](../README.md#supported-roms) says which ROMs work and how to
  choose the Japanese one.
- [The settings guide](SETTINGS.md#mother-japan) lists the options that are
  only in the US version.

## Known differences from the original

On a real console, the game slows down when it has a lot to do, such as when a
door opens or a window is drawn. The port doesn't slow down, so some things
happen a tiny moment sooner, and people may wander about differently.

## How it was tested

The port was compared with an emulator. Both started from the same save and
were given exactly the same button presses, then everything in the game's
memory was compared to see if they matched.

| What was compared | Result |
|---|---|
| The intro, naming, Ninten's house and the first battle | The same, apart from timing and random numbers |
| 43 places across the world, with 200 random actions in each | 35 stayed the same to the end. In the other 8, people's random movements drifted apart. |
| All 401 people, signs, presents and shops that stay in one place | The same |
| The Live House show, Giegue's battle (won and lost), the ending and the credits | The same |

This also turned up two bugs that affected both the US and Japanese versions.
They've been fixed.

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
