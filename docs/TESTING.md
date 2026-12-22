# Testing checklist

What to try on each kind of device before a release, and the things the
automated tests can't see. The port's own tests run without a window
(`--headless --script`, see [DEVELOPING.md](DEVELOPING.md)); everything
below needs real hardware. Report problems with the
[bug report form](../../../issues/new/choose),
attaching `pollyanna.ini` and, if it helps, your save (`pollyanna.srm`).
Never a ROM.

## Everywhere

- [ ] First start asks for the ROM; the next start doesn't.
- [ ] A save from an emulator (`.srm`) loads and carries on.
- [ ] Saving with Dad, quitting and starting again keeps the save.
- [ ] Settings opens (Esc / Select on the title and file select / Setup in a game / the touch button) and every page
      can be reached and left with the controller alone.
- [ ] Fullscreen on and off; Window size; Aspect ratio Auto follows the
      window from 4:3 to 21:9.
- [ ] Each Screen filter, including CRT (it needs the GPU renderer: if it
      looks like Scanlines instead, say which GPU and driver).
- [ ] Motion smoothing on a 120 Hz or faster screen: walking looks smooth,
      no stutter or tearing with VSync on.
- [ ] Sound: music and effects, Music and Sound volume, no crackling;
      the sound comes back after the window is minimised and restored.
- [ ] Fast-forward (hold) speeds up, and the music stays at normal pitch.
- [ ] A battle, a level up, a shop, the phone, the train, and a door into
      and out of a building.

## Controllers

- [ ] Tap to walk, with a finger and with the mouse: the party walks
      round trees and houses to the place; held, they follow; a person
      tapped is walked to and talked to; a door, gone through; a tap in a
      message is A, a right click B; a key stops it.
- [ ] Touch controls On: shown even with a gamepad; a tap beside them
      still walks.
- [ ] Menus by touch: Command, Goods, an item, its action, a yes or no,
      a shop, a battle's commands; outside the windows goes back.
      Settings rows by touch.
- [ ] Sound on a phone: no crackle while walking, in battle and with the
      second screen on.

- [ ] Xbox, PlayStation and Switch Pro controllers: buttons match the
      prompts in Settings > Controls, and rebinding works.
- [ ] Rumble (Settings > Controls) on a hit and in an earthquake.
- [ ] Unplugging and replugging a controller mid-game.

## Windows

- [ ] The zip runs on a PC without Visual Studio installed.
- [ ] SmartScreen's warning appears (the program isn't signed): note what
      it says, for the README.

## macOS

- [ ] Apple Silicon and Intel, if you have both.
- [ ] Opening an unsigned app: note the steps macOS asks for, for the
      README.
- [ ] Retina scaling: the picture is sharp, not blurry.

## Linux

- [ ] Wayland and X11 sessions.
- [ ] Steam Deck: in Game Mode (added as a non-Steam game) and Desktop
      Mode; 1280x800 fills the screen (16:10); everything works with the
      Deck's controls alone, Settings included.

## Android

- [ ] Phones with different shapes (tall, notched, a punch-hole camera):
      nothing important under the notch; the touch controls are reachable.
- [ ] Tablets, and handhelds with built-in controls.
- [ ] Choosing the ROM on first start.
- [ ] Leaving the app (home button) and coming back days later: the save
      and settings are kept even if Android closed it.
- [ ] Turning the device: the picture follows, or stays as set.
- [ ] The Back swipe (gesture navigation) opens and closes Settings every
      time.
- [ ] Quit game, then the app's icon: the game starts again on the first
      tap.
- [ ] Changing the display size in Android's settings with the game open:
      it's still where it was on return. (Android itself closes the game
      when the system's theme or icon colours change.)
- [ ] Installing a new version over the old keeps the save (only with
      the same signing key: a build from your own PC and a release can't
      replace each other).

## Second screen (two monitors)

These haven't been tried on real hardware yet.

- [ ] With one monitor, Settings > Graphics has no Second screen row.
- [ ] With two, it has; turning it on opens the window on the monitor the
      game isn't on.
- [ ] Map: follows the party; dragging with the mouse moves it, Follow
      brings it back; the slider, + and - and the mouse wheel zoom.
- [ ] Map on a touch screen: dragging and the slider with a finger; a
      second finger doesn't move it.
- [ ] State: the numbers match the game's own State screen.
- [ ] Goods: Use and Eat a healing item from the second screen; Give to
      another member (the game asks Who? on the main screen); Drop and
      Look. During a battle or a conversation it says "Can't do that now".
- [ ] The keyboard still plays the game after clicking in the second
      window.
- [ ] F11 in the second window fills its monitor (only its own; held down,
      it doesn't flicker); closing it turns the
      setting off; unplugging the second monitor closes it, plugging it
      back opens it again.
- [ ] Mixed scaling (one monitor at 100%, the other at 150% or 200%): the
      second window is sharp and clicks land where they should.

## Second screen (Android)

Not tried on a real device yet.

- [ ] On a phone alone, Settings > Graphics has no Second screen row.
- [ ] On a dual-screen handheld (or with a monitor on USB-C or HDMI) it
      has; turning it on shows the second screen on the other screen,
      sharp and centred.
- [ ] Touch on it: the tabs, dragging the map, the slider, Goods actions.
- [ ] Look at or use an item from it: the text opens on the second
      screen, not the game's; a tap goes on. From the game's own Goods
      menu it opens on the game's screen.
- [ ] After touching it, the built-in controls (or a controller) still
      play the game.
- [ ] Home and back: it leaves the other screen and comes back with the
      app; unplugging and replugging a monitor; it comes back after that
      screen turns or changes resolution.

## Mods and translations

- [ ] MOTHER 25th Anniversary Edition and MOTHER Restored, each on its own.
- [ ] A mod made with `--export-data` (try
      [Tougher start](../examples/mods/Tougher%20start)).
- [ ] A `music` folder with `.ogg`, `.mp3` and `.wav` files.
- [ ] A translation in `lang` ([TRANSLATING.md](TRANSLATING.md)):
      Settings > Language switches to it at once.
