# Working on this project

- Ground every ported routine in the disassembly (`tools/disasm/src`, a copy
  of mother-main that rebuilds the US ROM byte-for-byte). Name C functions
  after the routine they port and cite the label in a comment.
- Keep game state in `g_ram` / `g_wram` with the original layout so frames
  can be diffed against the recomp. Native-only state lives outside them.
- Never copy ROM bytes into the source. Read data from the ROM at runtime via
  `rom_symbols.h` offsets.
- Gameplay changes are options, off by default.
- Verify with headless scripts (`tests/`, `--headless --script`) and report
  only what was run and observed.
- The recomp (a static recompilation of the ROM, not in this repository) is
  the reference to diff frames against.
