# Notes on particular mods

## MOTHER 25th Anniversary Edition

An IPS patch for EarthBound Beginnings: redrawn graphics almost everywhere
(about 165 KB of CHR), a new title screen, a painted town map, a new
whirlpool scene, and a rebalance (enemy stats and groups, party stats,
area encounter rates). Put the `.ips` in the `mods` folder and turn it on
under Settings > Mods.

Everything it changes in PRG is data the port reads from the ROM: map and
title palettes, the map cursor, title tiles, enemy stats (`STATS_*`), battle
groups (`BATTLE_*`), party data, encounter rates, credits data and the
bank checksums. Its game code changes are few (found by tracing every
changed byte to the disassembly's source line): the town map no longer
flips its cursor (`sta shadow_oam+2` in `@MapCursorAttr` made NOPs, which
the port reads from the ROM and follows), and the anti-piracy checks are
disarmed (the port never acts on them). Its text (the Tomato translation,
quicker battle messages) is data the port reads too, so the rebalance and
the new script play as the patch intends. The Encounters, EXP and Money settings scale its rebalanced
values rather than the original game's; on Normal they leave them as they
are. (The port reports the changed bank checksums on stderr;
that is only a notice.)

Checked in widescreen (16:9), the patched game against the unpatched one,
with the port's debug switches (`M1_MELODY`, `M1_MAP`, `M1_SCENE`,
`M1_CUTSCENE`, `M1_ENDING`; see [DEVELOPING.md](DEVELOPING.md)):

| Screen | Patch changes | Widescreen |
|---|---|---|
| Melody scene | New wave pattern in CHR $44-$47 | Fills the width (the pattern is the same on every tile) |
| Town map | A painted landscape instead of graph paper | Plain sides in the map's backdrop colour (see below) |
| Whirlpool | New underwater art | Its water and seabed extend into the sides |
| Intro, title | New title logo | Fine (the logo sits in the 4:3 centre) |
| Giegue's cliff, ending | Unchanged | Fine |
| Live House, tombstone, Onyx Hook, lab explosion, flood | Field sprites / unchanged | Fine |

The town map: the port fills a wide screen's sides by repeating the
original map's graph paper. The 25th's map is a picture, so repeating its
edge made stripes of mountains. The port now checks that a picture's
lines really are a repeating pattern (77% of the original's 16-pixel strips
are its usual strip, 19% of the 25th's) and otherwise leaves the sides as
the backdrop, as the Cutscenes "Default" setting does. Real widescreen
margins for the painted map would need new art for its sides.
