# Status

Last updated: 2026-10-13 (late-game scenes and ending).

## Verified (run and observed)

- The disassembly copy in `tools/disasm` rebuilds the US ROM byte-for-byte
  (MD5 `54387b6e68142d69083a38b437196450`) with locally built ca65/ld65;
  8382 symbols exported to `src/generated/rom_symbols.h`.
- `build.cmd` builds `build\bin\ProjectPollyanna.exe` with SDL 3.4.16 (static).
- Headless run (`tests/start.txt`): loads the ROM, starts at the new-game
  position and renders Ninten's bedroom at 426x240 (16:9) with the correct
  map palette; other maps around it are blanked as on the NES. Holding Down
  scrolls the view.
- The windowed build starts and stays running (4 s launch check).

- Field engine port (2026-10-12), checked with `tests/field1.txt`,
  `tests/door2.txt` and the canon save (`--save canon.srm`, slot 1):
  - boots from a save slot into Ninten's house; map palette, area, player
    position, scroll and sprite records match the recomp at the same point
    (RAM dumps compared);
  - the map ring cache the game builds matches the native map decoder
    (0/255 cells differ);
  - at 4:3 the field lines up pixel for pixel with the recomp frame;
  - walking, tile and object collision, NPC ticks, and a door transition
    (fade out, outside map loads, fade in) work; outside renders at full
    16:9 width from map data.

- Text, windows and field commands (2026-10-12, canon save): the command
  menu, cash box and party HUD draw; talking to the phone runs Dad's call
  (scrolling text, the level-up hint, the yes/no save prompt).

- Battles (2026-10-12, canon save, `M1_BATTLE=<group>` debug start,
  `tests/battle_fight.txt`), run headless and checked frame by frame:
  - the swirl into battle (carried into the widescreen margins), the
    enemy picture through the raster CHR splits, the HP/PP window, the
    command menu and target choice, messages with scrolling;
  - group 01 (Rat) fought with Fight: damage both ways, dodges, a status
    move (FIGHT down), the win, EXP 12 -> 15, back to the field;
  - Auto battle (group 05 Centipede, group 01): the AUTO marker, AI turns,
    the hit shake;
  - a loss (group 90, R7038XX): "You lost the battle", game over, the
    "One more time?" scene, back home and Dad's phone call.
- Boot (2026-10-12, headless with the canon save): power on runs
  "produced by" / "presented by", the title with the spinning Earth (the
  copyright check passes), and the file select. Continue on a used slot
  enters the field; Start up on an empty slot runs the naming screens
  (all five questions, the recap, "Is this OK?"), the intro story and
  "80 years have passed", then Ninten's room with a level 1 party.
- Audio (2026-10-12): the sound driver (music.asm) is ported and an APU
  synth plays it through SDL3. Over the title music (1469 driver ticks)
  the port's APU register writes match the recomp's write for write
  (`M1_APU_TRACE` vs `NESRECOMP_APU_TRACE`); the synthesized output's
  pitch peaks match the traced timer periods. Not yet listened to on
  hardware speakers in a windowed run.
- Widescreen NPCs of neighbouring map areas (2026-10-12): the game can only
  hold the current area's NPCs, so the margins show shadow copies run by the
  game's own NPC code in a sandbox (memory and RNG restored). Checked on
  Pippi's mum: visible and spinning from across the river, drawn at the
  same pixel position as the real NPC, and no gap when the area changes.
- Fixed on the way: touch scripts read the wrong bit of the object's
  flags (B19_01c6), and OpenPresent read a flag before computing it.
- Playtest sweeps (2026-10-12, `tools/playtest/playtest.py`, canon save):
  - all 557 door/stairs/hole destinations, idle and walking each way: no
    hang, crash, loop or stuck fade (flagged runs were text boxes and a
    scripted battle);
  - 4:3 against the centre of 21:9, standing and walking at every
    destination: the background matches everywhere; remaining differences
    are NPCs at the edge of the 4:3 object window;
  - all 164 enemy groups at 21:9: every battle starts and ends (win, or
    loss -> home) with no port errors, except Giegue (intro/outro todo);
  - random input with encounters on at every destination (5000 frames
    each): no hang or crash.
  - Talk sweep (2026-10-17, playtest.py talk): every object that is not
    a door (683 US and Zero, 680 Japan): a tile below it, the Talk
    control, then A through whatever follows (yes to every question) and
    a short walk. No hang, crash or port error on US, Earthbound Zero
    (P)(H) or MOTHER (Japan); the only flags were Zero's patched bank $14
    (the US anti-piracy check, reported only) and one run that ended
    mid-fade as Ninten woke from Magicant (it completes, checked).
  - Scripted scenes on US, Zero and Japan (debug triggers): the Live
    House show, the tombstone, PSI Teleport to all 8 destinations and
    Giegue's outro: all finish. MOTHER (Japan)'s outro had gone black
    (it ran the US credits engine, which it does not have); its own
    ending is now ported: the staff roll on the cliff, then the end.
  - Fixed from these: widescreen-only NPCs used the game's random numbers
    (encounters and NPCs drifted from 4:3); doors' stale sprite slots hid
    a present in the haunted mansion at 21:9; the game reset (OINST_Reset,
    Rest after Dad's save call) hung or was skipped; the Repel Ring never
    worked.
- Late-game and optional scenes (2026-10-13), headless at 16:9 through
  debug switches (see docs/DEVELOPING.md):
  - transitions 2-7 (Onyx Hook, lab explosion and landmine flash,
    whirlpool, flood, rest/heal) through a door;
  - the town map (START in Merrysville): picture, cursor, B closes;
  - PSI Teleport: run-up, jump to Podunk, slow-down; a crash in town
    (burnt party, greyscale shake) recovers on a button;
  - Live House dance and the tombstone crystal;
  - Giegue's intro (cliff, mothership, battle start), outro (blast-off)
    and the US credits to the last scene, with the credits music engine.
  - Every routine the ROM reaches through IRQ or NMI callback pointers is
    ported.
- Widescreen extras (2026-10-13): textured full-screen pictures continue
  into the margins (map paper tiled; whirlpool and Giegue's ground
  repeated, the ship's arms run on); beyond the 6-cell object cap (21:9)
  NPCs asleep for the cap are drawn where they stand. Default width cap
  640 (21:9 renders at 560). Widescreen and battle sweeps at 560 wide
  match the 512-wide results. Not done: menus/HUD placement (windows are
  the game's nametable cells; a dialogue box spans the centre).
- Options menu (2026-10-13), headless: shown on the title and file select
  ("Select or Esc: Options"); SELECT opens it, the cursor moves, changes
  apply at once (16:10 re-laid the frame out, Wide scenes off, volumes)
  and are written to pollyanna.ini on closing; the game was paused while
  open and resumed to the file select. Windowed build starts with it
  (5 s launch check); Esc and the gamepad Guide button not pressed in a
  test yet.
- MOTHER Restored translation (2026-10-13), headless with all five
  Restored features on: naming screen ('.' blanks), Dad's phone call
  (dialogue, scrolling, save prompt), Goods list and item actions, State,
  PSI list, and battles (word-wrapped messages, inlined names and damage
  numbers, "Centipede B" letters) displayed as expected. The same Goods/State
  inputs with mods off still behave as before.

- Bug fixes without the patch (2026-10-13), headless: with no `mods`
  folder and `restored_fixes = 1`, the ending (M1_ENDING) shows Minnie with
  her red palette where the unfixed game shows her pink. All other sampled
  ending frames were identical.

- MOTHER Restored built in (2026-10-13), headless, from a folder with no
  `mods` folder or patch file: all features applied from the copy compiled
  into the exe. The restored title, translated naming screen and Dad's
  phone dialogue appeared as before.

- MOTHER Restored sweeps (2026-10-13), headless, all features on
  (`M1_MODS=11111`):
  - Battles: all 164 groups, nothing flagged.
  - Doors: 2785 runs, 13 "cannot move", all at places the unmodded sweep
    also flags.
  - Random input: 557 runs, no crash, hang or timeout. 36 "state
    unchanged" flags (20 unmodded). The ones looked at are menus, text
    boxes, a battle menu or the save prompt left open; the rest are idle
    rooms like the unmodded run's.
- Control rebinding (2026-10-13), headless: the Controls page draws all
  11 actions. Rebinding A to K (by a key event), clearing A's pad button
  and setting B to F2 were saved to `[controls]` as expected. Not yet
  tried: playing with rebound keys or a real gamepad.
- Autosave (2026-10-13), headless, from the debug saves:
  - Saved after won battles (groups 01 and 05).
  - The 5-minute timer saved at frame 18168.
  - Nothing was saved with the option off.
  - The "Saved" note appeared.
  - With `M1_HEADLESS_SAVES`, the battery file was written, and booting
    that slot started in Podunk where the autosave was made.
  - New areas: in 15 door runs from the door sweep, each saved about 3
    seconds after the door. Runs that took no door did not save.

- Display and gameplay options (2026-10-13):
  - Filters: checked in a real window (`M1_PRESENT_SHOT`). Smooth,
    Scanlines and CRT drew as expected, and Fit at 8:7 (sharp bilinear)
    kept even, crisp pixels.
  - Drums: with Bug fixes on, the drums keep playing while a window is
    open. The APU trace shows 56 drum triggers with the command menu open,
    0 without the fix. (2026-10-18: now its own option, Settings > Audio >
    Drums in menus, `menu_drums` in the ini, off by default. APU trace in
    Merrysville with the command menu open for 590 frames: 1 drum trigger
    off, 22 on.)
  - Running: Fixed, headless. Over the same time, wandering NPCs took 44
    steps standing still, 66 with vanilla running and 44 with fixed
    running, while the party ran at 1 tile per 8 frames.
  - Running: Fixed, NPC sprite check. The sprite table was dumped every
    frame and each NPC sprite matched to its nearest one in the next
    frame. Two problems were reported in play: NPCs jumping to the other
    edge (the off-screen bit was kept from before) and blinking (new NPCs
    held on their first pass).
    - Before the fix, Podunk showed 2 jumps (80 and 192 px).
    - After the fix, 0 jumps and 0 blinks on 5 routes. Every NPC now
      keeps its own half-step state.
    - The margin NPCs of neighbouring areas also glide over a whole
      walking step now. They are not in the sprite table, so this check
      does not cover them.
  - Audio: the device now waits for 50 ms of sound before playing and
    pauses to refill if it runs dry, which is meant to stop the crackling
    at boot. Not heard: the tests run headless.
  - Smart A button, headless. Facing the house phone, A started the phone
    call without the menu; facing nothing, it opened the command menu.
  - Instant win, headless, with a test save whose Ninten had raised
    Offense and Speed. Single-enemy groups 01, 03, 05 and 07-0C were won
    at once, with the enemy's defeat message, "YOU WIN!" and the usual
    EXP. Groups with more enemies than party members (02, 04, 06) were
    fought normally.

- Smooth motion / Frame rate (2026-10-13), in a real window at 4x and
  4:3, walking in Podunk:
  - With the blend fixed at the latest frame, the layered picture is
    pixel-for-pixel identical to the normal one.
  - At blends of 0.5 and 0 the field moved 2 and 4 output pixels (half a
    game pixel and a whole one), with the player fixed and the NPCs
    moving between their positions.
  - 96% of presents were drawn as layers while walking, at about 137
    presents a second (the monitor's rate).
  - A battle (swirl, instant win, back to the field) ran without
    problems at 144.
  - Not yet seen by a person: how it looks in play at high refresh rates.
  - Fixes after play reports of NPCs and signs blinking, wiggling and
    stuttering (2026-10-13). Checked with `M1_SMOOTH_TRACE`, which logs
    every drawn piece on every present. Each piece must have a partner
    within 3 px on the next present.
    - Objects now move as a whole, by their sprite position from the NMI.
      Before, each piece was paired by its order, and the game reorders
      sprite entries.
    - Pieces with no known object move with the field.
    - The renderer's slot-to-object map now follows the OAM it draws.
      Before, it was one or two frames ahead when the game repacked
      slots, which mislabelled NPCs. In normal 60 fps drawing this could
      also give an NPC the wrong graphics page or hide flag for a frame.
    - Result: 0 bad pieces in 3 towns and 2 genuine edge exits in Podunk
      (walking, vanilla and fixed running). The only direction reversals
      left are the player's 1 px walking bob, as in the game.
  - Frame rate replaced by Motion smoothing: Original / Smooth
    (2026-10-16). Smooth presents every monitor refresh with VSync; the
    fps presets and Uncapped are gone (the cap could skip a refresh and
    show a hitch). Old `frame_rate` values other than 60 load as Smooth.
    Added `M1_CAMERA_TRACE` and `tests/camera_cadence.py` to check the
    game's own scroll cadence. Only compile-checked so far (no ROM or
    window where it was written): not yet run, traced or seen in play.

- Don't Care (2026-10-16): the naming screen's choice rows in
  NameCharacters (WRAM copy) become Back/End and Previous/Don't Care
  (column 0 and 10; Don't Care = $A4) and their labels are redrawn
  through DrawTilepackClear at the cells' positions; picking it fills the
  name (Ninten, Ana, Lloyd, Teddy; food cycles EarthBound's Steak, Pie,
  Pasta, Cake, Eggs, Bread, Salmon). The choices are found wherever the
  table keeps them (the Restored translation's End, "OK", is a column
  further right), so it works with MOTHER Restored too; names are cleared
  when naming starts (US default; Restored pre-fills Ana, Lloyd, Teddy).
  Built; the first version did not show with Restored (user screenshot).

- Window icon and intro lines (2026-10-16): the title's logo (its
  background, no Earth sprite, cropped above the copyright lines) is
  taken the first time the title shows, set as the window icon and saved
  as mother1_icon.bmp / mother1_icon_restored.bmp, loaded at the next
  start. (Replaced 2026-10-18: a fixed icon, the Earth from MOTHER's 1989
  box art in assets/icon, for the window, the Windows exe and Android.)
  The intro's red lines ("produced by", "presents") run on to the
  window edges (g_scene_fill 1, shown whatever the Cutscenes setting).
  The controller diagnostics (controllers.txt) were removed. Built; not
  seen running.

- Gamepads (2026-10-16): SDL's HIDAPI drivers for Valve pads (Steam
  Controller incl. the new one and its dongle, Steam Deck) are forced on
  before SDL_Init, overriding environment variables; unknown joysticks
  get a standard layout (checked with an SDL virtual joystick: buttons and
  hat reach the game); controllers.txt lists Valve HID devices and every
  joystick found. The user's log: the Puck (28de:1304, interfaces 3-6)
  was found, no controller. SDL's Triton driver adds a Puck pad only on
  a wireless-connect report or a state report, and does not ask; a pad
  already on and in lizard mode sends neither. The port now sends the
  Puck's pad interfaces SDL's own requests (wireless state, lizard mode
  off) at start and 1 s / 3 s in. Not yet re-tested by the user.
  Then: the Puck stalls feature report 1 on every interface, and its
  report descriptor shows commands as output reports 0x80-0x89 (63
  bytes; SDL 3.4.16 knows only 0x80-0x85, haptics). The port now sends
  lizard mode off as output report 0x87 to the pad interfaces every 2 s,
  trying two layouts and keeping the one after which the pad reports.
  No pad answered either way, so the Puck code was removed. The user's
  PES6 (SDL 3.4.14) saw the controller as 28de:1302, the controller on a
  USB cable, which SDL's driver adds at once; through the Puck neither
  SDL version gets a pad. Kept: the forced driver hints, the layout for
  unknown pads and the device list in controllers.txt.

- NPC pop-in (2026-10-16): B31_01d4 keeps objects awake only in a window
  as tall as the screen (sprites sit +16..31, +32..47 from the object), so
  NPCs woke with 7-8 rows already in view at the top and bottom; above and
  below there were no shadows of neighbouring areas. Now (draw only, the
  game's objects and RNG untouched): this area's sleeping objects in view
  are drawn where they stand (never-ticked ones with the frame their
  first tick picks; story-flag-hidden ones skipped by a read-only
  CheckObjectNoSpawn), and shadows of neighbouring areas are kept, frozen,
  in view outside the window, at any width. Built; not seen in play.
  Reverted for shadows the same day: the user saw Mom and Minnie drawn
  where only another area's list puts them (Ninten's house, while
  running). Shadows are again widescreen only, made and ticked only in
  the game's window, and drawn only in the margins (never inside the 4:3
  picture, where the original shows only this area's objects). This
  area's sleeping objects are still drawn in view.
- Settings layout (2026-10-16; later the same day each window is only as
  tall as its rows and hints, centred): every Settings page is the same
  32-wide window, rows 14 px apart from y 16, hints on two lines 12 px apart at
  the bottom; Controls' column heads moved into the top border; Mods,
  Unequip and How many? on the same rows; main page rows have hints.
  Checked by rendering each page with a stand-in font.

- Sprites at the top edge (2026-10-16): a piece hanging over the top of
  the field (Y -14..-1) is parked off screen by SpriteObjectsToOam and the
  PPU never draws it, so NPCs walking in from the top appeared a strip at
  a time (a TV's overscan hid this). The renderer now draws those pieces
  from the port's own piece list, on the field only. Built; not seen in
  play.
- Accessibility page (2026-10-16): Reduce flashing (DoAnimatePlayerHit and
  DoAnimateEnemyHit keep the backdrop black and the enemy shown; the
  battle-start (B20_1630) and tombstone flashes grey; B19_1d3b's landmine
  strobe a steady grey; the Giegue cliff lightning skipped; the melody
  shimmer (NMI bank cycle) and colours (OINST_MelodyDelayHook) and
  Giegue's song step every 32 frames; EnemyLongFlashing toggles every
  16), Screen shake (DoAnimatePlayerHit's shift, DoHorizontalShake, the
  Giegue shake), Colour filter (daltonised palette with Machado 2009
  simulation; on the NES colours each type's confusable pairs went from
  ~0.07 to 0.24-0.44 apart in a harness) and Run button Toggle (presses
  gathered each frame in ReadPads, read once per field pass). Frame
  timing is unchanged. Config round trip checked; nothing run in play.

- Audio options (2026-10-16): master volume, Sound output (Mono, or
  Stereo with pulse 1 left and pulse 2 right; the APU mixes each side
  separately and keeps one set of output filters per side), Tone (Soft:
  two ~4 kHz low-passes after the NES's filters) and In background
  (Mute on window focus loss). Level changes ramp over ~10 ms. Output and
  the WAV dump are now stereo. Checked with a mixer harness (a pulse and
  triangle tone through apu.c and audio.c): mono sides equal, stereo
  right side 0.108 vs left 0.134 rms, soft halves the high-frequency
  content, master 0.5 halves the level. Focus muting not run.
  Tone Enhanced (same day): RetroArch's ChipTune Enhance preset
  (ChipTuneEnhance.dsp: its EQ points as a 255-tap Kaiser-windowed FIR,
  Freeverb at the preset's settings, the RIAA_CD high shelf, x 0.75),
  audio/enhance.c. Measured through the chain: +3.6 dB at 64 Hz, +3.3 at
  1 kHz, +0.1 at 8 kHz, -6.0 at 16 kHz; on the test tone ~3 dB louder
  than Default, no clipping. Not listened to.

- Settings (Phase 2, 2026-10-16): the options screen is now Settings with
  Gameplay, Graphics, Audio and Controls pages; MOTHER Restored moved
  under Gameplay. The command menu's Setup opens the Gameplay page, which
  shows the game's four Setup rows (B, START, SELECT functions and fight
  message speed) read from and written as SetupMenu does (SetupBitfields,
  SetupMenu_Choices, SetupMenu_MessageSpeeds). Gamepad button names follow
  the pad used last (SDL gamepad type and printed face-button labels,
  PlayStation shapes drawn as glyphs); prompts follow keyboard or pad.
  Built and linked on Linux with SDL3 (no window, no ROM): not run yet.
  Not done: an Accessibility page (contents to decide), the command
  window still reads "Setup" (ROM text, 12-character box).

- Easy Ring rebalance and Party catch-up (2026-10-16). The ring's values
  are in pollyanna.ini [easy_ring]: by default 70% of the battles, EXP x2.5,
  money x2, Defense +8, 10 safe steps (MOTHER Restored's own can be set
  there). Not playtested: check levels on reaching Merrysville and
  Snowman. Party catch-up is an option, off by default. Built and
  linked on Linux; not run (no ROM here). To check: battle rate and the
  10-step grace with the ring; Lloyd and Ana joining with a higher Ninten
  (level, stats, PSI, HP/PP, EXP to next).

- Info bar, Unequip and Better inventory (2026-10-16). Info bar text
  checked with a stub test (equipment change and arrows, PP cost, EXP to
  next level); Unequip (State screen, Start) and Better inventory (shop
  How many?, items passed on to whoever has room, refunds) built only.
  Not run: check the bar does not cover the status window, an Unequip
  of each slot (stats, pendant resistance), and buying 3 of an item with
  a nearly full bag.

## Not done yet

- Bug fixes not exercised yet: the Magicant guitarist's level check and
  the recoil death message (both ported to C, not reached in a test).

- MOTHER Restored translation, not yet exercised: shops, storage,
  teleport menu, name registration, number entry, item articles in
  dialogue ("[a/an] item"), the tall message window, Easy Ring together
  with the translation, and a full play-through.

- File select Copy and Erase are ported but not exercised yet.
- Battles: not yet exercised: PSI, Goods, Run, Check, calling for help,
  the boss scripts (Teddy, the robots). Red robo fights use the target
  where the original reads a stale Y register after a message (DoDamage).
- The scenes below were each run through debug switches, not reached by
  playing the story to them: Giegue's intro and outro, the credits,
  PSI Teleport, the map, Live House, tombstone, transitions 2-7. Giegue's
  battle itself (winning it by singing) has not been played through.
- The credits' music is the credits engine running headless (audio dump
  has music throughout); not yet listened to.
- Control rebinding is not implemented (the options menu has display and
  sound settings only). Alt+Enter is not bound (F11 toggles fullscreen).
