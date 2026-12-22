"""Split the MOTHER Restored v2.0 patch into toggleable features.

    python tools/mods/gen_restored.py "path/to/MOTHER Restored.bps"

Applies the patch to the US ROM (tools/disasm/ebb_us.nes), diffs the result
against the original and assigns every changed byte to a feature by where it
is (CHR bank, PRG segment and label from src/generated/rom_symbols.h). The
output, src/mods/restored_features.inc, lists only file offsets: the bytes
themselves come from the user's patch at run time.

Code changes are listed too, under the feature they belong to, but the port
never executes ROM code; their behaviour is ported to C (src/mods/).
"""
import bisect, os, re, sys, zlib

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
BASE = os.path.join(ROOT, "tools", "disasm", "ebb_us.nes")
SYMS = os.path.join(ROOT, "src", "generated", "rom_symbols.h")
OUT = os.path.join(ROOT, "src", "mods", "restored_features.inc")
PRG = 0x40000


def bps_apply(src, p):
    assert p[:4] == b"BPS1"
    i = 4

    def num():
        nonlocal i
        d, s = 0, 1
        while True:
            x = p[i]; i += 1
            d += (x & 0x7F) * s
            if x & 0x80:
                return d
            s <<= 7; d += s
    num(); tsz = num(); msz = num(); i += msz
    out = bytearray(tsz); op = sr = tr = 0
    while i < len(p) - 12:
        d = num(); act = d & 3; ln = (d >> 2) + 1
        if act == 0:
            out[op:op + ln] = src[op:op + ln]
        elif act == 1:
            out[op:op + ln] = p[i:i + ln]; i += ln
        elif act == 2:
            o = num(); sr += (-1 if o & 1 else 1) * (o >> 1)
            out[op:op + ln] = src[sr:sr + ln]; sr += ln
        else:
            o = num(); tr += (-1 if o & 1 else 1) * (o >> 1)
            for k in range(ln):
                out[op + k] = out[tr]; tr += 1
        op += ln
    return bytes(out)


# 1KB CHR banks (of 256) by feature; anything else in CHR is graphics.
CHR_TRANSLATION = set(range(0x80, 0xD0)) | {0x58, 0x59, 0x5A, 0x5B, 0x5E, 0x7A, 0x7B}
CHR_FONT = {0x7D, 0x7E, 0x7F}

GRAPHICS_LABELS = ("Title_Palette", "title_screen_tiles", "presented_by_tiles",
                   "Title_Screen", "SPRITEDEF_GRAVESTONE",
                   "CREDITS_loop_unk2E")  # the ending's church window: the cross
EASYRING_LABELS = ("OBJ_BANK_19",
                   "DoWalkingStep_NoForceCap")
# The bug fixes are ported to C (restored_fixes needs no patch): Minnie's
# sprite in the ending, the recoil death message, and the Magicant
# guitarist's script (a pointer in OBJ_BANK_3B to a copy after
# TRAINPATH_SNOWMAN_SPOOKANE).
FIX_LABELS = ("CREDITS_loop_unk2D", "BINST4_0F_Recoil",
              "OBJ_BANK_3B", "TRAINPATH_SNOWMAN_SPOOKANE")
IGNORE_LABELS = ("ValidateBanks", "TITLE_ANTI_PIRACY_fail") + FIX_LABELS


def classify(off, labels, offs):
    if off >= 16 + PRG:
        b = (off - 16 - PRG) >> 10
        if b in CHR_FONT:
            return "font"
        if b in CHR_TRANSLATION:
            return "translation"
        return "graphics"
    # PRG bank $10 (object lists of areas 0-$19): the Easy Ring's present is
    # added to area $19's list and the data after it moves by 16 bytes.
    if 16 + 0x10 * 0x2000 <= off < 16 + 0x11 * 0x2000:
        return "easyring"
    j = bisect.bisect_right(offs, off) - 1
    name, seg = labels[j][1], labels[j][2]
    if any(name.startswith(x) for x in IGNORE_LABELS):
        return None
    if any(name.startswith(x) for x in GRAPHICS_LABELS):
        return "graphics"
    if any(name.startswith(x) for x in EASYRING_LABELS):
        return "easyring"
    # The Easy Ring item entry ($37) in ItemTable.
    if 0x1810 + 0x37 * 8 <= off < 0x1810 + 0x38 * 8:
        return "easyring"
    return "translation"  # script, names, windows and the text engine


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    src = bytearray(open(BASE, "rb").read())
    src[7:16] = bytes(9)  # the patch targets the iNES dump; same payload
    p = open(sys.argv[1], "rb").read()
    if zlib.crc32(src) & 0xFFFFFFFF != int.from_bytes(p[-12:-8], "little"):
        sys.exit("The patch is not for this ROM (expected MOTHER Restored v2.0).")
    out = bps_apply(src, p)
    if zlib.crc32(out) & 0xFFFFFFFF != int.from_bytes(p[-8:-4], "little"):
        sys.exit("Patch result CRC mismatch.")
    labels = []
    for line in open(SYMS):
        m = re.match(r"#define ROM_(\w+) 0x([0-9A-F]+)u /\* (\w+)", line)
        if m:
            labels.append((int(m[2], 16), m[1], m[3]))
    labels.sort()
    offs = [x[0] for x in labels]
    # Runs of one feature are merged across unchanged bytes (identical in
    # both images, so copying them is harmless), up to 256 bytes apart.
    runs = {}
    cur = None
    for off in range(16, len(src)):
        if src[off] == out[off]:
            continue
        f = classify(off, labels, offs)
        if cur and (cur[0] != f or off - cur[2] > 256):
            if cur[0]:
                runs.setdefault(cur[0], []).append((cur[1], cur[2] - cur[1]))
            cur = None
        if cur:
            cur[2] = off + 1
        else:
            cur = [f, off, off + 1]
    if cur and cur[0]:
        runs.setdefault(cur[0], []).append((cur[1], cur[2] - cur[1]))
    with open(OUT, "w", newline="\n") as f:
        f.write("/* Generated by tools/mods/gen_restored.py from MOTHER Restored v2.0:\n"
                " * file offsets (header included) of the bytes each feature takes from\n"
                " * the patched ROM. No patch or ROM content is stored here. */\n")
        f.write(f"#define RESTORED_PATCH_CRC 0x{zlib.crc32(p[:-4]) & 0xFFFFFFFF:08X}u\n")
        for feat in ("graphics", "font", "translation", "easyring"):
            rs = runs.get(feat, [])
            f.write(f"static const ModRange k_restored_{feat}[] = {{ /* {sum(n for _, n in rs)} bytes */\n")
            for i in range(0, len(rs), 6):
                f.write("    " + " ".join(f"{{0x{o:05X},{n}}}," for o, n in rs[i:i + 6]) + "\n")
            f.write("};\n")
    for feat, rs in runs.items():
        print(f"{feat:12s} {len(rs):5d} runs {sum(n for _, n in rs):7d} bytes")


if __name__ == "__main__":
    main()
