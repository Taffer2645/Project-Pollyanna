# Roadmap

This page covers what the port can do now, what still needs checking, and what
might come later.

## Where it stands

- **EarthBound Beginnings (US)**: the whole game works, from the intro to the
  credits. The code follows the original game's, piece by piece, using the
  mother-main disassembly (a readable version of that code).
- **MOTHER (Japan)**: supported, checked against an emulator over the
  whole game; see [JAPANESE.md](JAPANESE.md).
- **Mods**: `.bps` / `.ips` patches, readable data files, replacement
  music and Lua scripts ([MODDING.md](MODDING.md)); MOTHER 25th
  Anniversary Edition plays (see [MOD_NOTES.md](MOD_NOTES.md)).
- **Second screen** on desktop and Android (dual-screen handhelds, or a
  monitor plugged into a phone), and **translations** of the port's own
  text from plain files ([TRANSLATING.md](TRANSLATING.md)).
- **Tap or click to walk**: the party walks where you tap, talks to whom
  you tap, and menus, shops and battles take taps; MENU, SETTINGS and
  TURBO buttons for playing without a gamepad.
- **Platforms**: Windows, Linux, macOS and Android, all made from the same
  code. GitHub builds all four automatically each time the code changes.

What the port adds is listed in the [README](../README.md) and explained
in [SETTINGS.md](SETTINGS.md). Original behaviour is the default; anything
that changes gameplay is an option and starts off.

## Still to check

- The second screen on two real monitors. So far it's only been tried with one
  display, and on a dual-screen Android handheld.

## Ideas

These might be added one day, but nothing here is promised.

- Battle messages faster than the game's fastest Message speed.
- The 25th Anniversary town map with real widescreen sides (it needs new
  art for them).

## Not planned

- Quick save / load slots (the game's own saves and Autosave cover it).
- A screenshot key.
- MOTHER 25th Anniversary Edition on the Japanese ROM.
- Steam builds.
