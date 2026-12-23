# MOTHER Restored

MOTHER Restored is a mod by pancakes that brings the game closer to the
Japanese original. Its translation and its Easy Ring come from Tomato's MOTHER
1+2 fan translation. The port supports version 2.0, and you need the US version
of the game to use it.

The mod isn't included. You can download it from
[Romhacking.net](https://www.romhacking.net/).

## Playing it

1. Put `MOTHER Restored v2.0.bps` in the `mods` folder, next to the program. If
   there's no `mods` folder, make one.
2. Turn on **MOTHER Restored** under **Settings > Mods**.
3. Restart the game.

## What it changes

- **Graphics**: the title screen, the characters and more look closer to the
  Japanese game.
- **Text**: it uses the fan translation, with its own font and bigger windows.
- **Easy Ring**: there's a present in Ninten's house with a ring inside. While
  you wear it, you level up more quickly.
- **Bug fixes**: it corrects Minnie's colours in the ending, a wrong name in one
  battle message, and the guitarist in Magicant who checks Ninten's level.

## The Easy Ring

In the port, the ring's effects are gentler than in the original mod. If you'd
like to change them:

1. Close the game.
2. Open `pollyanna.ini`, next to the program, in a text editor.
3. Find the `[easy_ring]` section and change the numbers.

To make the ring work as it does in the original mod, use the values in the
last column. Where it says `patch`, type that word instead of a number.

| Setting | In the port | In the original mod |
|---|---|---|
| Random battles (`ring_encounters`) | 70 (percent of normal) | `patch` (about a quarter) |
| EXP (`ring_exp`) | 250 (percent of normal) | 400 |
| Money (`ring_money`) | 200 (percent of normal) | 200 |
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
