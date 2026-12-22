# Tougher start

An example of a mod made only of data files: no patch, no ROM editor and
no script. Copy this folder into your `mods` folder and turn it on under
Settings > Mods.

- `enemies.txt`: the Crow, Snake, Hyena, Centipede (now the Megapede) and
  Stray Dog have more HP and Offense and give more EXP and money.
- `items.txt`: the Hamburger and Bread cost less.
- `text.txt`: Minnie's juice line, and the message a battle starts with.

Each file holds only what the mod changes. `ProjectPollyanna --export-data`
writes the full files from your ROM to start your own; see
[the modding guide](../../../docs/MODDING.md#data-files).

It has no graphics: the PNGs come from your own ROM, so a mod that changes
graphics carries the banks it changes.
