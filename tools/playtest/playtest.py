"""Automated headless playtest sweeps for the port.

Each sweep boots the headless build from a save slot (debug --slot boot),
warps with M1_WARP and drives scripted input, many runs in parallel.

  python tools/playtest/playtest.py doors   SAVE   # every door/stairs/hole destination:
                                                    # hangs, idle teleports (loops), stuck player
  python tools/playtest/playtest.py ws      SAVE   # 4:3 vs 21:9 centre must match (static + walking)
  python tools/playtest/playtest.py battles SAVE   # every enemy group $01-$A4 with A presses
  python tools/playtest/playtest.py monkey  SAVE [frames] [seed]  # random input, encounters on
  python tools/playtest/playtest.py talk    SAVE   # every NPC/sign/present: Talk control, then A
                                                    # through it (needs talk_button = 1)

SAVE is a .srm with slot 1 in use (it is only read). PT_EXE=<exe> runs another
build (e.g. a copy, so rebuilding meanwhile is safe), PT_ROM=<rom> tests another dump,
PT_INI=<file> plays with those settings (M1_INI; nothing is saved),
PT_MOD=<.ips> plays with that patch on (M1_USER_MOD; the ROM scans read the
patched ROM, so a mod's own doors and people are swept), PT_TAG=<name> writes to
build/playtest/<sweep>_<name>/, and M1_MODS=11111 turns on every MOTHER Restored
feature. Output goes to
build/playtest/<sweep>/ (report.json plus screenshots).

Expected noise: "cannot move" at destinations that open a text box or a
battle; NPCs at the 4:3 window edge may stand differently at 21:9 (the
wider window lets them take a step the 4:3 game blocks).
"""
import json, os, random, re, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
EXE = os.environ.get("PT_EXE") or os.path.join(ROOT, "build", "bin", "ProjectPollyanna.exe")
ROMP = os.environ.get("PT_ROM") or os.path.join(ROOT, "tools", "disasm", "ebb_us.nes")
MOD = os.environ.get("PT_MOD")
TRACE = re.compile(r"^f(\d+) px=(\w+) py=(\w+) pal=\w+ area=(\w+) fade=(\w+)(.*)$", re.M)
JOBS = os.cpu_count() or 8


def out_dir(name):
    # Relative to ROOT (the working directory): script arguments cannot
    # contain spaces, and the checkout path may.
    # PT_TAG keeps a second set of results apart (e.g. PT_TAG=restored).
    d = f"build/playtest/{name}" + (f"_{os.environ['PT_TAG']}" if os.environ.get("PT_TAG") else "")
    os.makedirs(d + "/scr", exist_ok=True)
    return d


def run_game(script_lines, script_path, save, env_extra, timeout=180):
    with open(script_path, "w") as f:
        f.write("\n".join(script_lines + ["EXIT 0"]) + "\n")
    env = dict(os.environ, **env_extra)
    if MOD:
        env["M1_USER_MOD"] = os.path.abspath(MOD)
    if os.environ.get("PT_INI"):
        env["M1_INI"] = os.path.abspath(os.environ["PT_INI"])
    try:
        r = subprocess.run([EXE, "--headless", "--rom", ROMP, "--save", save, "--slot", "1",
                            "--script", script_path], cwd=ROOT, env=env,
                           capture_output=True, text=True, timeout=timeout)
        return r.returncode, r.stderr
    except subprocess.TimeoutExpired as e:
        err = e.stderr.decode(errors="replace") if isinstance(e.stderr, bytes) else (e.stderr or "")
        return "TIMEOUT", err


def port_msgs(out):
    return sorted({l for l in out.splitlines()
                   if l.startswith("[") and not l.startswith(("[dbg]", "[battle] start", "[repel]", "[mods]"))})


# ---------------------------------------------------------------- ROM scan

def ips_apply(rom, patch):
    """An IPS patch onto a copy of the ROM (records and RLE records)."""
    out = bytearray(rom)
    if patch[:5] != b"PATCH":
        sys.exit("PT_MOD: not an IPS patch (only .ips is read here)")
    i = 5
    while patch[i:i + 3] != b"EOF":
        off = int.from_bytes(patch[i:i + 3], "big"); size = int.from_bytes(patch[i + 3:i + 5], "big"); i += 5
        if size:
            data = patch[i:i + size]; i += size
        else:
            n = int.from_bytes(patch[i:i + 2], "big"); data = patch[i + 2:i + 3] * n; i += 3
        out[off:off + len(data)] = data
    return bytes(out)


def rom_image():
    """The ROM the game plays: the dump, with PT_MOD's patch if given."""
    rom = open(ROMP, "rb").read()
    return ips_apply(rom, open(MOD, "rb").read()) if MOD else rom


def rom_doors():
    """(area, slot, type, x, y, dest_x, dest_y) for object types 1-4."""
    rom = rom_image()

    def rd(bank, a):
        bank = 31 if a >= 0xe000 else 30 if a >= 0xc000 else bank
        return rom[16 + bank * 0x2000 + (a & 0x1fff)]

    def rd16(b, a):
        return rd(b, a) | rd(b, a + 1) << 8

    doors = []
    for area in range(0x40):  # SetObjectBank
        bank, i = (0x12, area - 0x2b) if area >= 0x2b else (0x11, area - 0x1a) if area >= 0x1a else (0x10, area)
        lp = rd16(bank, 0x8000 + i * 2)
        if not 0x8000 <= lp < 0xc000:
            continue
        for n in range(64):
            d = rd16(bank, lp + n * 2)
            if not d >> 8:
                break
            t = rd(bank, d) & 0x3f
            if t in (1, 2, 3, 4):  # door, door, stairs, hole: target at data+4 (obj_do_teleport)
                doors.append(dict(area=area, slot=n, type=t,
                                  x=(rd(bank, d) & 0xc0) | rd(bank, d + 1) << 8,
                                  y=(rd(bank, d + 2) & 0xc0) | rd(bank, d + 3) << 8,
                                  dx=(rd16(bank, d + 4) - 0x200) & 0xffff,
                                  dy=(rd16(bank, d + 6) - 0x1c0) & 0xffff))
    return doors


def rom_objects():
    """(area, slot, type, x, y) of every object but doors (talk sweep)."""
    rom = rom_image()

    def rd(bank, a):
        bank = 31 if a >= 0xe000 else 30 if a >= 0xc000 else bank
        return rom[16 + bank * 0x2000 + (a & 0x1fff)]

    def rd16(b, a):
        return rd(b, a) | rd(b, a + 1) << 8

    objs = []
    for area in range(0x40):
        bank, i = (0x12, area - 0x2b) if area >= 0x2b else (0x11, area - 0x1a) if area >= 0x1a else (0x10, area)
        lp = rd16(bank, 0x8000 + i * 2)
        if not 0x8000 <= lp < 0xc000:
            continue
        for n in range(64):
            d = rd16(bank, lp + n * 2)
            if not d >> 8:
                break
            t = rd(bank, d) & 0x3f
            if t in (1, 2, 3, 4):
                continue
            objs.append(dict(area=area, slot=n, type=t,
                             x=(rd(bank, d) & 0xc0) | rd(bank, d + 1) << 8,
                             y=(rd(bank, d + 2) & 0xc0) | rd(bank, d + 3) << 8))
    return objs


def destinations():
    return sorted({(o["dx"], o["dy"]) for o in rom_doors()})


def key(dx, dy):
    return f"{dx:04X}_{dy:04X}"


# ---------------------------------------------------------------- sweeps

OPP = {"UP": "DOWN", "DOWN": "UP", "LEFT": "RIGHT", "RIGHT": "LEFT"}


def sweep_doors(save):
    od = out_dir("doors")
    probe = 240 + 428

    def run(job):
        dx, dy, d = job
        L = ["WAIT 240"]
        held = set()
        if d:
            L += [f"HOLD {d}", "WAIT 64", f"RELEASE {d}", "WAIT 150",
                  f"HOLD {OPP[d]}", "WAIT 64", f"RELEASE {OPP[d]}", "WAIT 150"]
            held |= set(range(240, 308)) | set(range(454, 522))
        else:
            L += ["WAIT 428"]
        for i, p in enumerate(("UP", "DOWN", "LEFT", "RIGHT")):
            L += [f"HOLD {p}", "WAIT 16", f"RELEASE {p}", "WAIT 8"]
            held |= set(range(probe + i * 24, probe + i * 24 + 20))
        L += ["WAIT 30"]
        rc, out = run_game(L, f"{od}/scr/{key(dx, dy)}_{d}.txt", save,
                           dict(M1_WARP=f"{dx:04X},{dy:04X}", M1_NOENC="1", M1_TRACE="1"))
        rows = [(int(m[0]), int(m[1], 16), int(m[2], 16), int(m[4], 16)) for m in TRACE.findall(out)]
        issues = [] if rc == 0 else [f"exit {rc}"]
        if not rows:
            return key(dx, dy), d, issues + ["no trace"]
        tps = [b[0] for a, b in zip(rows, rows[1:]) if a[3] == 0 and b[3] != 0]
        idle = [f for f in tps if f > 250 and not any(f - k in held for k in range(0, 40))]
        if idle:
            issues.append(f"teleport without input at {idle[:5]}")
        if len(tps) >= 4:
            issues.append(f"{len(tps)} teleports")
        pr = [r for r in rows if probe <= r[0] < probe + 96]
        if pr and len({(r[1], r[2]) for r in pr}) == 1 and all(r[3] == 0 for r in pr):
            issues.append("cannot move at end (text box or battle?)")
        if rows[-1][3]:
            issues.append(f"fade stuck {rows[-1][3]:02X}")
        return key(dx, dy), d, issues + port_msgs(out)

    jobs = [(dx, dy, d) for dx, dy in destinations() for d in (None, "UP", "DOWN", "LEFT", "RIGHT")]
    with ThreadPoolExecutor(JOBS) as ex:
        res = [r for r in ex.map(run, jobs) if r[2]]
    report(od, res, f"{len(jobs)} runs")


def centre_diff(a_path, b_path):
    from PIL import Image, ImageChops
    a = Image.open(a_path).convert("RGB")
    b = Image.open(b_path).convert("RGB")
    o = (b.width - 256) // 2
    d = ImageChops.difference(a, b.crop((o, 0, o + 256, 240))).convert("L")
    return sum(1 for p in d.getdata() if p) if d.getbbox() else 0


def sweep_ws(save):
    od = out_dir("ws")
    shots = (262, 290, 330, 420)

    def run(job):
        dx, dy, d, asp = job
        k = f"{key(dx, dy)}_{d}_{asp}"
        if d == "idle":
            L = ["WAIT 230", f"SCREENSHOT {od}/{k}_230.bmp", "WAIT 2"]
        else:
            L = ["WAIT 240", f"HOLD {d}", "WAIT 22", f"SCREENSHOT {od}/{k}_262.bmp",
                 "WAIT 28", f"SCREENSHOT {od}/{k}_290.bmp", "WAIT 40", f"SCREENSHOT {od}/{k}_330.bmp",
                 f"RELEASE {d}", "WAIT 90", f"SCREENSHOT {od}/{k}_420.bmp", "WAIT 2"]
        run_game(L, f"{od}/scr/{k}.txt", save,
                 dict(M1_WARP=f"{dx:04X},{dy:04X}", M1_NOENC="1", M1_ASPECT=str(asp)))

    dirs = ("idle", "UP", "DOWN", "LEFT", "RIGHT")
    jobs = [(dx, dy, d, a) for dx, dy in destinations() for d in dirs for a in (1, 4)]
    with ThreadPoolExecutor(JOBS) as ex:
        list(ex.map(run, jobs))
    res = []
    for dx, dy in destinations():
        for d in dirs:
            for f in ((230,) if d == "idle" else shots):
                base = f"{od}/{key(dx, dy)}_{d}"
                try:
                    n = centre_diff(f"{base}_1_{f}.bmp", f"{base}_4_{f}.bmp")
                except OSError:
                    n = -1
                if n:
                    res.append((key(dx, dy), f"{d} f{f}", [f"{n} px differ" if n > 0 else "missing"]))
    report(od, res, f"{len(jobs)} runs")


def sweep_battles(save):
    od = out_dir("battles")

    def run(g):
        L = ["WAIT 240", "HOLD DOWN", "WAIT 40", "RELEASE DOWN", "WAIT 230", f"SCREENSHOT {od}/{g:02X}_a.bmp"]
        for i in range(200):
            L += ["HOLD A", "WAIT 3", "RELEASE A", "WAIT 17"]
            if i == 20:
                L.append(f"SCREENSHOT {od}/{g:02X}_b.bmp")
        L += [f"SCREENSHOT {od}/{g:02X}_c.bmp", "WAIT 2"]
        rc, out = run_game(L, f"{od}/scr/{g:02X}.txt", save,
                           dict(M1_WARP="5986,6E84", M1_BATTLE=f"{g:02X}", M1_ASPECT="4", M1_DEBUG="1"))
        issues = [] if rc == 0 else [f"exit {rc}"]
        if out.count("[battle] start") != 1:
            issues.append("battle did not start")
        return f"{g:02X}", "", issues + port_msgs(out)

    with ThreadPoolExecutor(JOBS) as ex:
        res = [r for r in ex.map(run, range(1, 0xA5)) if r[2]]
    report(od, res, "164 groups (screenshots a/b/c per group)")


def sweep_talk(save):
    """Every object but doors: start a tile below it, face up, press the
    Talk control (talk, else check), then A through whatever follows
    (yes to every question), and walk a little after."""
    od = out_dir("talk")

    def run(o):
        k = f"{o['area']:02X}_{o['slot']:02d}"
        L = ["WAIT 200", "HOLD UP", "WAIT 3", "RELEASE UP", "WAIT 20",
             "HOLD TALK", "WAIT 3", "RELEASE TALK", "WAIT 60", f"SCREENSHOT {od}/{k}_a.bmp"]
        for i in range(90):
            L += ["HOLD A", "WAIT 3", "RELEASE A", "WAIT 27"]
            if i == 20:
                L.append(f"SCREENSHOT {od}/{k}_b.bmp")
        for d in ("DOWN", "LEFT", "RIGHT", "UP"):
            L += [f"HOLD {d}", "WAIT 30", f"RELEASE {d}", "WAIT 10"]
        L += [f"SCREENSHOT {od}/{k}_c.bmp", "WAIT 2"]
        rc, out = run_game(L, f"{od}/scr/{k}.txt", save,
                           dict(M1_WARP=f"{(o['x'] - 0x200) & 0xffff:04X},{(o['y'] + 0x40 - 0x1c0) & 0xffff:04X}", M1_NOENC="1",
                                M1_TRACE="10", M1_ASPECT="4"), timeout=240)
        rows = [(int(m[0]), int(m[1], 16), int(m[2], 16), int(m[4], 16)) for m in TRACE.findall(out)]
        issues = [] if rc == 0 else [f"exit {rc}"]
        if not rows or rows[-1][0] < 3000:
            issues.append(f"ended early at frame {rows[-1][0] if rows else 0}")
        elif rows[-1][3]:
            issues.append(f"fade stuck {rows[-1][3]:02X}")
        return k, f"type {o['type']:02X}", issues + port_msgs(out)

    objs = rom_objects()
    with ThreadPoolExecutor(JOBS) as ex:
        res = [r for r in ex.map(run, objs) if r[2]]
    report(od, res, f"{len(objs)} objects")


def sweep_monkey(save, frames=5000, seed=1):
    od = out_dir("monkey")
    norm = re.compile(r"(nat|cat|q0)=\w+")

    def run(dest):
        dx, dy = dest
        rnd = random.Random(dx * 65536 + dy + seed * 7919)
        L, t = ["WAIT 240"], 240
        while t < frames:
            r = rnd.random()
            if r < 0.55:
                d, n = rnd.choice(list(OPP)), rnd.randint(8, 80)
                L += [f"HOLD {d}", f"WAIT {n}", f"RELEASE {d}"]
                t += n
            else:
                b = "A" if r < 0.85 else "B" if r < 0.97 else "START"
                L += [f"HOLD {b}", "WAIT 3", f"RELEASE {b}", "WAIT 12"]
                t += 15
        L += [f"SCREENSHOT {od}/{key(dx, dy)}.bmp", "WAIT 2"]
        rc, out = run_game(L, f"{od}/scr/{key(dx, dy)}.txt", save,
                           dict(M1_WARP=f"{dx:04X},{dy:04X}", M1_ASPECT="4", M1_TRACE="10"))
        rows = re.findall(r"^f(\d+) (.*)$", out, re.M)
        issues = [] if rc == 0 else [f"exit {rc}"]
        if not rows or int(rows[-1][0]) < frames - 20:
            issues.append(f"ended early at frame {rows[-1][0] if rows else 0}")
        best = run_ = 0
        prev = None
        for _, s in rows:
            n = norm.sub("", s)
            run_ = run_ + 10 if n == prev else 0
            prev, best = n, max(best, run_)
        if best >= 1500:
            issues.append(f"state unchanged for {best} frames (menu left open, or stuck?)")
        return key(dx, dy), "", issues + port_msgs(out)

    with ThreadPoolExecutor(JOBS) as ex:
        res = [r for r in ex.map(run, destinations()) if r[2]]
    report(od, res, f"{frames} frames per destination, seed {seed}")


def report(od, res, what):
    with open(f"{od}/report.json", "w") as f:
        json.dump(res, f, indent=1)
    print(f"{what}: {len(res)} flagged -> {od}/report.json")
    for r in res[:60]:
        print(" ", *r)


if __name__ == "__main__":
    if len(sys.argv) < 3 or sys.argv[1] not in ("doors", "ws", "battles", "monkey", "talk"):
        sys.exit(__doc__)
    save = os.path.abspath(sys.argv[2])
    os.chdir(ROOT)
    if sys.argv[1] == "monkey":
        sweep_monkey(save, *(int(a) for a in sys.argv[3:5]))
    else:
        {"doors": sweep_doors, "ws": sweep_ws, "battles": sweep_battles, "talk": sweep_talk}[sys.argv[1]](save)
