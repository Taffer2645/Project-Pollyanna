# Testing checklist

These are things to try on real devices before a new version comes out, because
the automated tests can't check them. You don't have to do them all: every one
helps.

If you find a problem, please fill in the
[bug report form](../../../issues/new/choose). Attach your settings file
(`pollyanna.ini`), and your save (`pollyanna.srm`) if it helps to show the
problem. Never attach a ROM.

## Everywhere

- [ ] With no ROM in the program's folder, the first start asks for it. The
      next one doesn't.
- [ ] A save from an emulator (`.srm`) loads.
- [ ] Save with Dad, quit and start again: the save is there.
- [ ] Every Settings page can be opened and left with just a gamepad.
- [ ] Fullscreen, Window size and Aspect ratio work. Auto follows the window.
- [ ] Each Screen filter works. If CRT looks like Scanlines, note the
      graphics card and driver.
- [ ] Motion smoothing on a 120 Hz or faster screen: walking is smooth.
- [ ] Sound has no crackling, and comes back after minimising the window.
- [ ] Fast-forward speeds up the game but not the music.
- [ ] Play a battle, a level up, a shop, a phone call and the train.

## Gamepads

- [ ] Xbox, PlayStation and Switch Pro: the button names in Settings match.
- [ ] Changing a button works.
- [ ] With Rumble turned on in Settings, it works on a hit and in an
      earthquake.
- [ ] Unplug a gamepad mid-game and plug it back in.

## Touch and mouse

- [ ] Tap to walk, and hold to keep walking.
- [ ] Tap a person to talk, and a door to go in.
- [ ] Tap through the command menu, Goods, a shop, a battle and Settings.
- [ ] Tap outside a window, or right-click, to go back.
- [ ] Touch controls set to On stay on with a gamepad.

## Windows

- [ ] The zip runs on a PC that has never had Visual Studio or Visual C++
      installed.
- [ ] The steps in the README get past the warning for unsigned programs.

## macOS

- [ ] It runs on Apple Silicon and on Intel.
- [ ] The steps in the README get past the warning for unsigned programs.
- [ ] The picture is sharp on a Retina screen.

## Linux

- [ ] It runs on Wayland and on X11.
- [ ] Steam Deck, in Game Mode and Desktop Mode: the picture fills the
      screen, and the Deck's own controls do everything.

## Android

- [ ] Nothing important is under a notch or camera hole.
- [ ] It works on a tablet, and on a handheld with built-in controls.
- [ ] Leave the app for a few days: the save and settings are still there.
- [ ] Turn the device: the picture follows.
- [ ] The Back swipe opens and closes Settings every time.
- [ ] Quit, then open the app again: it starts on the first tap.
- [ ] Change the display size in Android's settings while playing: the game
      carries on. (Changing the theme colours does close it. That's Android.)
- [ ] Installing a new version keeps the save. (Both must be signed with the
      same key.)

## Second screen

The [settings guide](SETTINGS.md#second-screen) says what it does. It's been
used on one dual-screen Android handheld, but not yet on two monitors.

- [ ] The option only shows when there's a second screen.
- [ ] Map follows the party. Dragging, Follow and zooming work. A second
      finger doesn't move it.
- [ ] State matches the game's own State screen.
- [ ] Goods: use, eat, give, drop and look at an item. The messages show on
      the second screen, and a tap moves them on. In a battle it says "Can't
      do that now".
- [ ] You can still play with the keyboard or gamepad after touching it.
- [ ] Unplug the second screen and plug it back in: it comes back.
- [ ] **Two monitors**: it opens on the one the game isn't on. F11 fills only
      that one. Closing it turns the option off. It's sharp when the two
      monitors have different scaling.
- [ ] **Android**: it goes away when you leave the app, and comes back with
      it.

## Mods and translations

- [ ] MOTHER 25th Anniversary Edition and MOTHER Restored, one at a time.
- [ ] The [Tougher start](../examples/mods/Tougher%20start) example.
- [ ] A `music` folder with `.ogg`, `.mp3` and `.wav` files.
- [ ] A [translation](TRANSLATING.md): Settings changes to it at once.
