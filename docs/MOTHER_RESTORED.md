# MOTHER Restored support

MOTHER Restored v2.0 is supported as a mod. The patch is
not part of this repository: get it from Romhacking.net. At startup the port
applies it in memory to the player's own ROM, which it still reads at
runtime.

**Credits:** MOTHER Restored, hacking by pancakes. Original translation and
original design of the Easy Ring by Tomato (the MOTHER 1+2 fan
translation).

## Setup

Put `MOTHER Restored v2.0.bps` in `assets/mods/` before building (that
folder is ignored by git) and a build with `-DM1_BUILTIN_RESTORED=ON` (the
default for local builds) has the patch built in, so nothing is needed
beside the program. Otherwise, and in the public GitHub builds, put `MOTHER Restored v2.0.bps` (or the same patch under another
name) in a `mods` folder next to the program or in the working directory.
It shows up in Settings > Mods as "MOTHER Restored", like any other
mod: turn it on and the whole hack is played from the next start (a
built-in copy starts on). Your other mods go over it.

What it brings, and what the port does for each part:

| Part | What it is |
|---|---|
| Graphics | Title screen, sprites and other redrawn graphics |
| Font | The patch's font |
| Translation | The fan translation: script, names, windows, word wrap |
| Easy Ring | Easy Ring (a present in Ninten's house). The port rebalances it while worn: 70% of the random battles, EXP x2.5 and money x2 (per step walked: 1.75x the EXP, 1.4x the money), Defense +8 and 10 steps without a random battle after one. MOTHER Restored's own (about a quarter of the battles, EXP x4, money x2, reportedly Defense +28) is `ring_defense = patch`, `ring_encounters = patch`, `ring_exp = 400`, `ring_money = 200`, `ring_safe_steps = 0` in the `[easy_ring]` section of `pollyanna.ini` |
| Fixes | Bug fixes: Minnie's palette in the ending, the name in the recoil death message (Lloyd after a Super Bomb), and the Magicant guitarist checking Ninten's level. (Drums playing while a window is open is now its own option: Settings > Audio > Drums in menus.) |

## How it works

`tools/mods/gen_restored.py` applies the patch to the US ROM, diffs the
two, and assigns every changed byte to a feature. It does this by
location: CHR bank, PRG bank, and the label from
`src/generated/rom_symbols.h`. The output, `src/mods/restored_features.inc`,
lists only file offsets. At startup, `mods_apply()` (`src/mods/mods.c`)
does the following:

1. Applies the patch.
2. Copies each part's offsets from the patched image.
3. Keeps the patched image for feature code (`mod_patch_prg`).

The port never runs ROM code. Code changes in the patch are therefore
ported to C and gated by `mod_on()` / `RT_ON()`. Data the port already
reads from the ROM comes from the copied ranges.

### Translation code (ported from the patch)

The C ports are in `src/mods/restored_text.c`, plus hooks at the call sites.

- **Text engine (fixed bank)**
  - Line buffers start at $15 with a stride of $2F.
  - The scroll copies $BC bytes.
  - The CHR text read is $50 bytes.
  - Rows are padded only when a prompt sets a width in $04 ($FF19; yes/no prompt $BFC9, custom prompts $BFBC).
- **Windows**
  - Five window and tilepack addresses moved (`rt_window`).
  - Messages listed at bank $13 $BF6C use a tall window (`rt_message_window`, $BF43).
  - Message ids come from $FA/$FB (stored by GetTextData, $FEC3).
- **The first dialogue line is saved and restored** while these reuse the NMI queue ($FEA2/$FEB1):
  - menus (Goods, storage, shop, name registration)
  - the battle party bar
- **Overworld**
  - Text breaks at the window's start column.
  - Number entry is one column to the right.
  - New storage and teleport titles.
  - Blank name letters show '.' instead of '?'.
  - The shop's price column moves by one.
  - The choicer column fix ($FECE).
  - Message $2E is redirected for items $4E-$52 ($BFA7).
- **Naming screen (bank $14)**
  - The WRAM data moved.
  - Blank letters show '.'.
  - The intro text is placed differently.
- **Items**
  - Item names start with `[21 98 05]`, a pointer to an article command that $8BE5 writes at $0598.
  - This runs for overworld item text ($FEED), battle item names ($FEF2) and BINST3 ($FEE8).
- **Battle**
  - Messages are word-wrapped at 27 characters by the bank 0 routine at $8AD0 (`rt_battle_wrap`).
  - Enemy letters become " A" / " B" ($FEDD).
  - The message column moves, and the status marker moves to x=$58.
- **Other**
  - SUPRESS_INPUT waits on $E5.
  - The title's copyright check is disarmed ($06 = 0), as the patch does; the wrap uses $06.

Not ported (no effect in the port):
- The patch moves the palette buffers ($0500 -> $0520/$0560) to make room for the saved line. The port keeps the line in C instead.
- Anti-piracy and bank-validation changes.

One known deviation: in the patch's battle wrap, a one-byte number with
the value 0 runs into the following command. The port prints "0" instead.
