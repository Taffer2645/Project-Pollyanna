# MOTHER (Japan)

Status: supported. Load a MOTHER (Japan) ROM as you would the US one
(`rom = ...` in pollyanna.ini, or drag it onto the program).

## Supported dumps

- MOTHER (Japan), iNES MD5 `bf1e0bc9c390fdbb2b3ca22d784db7d2` (NES 2.0
  `218503a880999363ac83945096040492`): the build mother-main matches.
- MOTHER (Japan) (Virtual Console), MD5 `68f319a580eaded6b4fa73921bad6901`
  (294 bytes differ, mostly palettes: the VC's flash reduction).

Board: MMC3, 256KB PRG, 128KB CHR (the US has 256KB CHR).

## What is done

- The disassembly builds the Japanese ROM byte-for-byte (`build.py -j`).
  `gen_symbols.py` makes a second address table from it; rom_load picks the
  table (`g_sym`) for the ROM loaded. Of the 382 labels the port uses, 243
  ROM addresses move, 38 labels are US-only (Setup menu, credits, the
  anti-piracy check, the XX Stone sound), and 6 RAM addresses move.
- Ported Japanese branches (`VER_JP`, `g_rom.region`), from the
  disassembly's `.ifdef VER_JP` blocks:
  - title, file select, naming screen (kana grid, dakuten), intro story;
  - the text engine (text in PRG banks $18-$1B, the dakuten row above
    each line, the font's space, '?' and digits), windows, the menu IRQs
    that swap in CHR $7D so menus show English letters (PSI, HP, $);
  - the field: A/B buttons, command menu (Talk, Check, PSI, Goods), the
    status screen, item actions, the map, shops, the closet, the number
    prompt, yes/no, name registration, the Live House and the melody warp
    (Japanese script opcodes stop at $69);
  - battles: messages (text ids, MOTHER's queue-based window scroll), the
    command menus (the Giegue and Teddy sets by battle script), Check, PP
    use, Sing, the auto-fight food rule, the status markers;
  - music: the Japanese sound engine differences.
- Not run for Japan: the anti-piracy checks.

Checked against the cynes emulator running the same inputs (the rest is
ported but not yet exercised: shops, the closet, the number prompt, name
registration, the Live House, the melody warp, PSI, Sing): intro, naming, into
Ninten's house and the menus (5730 frames); then talking, walking out of
the room and the lamp battle to the win (10300 frames). RAM differs by
frame timing (1-2 frame offsets in transitions) and, from the field on, by
the random number state, which shifts when enemies act.

Then against MyNES 0.9.0 from a save placed at 43 door destinations
across the world (party of three at level 18 with every PSI, $3000):
title, file select, Continue, then 200 random actions each (a one-step
walk or a button press, then 120 quiet frames), RAM and WRAM compared at
the end of every quiet stretch. Run with `M1_NO_MENU_RNG=1` and Game
Genie `GXZYAE` in the emulator (see DEVELOPING.md), so the random number only moves on real rolls. 35 places
match to the end (walking, doors, NPC talk, the command menu, Check,
Goods, PSI lists, State, encounters and battles), apart from a few
checkpoints taken mid-animation. In the other 8 the random number drifts
early: every roll before it comes from wandering NPCs, which roll each
frame, and the original's lag frames in door transitions give it fewer
frames there. The comparisons found two bugs, in both releases: Continue
and doors placed the followers the wrong way round (InitPartyObjects),
and the player object took type $10 instead of $80 when a vehicle script
began (B31_094c ignored the carry from `asl is_tank`), so its collision
stamp moved with stale cells.

## Port features

- Settings draws with MOTHER's own tiles: the capitals, digits and signs
  of CHR bank $7D (the letters its menu IRQs swap in), '!' '?' and the
  dash from $7F, the window frame and cursor from its font; '.' and ':'
  are drawn by the port. Its text is Japanese, in kana as MOTHER writes
  (src/gfx/options_jp.c, made by tools/mods/gen_options_jp.py from the
  disassembly's kana table): the game's kana tiles, with dakuten and
  handakuten from control_codes drawn in the gap above, as its two-row
  text does. Key and gamepad button names stay as printed on them.
- Off and hidden for MOTHER (Japan), as they rely on the US release's
  English names or menus: Setup's button rows, Preset names, the info
  bar, Unequip, Pass on items, MOTHER Restored. User mods still apply
  (a BPS made for another ROM is refused by its checksum).
- Running: MOTHER has none (B opens State; Select and Start do nothing
  in its field). Settings > Gameplay > Running adds it: Off (default, as
  the original), Default (the whole field speeds up, as the US release) or
  Fixed (only the party); hold Select or Start, or tap one with Run
  button: Toggle. Saved as `running_jp`, apart from the US setting.

Scripted comparisons, the same way: every non-wandering object in the
game (401: stationary NPCs, presents, signs, triggers, shops, the biplane
ride) talked to or stepped on from a save next to it; the Live House
show; Telepathy on the singing cactus (a melody learnt); Giegue's battle
from the Mt. Itoi entrance through his speeches, Sing, the win, the ending
and the credits to "TO BE CONTINUED"; and losing to him (game over and
the revival at home). All end in the same state as the emulator's, apart
from checkpoints taken mid-animation or mid-fade.

## Known differences

- Timing: the original drops frames when it is busy (door transitions,
  drawing windows), the port does not, so it reaches the same states a
  few frames sooner. Wandering NPCs, which roll the random number every
  frame, therefore move differently after such moments.
- MOTHER has no melody effect (its script command $04 is a plain delay;
  OINST_MelodyDelayHook is US-only), and the port draws none for it.
