# Status

The port is finished, and you can play the whole game. This page lists what has
been tested so far, and what hasn't. If you'd like to help, the
[testing checklist](docs/TESTING.md) has things to try on real devices.

## Tested

By playing:

- EarthBound Beginnings (US), from start to finish.
- MOTHER Restored, from start to finish.

By automated tests, which play the game by themselves and look for problems:

| What | Result |
|---|---|
| All 557 doors, stairs and holes | No crashes, hangs or getting stuck |
| All 164 enemy groups | Every battle starts and ends |
| Every person, sign and present, in the US version, EarthBound Zero and MOTHER (Japan) | No crashes or hangs |
| Random button presses all over the world | No crashes or hangs |
| Widescreen against 4:3 | The background is the same everywhere |
| The title music | The same, note for note, as a recompiled copy of the original |
| Big scenes: the Live House, PSI Teleport, Giegue, the ending and the credits | All play to the end |
| MOTHER (Japan) against an emulator | [See the results](docs/JAPANESE.md#how-it-was-tested) |
| MOTHER Restored: doors, battles and random button presses | No crashes or hangs |

Developers can run these tests again: see
[DEVELOPING.md](docs/DEVELOPING.md#playtest-sweeps).

## Not tested yet

- The second screen on two real monitors.
- MOTHER 25th Anniversary Edition from start to finish.
- The latest fixes on a real Windows PC, phone and gamepad.
