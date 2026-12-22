#!/usr/bin/env python3
"""Checks a Rolling HP trace (M1_ROLL_TRACE=path) for what should never
happen: values out of range, the status window showing another number
than the meter holds, jumps no step explains, a meter moving away from
or past where it is heading, one that stalls while nothing holds it, a
fall above 0 HP, and meters still moving after the battle.

Usage: roll_check.py trace.log [...]   (exit status 1 on any problem)
"""
import re
import sys

STEP_MAX = 7          # the fastest step is 6.25 (the win's rising meters)
STALL = 12            # frames a meter may sit still while it should move
SHOWN_LAG = 2         # frames the window may lag the meter

MEMBER = re.compile(r"(\d):(-?\d+)>(-?\d+)/(\d+)=(-?\d+),(-?\d+)>(-?\d+)/(\d+)=(-?\d+),([Da])")


def check(path):
    problems = []
    prev = {}          # slot -> (hp, pp)
    still = {}         # (slot, stat) -> frames without movement
    lag = {}           # (slot, stat) -> frames the window disagrees
    event_frame = -10  # last frame with an event (jumps are allowed there)
    ended = False
    frames = 0
    stall = STALL
    for line in open(path, encoding="utf-8", errors="replace"):
        parts = line.split(" ", 2)
        if len(parts) < 3:
            continue
        f = int(parts[0])
        kind, rest = parts[1], parts[2].strip()
        if kind == "E":
            event_frame = f
            if rest.startswith("faint"):
                k = int(rest.split()[1])
                hp = prev.get(k, (None, None))[0]
                if hp is not None and hp > STEP_MAX:  # it reached 0 this frame
                    problems.append(f"{f}: slot {k} fainted at {hp} HP")
            if rest.startswith("begin"):
                prev.clear(); still.clear(); lag.clear(); ended = False
                m = re.search(r"step ([0-9A-F]+)", rest)
                if m:  # a whole number takes 4 / step frames; twice that while choosing
                    stall = 2 * 4 * 65536 // int(m.group(1), 16) + 4
            if rest.startswith("end"):
                ended = True
            continue
        if kind != "S":
            continue
        frames += 1
        m = re.match(r"p(\d) m(\d) t(\d+)(?: f(\d))?", rest)
        paused = m and m.group(1) == "1"
        for g in MEMBER.finditer(rest):
            k = int(g.group(1))
            stats = [("hp",) + tuple(int(g.group(i)) for i in (2, 3, 4, 5)),
                     ("pp",) + tuple(int(g.group(i)) for i in (6, 7, 8, 9))]
            down = g.group(10) == "D"
            for si, (name, v, t, mx, shown) in enumerate(stats):
                if mx and not (0 <= v <= mx):
                    problems.append(f"{f}: slot {k} {name} {v} outside 0..{mx}")
                if t >= 0 and mx and t > mx:
                    problems.append(f"{f}: slot {k} {name} heading for {t} above max {mx}")
                key = (k, si)
                # The window against the meter.
                if shown >= 0 and shown != v:
                    lag[key] = lag.get(key, 0) + 1
                    if lag[key] == SHOWN_LAG + 1:
                        problems.append(f"{f}: slot {k} {name} shows {shown}, holds {v}")
                else:
                    lag[key] = 0
                pv = prev.get(k)
                if pv is not None:
                    old = pv[si]
                    d = v - old
                    if abs(d) > STEP_MAX and f - event_frame > 1:
                        problems.append(f"{f}: slot {k} {name} jumped {old} -> {v}")
                    if t >= 0 and d and (t - old) * d < 0 and f - event_frame > 1:
                        problems.append(f"{f}: slot {k} {name} moved away from {t} ({old} -> {v})")
                    if t >= 0 and d and ((d > 0 and v > t) or (d < 0 and v < t)) and f - event_frame > 1:
                        problems.append(f"{f}: slot {k} {name} passed {t} ({old} -> {v})")
                    if ended and d:
                        problems.append(f"{f}: slot {k} {name} moved after the battle")
                    # Stalls: heading somewhere, nothing holding it.
                    if t >= 0 and t != v and not paused and not down and not d:
                        still[key] = still.get(key, 0) + 1
                        if still[key] >= stall and not still.get(key + ("told",)):
                            still[key + ("told",)] = 1
                            problems.append(f"{f}: slot {k} {name} stuck at {v}, heading for {t}")
                    else:
                        still[key] = 0
                        still[key + ("told",)] = 0
            prev[k] = (stats[0][1], stats[1][1])
    return frames, problems


def main():
    bad = 0
    for path in sys.argv[1:]:
        frames, problems = check(path)
        print(f"{path}: {frames} frames, {len(problems)} problem(s)")
        for p in problems[:20]:
            print("   ", p)
        bad += bool(problems)
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
