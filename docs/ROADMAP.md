# Roadmap

## Where it stands

- **EarthBound Beginnings (US)**: the whole game is ported, from the intro
  to the credits. Every routine is ported from the mother-main disassembly
  and named after it.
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
- **Platforms**: Windows, Linux, macOS and Android from one source (SDL3),
  built by CI on every push.

What the port adds is listed in the [README](../README.md) and explained
in [SETTINGS.md](SETTINGS.md). Original behaviour is the default; anything
that changes gameplay is an option and starts off.

## Before the first release

- CI building again (GitHub Actions minutes on the private repository),
  then the repository public and a tagged release with the builds.
- The second screen on two real monitors (only one display, and a
  dual-screen Android handheld, have been tried).

## Ideas

Nothing here is promised; these are the open items from the old plan.

- Battle messages faster than the game's fastest Message speed.
- The 25th Anniversary town map with real widescreen sides (it needs new
  art for them).

## Not planned

- Quick save / load slots (the game's own saves and Autosave cover it).
- A screenshot key.
- MOTHER 25th Anniversary Edition on the Japanese ROM.
- Steam builds.
