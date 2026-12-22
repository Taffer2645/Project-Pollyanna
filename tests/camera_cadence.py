"""Summarise an M1_CAMERA_TRACE log: how far the field camera moves per
game frame, and frames where it stands still in the middle of a walk.

Usage: python tests/camera_cadence.py build/out/camera.txt

Smooth motion draws in-between positions of the last two game frames, so
any uneven cadence here (a still frame between steps, 2-0-2-0 moves) is
shown as it is at any display rate."""
import sys
from collections import Counter

frames = []
for line in open(sys.argv[1]):
    parts = line.split()
    frames.append(None if parts[1] == "-" else (float(parts[1]), float(parts[2])))

moves = Counter()
stalls = []          # still frames with movement on both sides (within 4 frames)
cuts = 0
deltas = []
for i in range(1, len(frames)):
    a, b = frames[i - 1], frames[i]
    if a is None or b is None:
        deltas.append(None)
        continue
    dx, dy = b[0] - a[0], b[1] - a[1]
    if abs(dx) > 64 or abs(dy) > 64:
        cuts += 1
        deltas.append(None)
        continue
    deltas.append(max(abs(dx), abs(dy)))
for i, d in enumerate(deltas):
    if d is None:
        continue
    moves[d] += 1
    if d == 0:
        before = any(x for x in deltas[max(0, i - 4):i] if x)
        after = any(x for x in deltas[i + 1:i + 5] if x)
        if before and after:
            stalls.append(i + 1)

print("frames with a field camera: %d of %d" % (sum(f is not None for f in frames), len(frames)))
print("pixels moved per frame: " + ", ".join("%g px x%d" % (k, v) for k, v in sorted(moves.items())))
print("camera cuts (over 64 px): %d" % cuts)
print("still frames inside a walk: %d" % len(stalls))
if stalls:
    print("  at frames: " + " ".join(map(str, stalls[:40])) + (" ..." if len(stalls) > 40 else ""))
