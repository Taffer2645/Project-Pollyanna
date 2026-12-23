# MOTHER 25th Anniversary Edition

This mod gives the game new graphics almost everywhere, a new title screen, a
painted town map, a translation by Tomato and rebalanced battles. It works
with the US version of the game.

## Playing it

The mod isn't included, so you'll need to download it first.

1. Put its `.ips` file in the `mods` folder, next to the program. If there's no
   `mods` folder, make one.
2. Turn it on under **Settings > Mods**.
3. Restart the game.

Two things to know:

- Leave **Encounters**, **EXP** and **Money** on Normal, so battles are as hard
  and as rewarding as the mod's author meant them to be.
- In widescreen, the town map has plain areas at the sides. The mod's picture
  is only as wide as the original screen.

## For developers

Nearly everything the mod changes is data, which the port
reads from the patched ROM. Its few code changes are for the town map's
cursor, which the port follows, and the anti-piracy checks, which the port
ignores. A message about changed bank checksums in the console is only a
notice.
