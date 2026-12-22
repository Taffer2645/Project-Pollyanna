# MOTHER Restored

The port supports MOTHER Restored v2.0 as a mod. It's a hack by pancakes,
with the translation and the Easy Ring from Tomato's MOTHER 1+2 fan
translation. The patch isn't included; it comes from
[Romhacking.net](https://www.romhacking.net/).

It needs the US version.

## Playing it

1. Put `MOTHER Restored v2.0.bps` in the `mods` folder, next to the program.
2. Turn on **MOTHER Restored** under **Settings > Mods**.
3. Restart the game.

## What it changes

- **Graphics**: the title screen, characters and more, closer to the Japanese
  game.
- **Text**: the fan translation, with its own font and bigger windows.
- **Easy Ring**: a present in Ninten's house that makes levelling up quicker
  while you wear it.
- **Bug fixes**: Minnie's colours in the ending, a wrong name in one battle
  message, and the guitarist in Magicant who checks Ninten's level.

## The Easy Ring

The port makes the ring gentler than the original mod does. To change that,
close the game and edit the `[easy_ring]` section of `pollyanna.ini`. For the
mod's own ring, use the last column (`patch` is a word you type):

| Setting | The port's | The mod's own |
|---|---|---|
| Random battles (`ring_encounters`) | 70 (percent) | `patch` (about a quarter) |
| EXP (`ring_exp`) | 250 (percent) | 400 |
| Money (`ring_money`) | 200 (percent) | 200 |
| Defense (`ring_defense`) | 8 | `patch` (said to be 28) |
| Steps without a battle after each one (`ring_safe_steps`) | 10 | 0 |

## For developers

**Building it in**: put the `.bps` in `assets/mods/` (git ignores it) before
you build, and it becomes part of the program, turned on. The public builds
leave it out with `-DM1_BUILTIN_RESTORED=OFF`.

**How it works**: the port never runs the ROM's code. The mod's data is copied
over the player's ROM in memory, and its code changes are written again in C,
used only when the mod is on.

- `src/mods/mods.c` applies the patch when the game starts.
- `src/mods/restored_text.c` has most of the translation's text and window
  changes. Comments there, and wherever they're used, give the patch's own
  addresses.
- `tools/mods/gen_restored.py` compares the patched and original ROMs, and
  writes the list of what changed to `src/mods/restored_features.inc`.
