# Settings guide

Open Settings with **Esc** (keyboard) or **Back** (Android). On a gamepad,
**Select** opens it on the title screen and the file select, and in a game
the command menu's **Setup** does. The game waits while it is open.
Changes apply at once and are saved to `pollyanna.ini` when the menu
closes. A line under the list explains the less obvious settings.

Every gameplay change the port makes is an option, off (or Default) unless
you turn it on.

**Save game** (in a game): saves to the game's slot, as calling Dad does,
when Settings was opened while walking around (not in a battle, a
conversation or a scene).

## Gameplay

- **Message speed, B, Start and Select action**: the game's own Setup
  screen, kept in the save file. B, Start and Select show only in a game.
  Message speed can be set on the title screen too: whatever you last
  chose, there or in a game, is given to every game you start or continue.
  Until you change it, each save keeps its own. (MOTHER (Japan) sets each
  save's speed on its file select instead, so there the row shows "-"
  outside a game.) A button can show your party's stats (Stats), open the map
  outdoors, or run while held. Message speed sets how fast all text
  appears: Normal, a new game's default, is the original one letter a
  frame; Slow and Slowest add a frame or two after each letter; Fast and
  Fastest write 2 or 4 letters a frame. It also sets the pause after each
  battle message (as in the original, which calls it fight message
  speed); with Remove battle delay that pause is shorter: 33, 25, 17 or
  5 frames from Slowest to Fast, none at Fastest.
- **Running**: Default holds the run button to speed up the whole field,
  NPCs included. Fixed makes only the party run. MOTHER (Japan) has no
  running: there the setting is Off (default), Default or Fixed, and
  Select or Start runs.
- **Autosave**: the game also makes Dad's save to the slot in play about 2
  seconds after you enter a new area or win a battle, and every 5 minutes
  otherwise, at least 30 seconds apart. It only saves while you are walking
  freely (no text, menu, script, vehicle or fade), and a "Saved" note
  appears for a moment. Loading continues from that spot. After a game
  over you wake up by the last phone you walked past, as if you had
  called Dad there (home if you have not passed one).
- **Map**: Original opens the game's town map (outdoors only, from the
  Map item or a button set to Map in Setup). New opens a map of wherever
  you are, drawn from the game's own map data: the overworld or a town,
  and indoors the room you are in (in Mt. Itoi's caves, all the caves
  its doors join, stacked like floors, to find the way through).
  The rooms with a way out are the ground floor. The game's data does
  not say which way stairs go; for the department stores, hotels,
  hospitals, Ninten's house, Twinkle School and the zoo the disassembly's
  names for the stairs do (UPSTAIRS, DOWNSTAIRS, the basement's), the
  Rosemary house's cellar is set from fan maps of it, and other stairs
  are taken to lead a floor away from the ground. Named stairs win over
  a way out, so an upper floor with its own exit (the zoo's) stays up.
  Rooms sit in the order the doors reach them. A blinking marker shows the party, big green dots the ways
  out into the open air, magenta dots other ways out (a cellar, another
  map), light blue dots the phones that call Dad, and the PSI Teleport places
  are named. It opens at a quarter of the game's size; A zooms to half
  and full size (drawn from the game's tiles pixel for pixel) and back.
  The D-pad scrolls; B, Select or Start closes. A place of more than 12 rooms (the
  Rosemary house), Magicant's underground (small enough not to get lost
  in) and a spot with only a few tiles near it have no map: the game's
  "This place is not on the map."
- **Buy multiple items**: in shops, choose how many to buy (up to 9, as many
  as you can pay for and the buyer has room for, or the whole party with
  Pass on items). US version only.
- **Party catch-up**: Ana, Lloyd and Teddy join at Ninten's level minus 2
  when they would be lower, as EarthBound's later friends do. They get
  there by the game's own level-ups (their own random stat growth),
  silently, start that level's EXP from zero, know every PSI the level
  allows and join with full HP and PP. Pippi, EVE and the Flying Men are
  unchanged.
- **Battles**: a page of its own in Gameplay, below.
- **EarthBound Features**: a page of its own at the end of Gameplay, all
  off by default.

### Battles

- **Encounters**: how often random battles start, by scaling each area's
  chance per step: None, Rare (a quarter), Fewer (half), Normal (default)
  or More (double). The game still lowers the chance for a while after
  each battle, so More gives fewer than twice as many.
- **EXP** and **Money**: what each defeated enemy gives, Half (rounded
  up), Normal (default), Double or Triple. The win message shows the
  changed amounts.

  With mods: Encounters, EXP and Money scale whatever the game's data says,
  after any mods are applied. A mod that rebalances encounter rates,
  EXP or money (MOTHER 25th Anniversary Edition does) sets the new
  baseline, and the settings work on top of it: Normal plays the mod as
  its author intended, and Double doubles the mod's values, not the
  original game's. An area's encounter chance can't go above 255 in 256
  per step, and the money from one battle stops at $65,535.
- **Remove battle delay**: battles stop waiting on themselves, as in
  EarthBound: attack and PSI sounds play on while the battle goes on, a
  hit flashes the enemy once and shakes the screen once, a wounded marker
  comes on without blinking, there's no pause between rounds, and the
  battle view slides to the command menu four times as fast. The pause
  after each message stays, shorter, by the Message speed (Gameplay). Rolling HP
  turns it on too (the row shows On and can't be turned off then), so a
  big hit is still rolling when your turn comes.

### EarthBound Features

- **Talk button**: the port's own button, EarthBound's L. It talks to
  the person in front, or checks what is there when there is no one to
  talk to (presents, signs, or the usual nothing-here message), without
  the command window. A still opens the command window as in the
  original. On Android the touch TALK button shows only while this is
  on.
- **Phone storage**: like EarthBound's Escargo Express, a phone away
  from home asks "Who would you like to call?" before Dad's call. Dad
  goes on as usual; Minnie keeps or hands back items as she does at
  home, from the same closet. B hangs up. The home phone and the story
  calls go straight to Dad (Minnie is at home to talk to). US version
  only.
- **Visible enemies**: as in EarthBound, random battles no longer start
  out of nowhere: enemies appear on the map (around you as you arrive
  somewhere, then just past the edge of the screen as you walk), and their
  battle starts when one touches you. They follow EarthBound's rules (from
  its code): every enemy of a group appears, up to 10 at once; some kinds
  stand still and some wander about, and within about 8 steps they chase
  you in short bursts (finding their way round trees and walls, which
  EarthBound's don't), while much weaker ones run away (an enemy's
  outline is red while it chases you, blue while it runs, black
  otherwise); they vanish once
  you're well away. Who strikes first depends on how you meet: an enemy
  walking into you from behind brings a red swirl and the enemies' free
  round; one not coming at you, while you aren't walking away from it, a
  green swirl and yours. Other enemies of the kinds in its battle walk
  over during the swirl and join if they get there in time (the swirl
  waits up to 2 seconds for them). After any battle, won or run from, the
  enemies in it blink three times and go, and you can't be touched for 2
  seconds (you walk through enemies then, and stay untouchable until
  you're clear of them). Enemies don't stand on doors, stairs or holes.
  While a used Repel Ring lasts, a group too weak for Ninten's level blinks
  away when it touches you instead of fighting, for one of its charges.
  Each area keeps its own enemies, drawn from their battle
  pictures in your ROM, and Encounters still sets how many. MOTHER's
  enemies have no level, so an enemy runs away when the weakest standing
  member's bash would knock it out (some, at random, already when the
  strongest's would), as Instant win measures. US version only.
- **Instant win**: as in EarthBound, a random encounter is won at once
  when the party is sure to win the first round. There is no swirl or
  battle screen: the touch brings a flash and a blow, and the game's own
  win and reward
  messages (levels and stats, PSI, an item left behind) show in a
  dialogue box, in the ROM's words (MOTHER Restored's too). Members who are down,
  stoned, paralysed, poisoned, confused or have a cold don't count, and
  there must be at least as many who do as enemies. Never when the
  enemies strike first. When you strike first (a green swirl with
  Visible enemies), your members, strongest first, must be able to knock
  out every enemy, most HP first, with one bash each (MOTHER's: Offense
  less half the Defense). Otherwise the slowest member must be at least as
  fast as the fastest enemy, and the weakest member's bash must knock out
  every enemy. The usual rewards are given, not scaled by the EXP and
  Money settings (those are for battles fought).
  Scripted and boss battles never count.
- **Rolling HP**: as in EarthBound, a party member's HP and PP roll to
  what they will be instead of changing at once, about 6 a second
  whatever the message speed (so a big hit is still rolling when you get
  to act), and at half speed while that member chooses a command (in
  real time with fast-forward on). It turns on Remove battle delay
  (Battles), so the battle doesn't wait on its sounds and shakes and the
  menu comes back sooner; battle messages keep their pause (Message speed).
  Nothing rolls while a message waits for a button. Nobody falls until their HP reaches 0, so
  after a big hit there's time to heal: a heal raises where the HP is
  heading. When the last enemy falls, HP still falling stops where it is
  (someone at 0 who isn't down yet gets 1) and the battle waits for HP and
  PP still rising. An enemy that explodes or bursts into flames as it
  falls (Big Woodoh, Dust Ball, Energy Robot, Super Energy) still hurts
  in full, even when the last enemy falls after it: the last one's blast
  comes after the meters stop, as in EarthBound, the battle waits for the
  damage to roll down (quickly), and anyone it takes to 0 collapses
  before the win. US version only.
- **Pass on items**: when someone's Goods are full, a bought or
  given item goes to the next member with room (what still does not fit
  is paid back).
- **Unequip**: Start on the State screen takes off a weapon, coin, ring
  or pendant (it goes back to Goods if there is room).
- **Info bar**: a line under the game's menus shows what the
  highlighted entry means: in Goods, what equipping it would do
  ("Equip: Offense 20 to 24", or that it cannot be equipped); in shops,
  for each party member who can wear it, an up or down arrow and the
  difference from what they wear now; in PSI, its PP cost; on the State
  screen, the EXP to the next level.
- **Preset names**: the name entry screen gets EarthBound's "Don't
  Care". It fills in the official name (Ninten, Ana, Lloyd, Teddy,
  Steak); picked again, it goes through a few other names. Every name
  starts blank, as in the US release (MOTHER Restored fills some in).
  It is used the next time you name the party (a new game).

## Graphics

- **Fullscreen, Window size, VSync.**
- **Second screen** (only shown with two or more screens): a second
  window, opened on a monitor other than the game's; on Android, the
  other screen of a dual-screen handheld, or a monitor plugged in by
  USB-C or HDMI. It has three pages,
  picked from the tabs along its top:
  - **Map**: the new map of where the party is, following them
    smoothly as they walk. Drag it with the mouse (or a finger on a touch screen) to look
    around, and tap Follow to go back to the party. Zoom with the slider
    on the right, its + and -, or the mouse wheel. A new place starts at
    the game's own size (a house) or half of it (a town, the overworld).
  - **State**: each member's stats, as on the game's State screen, and
    how much more EXP they need for their next level; below them, the
    eight melodies (a note for each one learned).
  - **Goods**: each member's items and what they wear. Tap an item for
    Use, Eat, Give, Drop and Look (only what the Goods menu would offer:
    a member who is down can only give or drop). The action happens in
    the game as if you had picked it from the command window, the next
    moment you could open it; while you can't (in a battle, talking, in
    a menu), the screen says so. Its windows (the item's description,
    Who?, what happened; not the command window, Cash or names) open on
    the second screen rather than over the game; tap a choice in them, or
    tap to go on. The money in hand is along the bottom. The same item used from the
    game's own Goods menu shows them on the game's screen as usual
    (with MOTHER (Japan), always there).

  Closing the window turns the setting off. The Fullscreen key (F11) with it
  in front makes it, and not the game, fill its monitor. Unplugging the other monitor closes it; it comes back
  when the monitor does. On Android it is a picture on the other screen
  that you touch (no closing or F11); leaving the app takes it off the
  other screen until you come back, and touching it leaves the controls
  with the game.
- **Aspect ratio**: Auto follows the window from 4:3 up to 21:9; or pick
  4:3, 16:9, 16:10 or 21:9. In the ini, `max_width` (default 640) caps how
  wide Auto goes.
- **Scaling**: Pixel perfect (whole-number multiples, centred) or Fit
  (fills the window; the last fraction is smoothed so pixels stay even).
- **Pixel shape**: Square or NES 8:7.
- **Cutscenes**: Extended lets full-screen pictures (the town map,
  Giegue's cliff, the whirlpool, Queen Mary's stage) continue into a wide screen's sides;
  Default keeps black bars.
- **Motion smoothing**: with On, the picture is drawn once per monitor
  refresh while the game still runs at 60 frames a second, so speed, music
  and timing are unchanged. Between game frames the walking field and its
  sprites are drawn at in-between positions (moved, not blended), which
  helps on 120 Hz and faster screens. It shows the picture about 16 ms
  later. Battles, windows, menus and full-screen scenes are unchanged.
- **Sprite flicker**: Removed draws every piece of every character, always
  in the same order, instead of the game's alternating order and the
  NES's 64-piece limit. (The port never had the 8-sprites-a-line limit.)

### Screen style

The picture's look has a page of its own at the bottom of Graphics.

- **Window flavour**: the colour inside the game's text windows, as in
  EarthBound: Plain (black, as the original), Mint, Strawberry, Banana or
  Peanut. Only the windows change; battles' black backdrop stays.
- **Colours**: the NES palette. Original is the FCEUX table. NTSC TV,
  Sony TV, Monitor and Soft are worked out from the NES video signal as
  a TV would decode it (Bisqwit's NES palette generator): NTSC TV with
  the FCC colour matrix; Sony TV with Sony's CXA2025AS chip and the
  colour turned up, warmer and richer; Monitor with a studio monitor's
  deeper contrast; Soft with the colour turned down. RGB is the RGB chip
  of the PlayChoice-10 and Sharp's C1 Famicom TV: crisp and bright.
- **Screen filter**: None, Smooth, Scanlines, CRT, Rounded or LCD.
  Rounded rounds off jagged edges: the picture is enlarged twice with
  Scale2x (a corner takes its neighbours' colour where they form a
  diagonal) and then smoothed to the screen. LCD draws a thin grid
  between the pixels, like a handheld's screen (from 3x, so the lines are
  thinner than the pixels). Smooth draws the picture
  sharp at twice its size and then smooths it as a whole. Scanlines draw
  each of the 240 lines as a beam, brightest in its middle; **Scanline
  strength** (1-10) sets how dark the gaps are. CRT is
  [Lola Retro](https://github.com/zoran123456/lola-retro)'s NES preset
  (its lite version): the NES's video signal through the cable to a TV,
  its electron beam, slot mask and glass glow. **Video signal** picks the
  cable. **Screen curve** (Flat or 1-10)
  bends the glass; 5 is the preset's curve. Both need the picture to be at
  least 480 pixels tall. The whole picture is shown (no overscan), since
  the game's menus reach its edges. The port draws with the GPU (Vulkan,
  Direct3D 12 or Metal); where that isn't available CRT falls back to a
  simpler CRT drawn with scanlines and an aperture grille.
- **Video signal**: the cable to the TV, simulated by Lola Retro with any
  screen filter. RGB is the sharp pixels. Composite, the NES's own cable,
  bleeds colour sideways at edges and thin details. S-Video is sharper
  than composite without its rainbows; RF (the aerial lead) is the
  softest, with noise and a slight wobble. Without a GPU, Composite and RF
  are drawn by the port's own simpler filter and S-Video looks like RGB.

## Audio

Master, music and sound volumes; mono or stereo (stereo puts the two pulse
channels a little left and right); tone: Default, Soft (rounds off the high
notes like a TV speaker) or Enhanced (RetroArch's ChipTune Enhance: fuller
lows and highs, a slight echo).
Fast-forward keeps music and sound at normal speed and pitch.

**Drums in menus** (off by default): the game mutes the drums whenever a
window is open (the command menu, a dialogue, a shop), so a song loses its
percussion until the window closes. Settings counts as one too. On keeps
the drums playing.

**In background**: play or mute while another window is in front.

## Controls

Rebind every action to two keys and one gamepad button or trigger (A:
change, Select: clear, or Reset to defaults). A key or button can only do
one thing, so binding it takes it off its old action. The left stick always
moves, and Esc always opens Settings. On a gamepad, Select opens it on
the title and file select, and in a game the game menu's Setup command
does; the Settings action can also have a button of its own (the Guide
button, say). While
a button is being bound, waiting 5 seconds cancels. Button names and
prompts follow the gamepad used last: Xbox, PlayStation or Nintendo
labels, or the keyboard keys.

**Rumble** (off by default) makes gamepads rumble when a battle starts,
when you hit, defeat or use PSI on an enemy, when the party is hit (a
SMAAAASH!! hardest), on a level up, on a landmine, in earthquakes and
other shaking scenes, and a light tap with each note of the equip sound.
The page scrolls to show it.

**Tap to walk**: touch or click a place on the field and the party walks
there, round walls, trees and houses (as far as about a screen and a
half); hold and drag, and they follow your finger or the pointer. Tap a
person or a thing and they walk up to it (round anyone in the way),
turn to them and talk to it or check it, following someone who wanders,
next to them or across a counter; tap a door or stairs, or the door's
picture on the wall, and they go in. Once you play this way, MENU (the
command window; out of a menu again), SETTINGS and TURBO show along the
top, as nothing else would open them.
In a menu, tap a choice to pick it (the Goods list straight from the
command window: tap the item); tap outside the windows to go back. While
a message waits, a tap goes on; a right click is B. Settings' rows can be
tapped too, and outside its window goes back. Any key or gamepad button takes over at once. (On a computer the
pointer shows while you move the mouse; a key hides it.)

**Touch controls** are the on-screen D-pad and buttons (with MENU,
SETTINGS and TURBO along the top). Auto (the
default) shows them when you touch the screen, from the start on
Android; keys or a gamepad hide them again. On shows them always, even
with a gamepad (a handheld with its own buttons and a touch screen); Off
never. A touch beside them walks, as above.

Gamepads can be plugged in and out while playing. SDL's own drivers are
used, so Valve's Steam Controller and the Steam Deck work without Steam. The
new Steam Controller works on a USB cable; through its wireless Puck it
acts only as a mouse and keyboard.

## Accessibility

All off by default.

- **Reduce flashing**: battle hits no longer flash the screen, the
  battle-start, tombstone and landmine flashes are a steady grey, Giegue's
  lightning is gone, and the melody scenes and Giegue's song change colour
  under 3 times a second.
- **Screen shake**: off keeps the screen still on hits and earthquakes.
- **Colour filter**: Protanopia, Deuteranopia or Tritanopia recolour the
  palette so colours that look alike to you are told apart.
- **Run button**: Toggle makes Setup's Run button switch running on and
  off.

## Language

The language of Settings and the port's own text: Auto (English, or
Japanese with MOTHER (Japan)), English, or a translation in the `lang`
folder ([TRANSLATING.md](TRANSLATING.md)). Shown only when there is a
choice. The game's own text comes from the ROM or a mod.

## Mods

Your mods from the `mods` folder, each on or off. MOTHER Restored's
patch is listed as "MOTHER Restored" and, when on, plays the whole hack.
With more than one mod on, the page warns that using more than one mod at
once may cause problems: mods are made on their own, not to go together.
See [the README](../README.md#mods) and
[MOTHER_RESTORED.md](MOTHER_RESTORED.md).

## Return to title screen, Quit game

Back to the title (in a game) or quit, after a warning that anything since
the last save will be lost (No is under the cursor).

## MOTHER (Japan)

MOTHER (Japan) has no Setup screen and none of the US release's English
names, so Setup's rows, Buy multiple items, Phone storage, Visible
enemies, Rolling HP, Pass on items, Unequip, Info bar, Preset names and
MOTHER Restored are hidden and off when it is played.
Settings is shown in Japanese there. In a game it opens with Esc, Android's
Back, the touch button, or on a gamepad the top face button (Y on Xbox,
triangle on PlayStation, X on Nintendo). Controls can move it to another
button; clearing it goes back to the top one, or to the next free button if
that one does something else.

## pollyanna.ini

Everything above is also in `pollyanna.ini` next to the program, with a
comment on each line; edit it while the game is closed. Saves go to
`pollyanna.srm` next to the program (the battery format emulators use, so an
existing `.srm` can be copied in), written whenever the game saves; quitting
without saving leaves it alone. If the file is cut short (the PC went off
while it was being copied, say), the game says so, plays the saves that are
still whole, and keeps the damaged file as `pollyanna.srm.damaged`. Both stay next to the program whatever folder
it is started from. (A folder it was started from before, with a save or
settings of its own and none next to the program, stays in use; so does the
starting folder when the program's can't be written to.)
