"""Generate the tables the readable mod files use for the game's text.

Usage: python tools/gen_modtext.py

From the disassembly (tools/disasm/src/us): the dialogue messages' names
(text_pointers.asm, in MSG_pointerList order), the character map
(fontmap.asm's .charmap lines) and the named text commands (fontmap.asm's
print_string / print_number defines). Only names and character codes are
emitted; no ROM bytes are copied into the port.

Output: src/generated/mod_text_us.c (see src/mods/moddata.h).
"""
import os, re

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
SRC = os.path.join(HERE, "disasm", "src")
OUT = os.path.join(ROOT, "src", "generated", "mod_text_us.c")


def read(*p):
    with open(os.path.join(SRC, *p), encoding="utf-8") as f:
        return f.read().splitlines()


# Message names: each .faraddr is one entry; a UMSG_ label before it names it.
names, label = [], None
for line in read("us", "text_pointers.asm"):
    s = line.split(";")[0].strip()
    m = re.match(r"UMSG_(\w+):$", s)
    if m:
        label = m.group(1)
    elif s.startswith(".faraddr"):
        names.append(label)
        label = None

# Character map: ASCII -> game code.
chars = {}
font = read("us", "fontmap.asm")
for line in font:
    m = re.match(r"\s*\.charmap\s+\$([0-9A-Fa-f]+)\s*,\s*\$([0-9A-Fa-f]+)", line)
    if m:
        a, c = int(m.group(1), 16), int(m.group(2), 16)
        assert c not in chars.values(), hex(c)
        chars[a] = c

# Party data addresses (rom_symbols_us.c) and party_info's name offset
# (ram.asm), for the defines written Ninten_Data+party_info::name.
cpu = {}
with open(os.path.join(ROOT, "src", "generated", "rom_symbols_us.c"), encoding="utf-8") as f:
    for line in f:
        m = re.match(r"\s*0x([0-9A-F]+)u, /\* CPU_(\w+) \*/", line)
        if m:
            cpu[m.group(2)] = int(m.group(1), 16)
name_off, off, in_struct = None, 0, False
for line in read("global", "ram.asm"):
    s = line.split(";")[0].strip()
    if s == ".struct party_info":
        in_struct, off = True, 0
        continue
    if in_struct:
        if s.startswith(".endstruct"):
            break
        m = re.match(r"(\w+)\s+\.(byte|word|faraddr|addr|res)\s*(\w*)", s)
        if not m:
            continue
        if m.group(1) == "name":
            name_off = off
        size = {"byte": 1, "word": 2, "addr": 2, "faraddr": 3}.get(m.group(2))
        off += size if size else int(m.group(3).replace("$", "0x"), 0)
assert name_off == 0x38, hex(name_off)


def value(expr):
    expr = expr.strip()
    m = re.match(r"(\w+)_Data\+party_info::name$", expr)
    if m:
        return cpu[m.group(1) + "_Data"] + name_off
    return int(expr.replace("$", "0x"), 0) if expr.startswith(("$", "0")) or expr.isdigit() else int(expr.replace("$", "0x"), 16)


# Named commands: .define name print_string addr / print_number addr, a, b.
cmds = []
for line in font:
    m = re.match(r"\s*\.define\s+(\w+)\s+print_(string|number)\s+(.*)$", line)
    if not m:
        continue
    args = [a.strip() for a in m.group(3).split(";")[0].split(",")]
    addr = value(args[0])
    if m.group(2) == "string":
        cmds.append((m.group(1), [0x21, addr & 0xFF, addr >> 8]))
    else:
        cmds.append((m.group(1), [0x23, addr & 0xFF, addr >> 8, int(args[1], 0), int(args[2], 0)]))

def us_lines(*p):
    """The lines the US build assembles (.ifdef VER_JP blocks resolved)."""
    out, stack = [], []
    for line in read(*p):
        s = line.split(";")[0].strip()
        if s.startswith((".ifdef", ".ifndef")):
            stack.append((s.split()[1] == "VER_JP") == s.startswith(".ifdef"))
        elif s == ".else" and stack:
            stack[-1] = not stack[-1]
        elif s == ".endif" and stack:
            stack.pop()
        elif not any(stack):
            out.append(s)
    return out


# Table sizes: enemy stats (STATS_ labels after STATS_START) and items.
enemies = sum(1 for s in us_lines("global", "enemy_stats.asm") if re.match(r"STATS_\w+:$", s) and s != "STATS_START:")
items = sum(1 for s in us_lines("global", "items.asm") if s.startswith("ItemEntry"))
battles = sum(1 for s in us_lines("global", "battles.asm") if re.match(r"BATTLE_\w+:$", s))
# PSI: psiDef lines, a .repeat n block counting n times.
psi, rep = 0, 1
for s in us_lines("global", "psi_data.asm"):
    if s.startswith(".repeat"):
        rep = int(s.split()[1], 0)
    elif s.startswith(".endrep"):
        rep = 1
    elif s.startswith("psiDef"):
        psi += rep

# Song names by the number the game queues them with (HandleMusic): 1..
# Music_Table_Ids' songs, $19.. Music_Table_2_Ids', $32 Path_To_Giegue,
# $33 the credits driver's Path_To_Giegue (C_B28_0aec).
songs, table = {}, None
for s in us_lines("global", "prg", "music.asm"):
    if s in ("Music_Table_Ids:", "Music_Table_2_Ids:"):
        table, n = s, (1 if s == "Music_Table_Ids:" else 0x19)
        continue
    m = re.match(r"header_offset2? (\w+)_header$", s)
    if table and m:
        songs[n] = m.group(1).replace("_BGM", "")
        n += 1
    elif table and s.endswith(":"):
        table = None
songs[0x32] = "Path_To_Giegue"
# The US credits' own driver (credits_music.asm): its special header.
songs[0x33] = "Credits_Path_To_Giegue"

with open(OUT, "w", newline="\n") as f:
    f.write("/* Generated by tools/gen_modtext.py from the disassembly. Do not edit. */\n")
    f.write('#include "mods/moddata.h"\n\n')
    f.write("const int g_msg_count = %d;\n" % len(names))
    f.write("const int g_enemy_count = %d, g_item_count = %d, g_battle_count = %d, g_psi_count = %d;\n" % (enemies, items, battles, psi))
    f.write("/* Dialogue message names (MSG_pointerList order; NULL: unnamed). */\n")
    f.write("const char *const g_msg_name[%d] = {\n" % len(names))
    for n in names:
        f.write('    "%s",\n' % n if n else "    0,\n")
    f.write("};\n\n/* Song names by the number the game plays them as (NULL: none). */\n")
    f.write("const char *const g_song_name[64] = {\n")
    for k in sorted(songs):
        f.write('    [0x%02X] = "%s",\n' % (k, songs[k]))
    f.write("};\n\n/* ASCII -> the game's character code (0: none). */\n")
    f.write("const unsigned char g_text_code[128] = {\n")
    for a in range(128):
        if a in chars:
            f.write("    [0x%02X] = 0x%02X, /* %s */\n" % (a, chars[a], repr(chr(a))[1:-1].replace("*/", "* /")))
    f.write("};\n\n/* Named text commands (print_string, print_number). */\n")
    f.write("const TextCommand g_text_cmd[] = {\n")
    for n, b in cmds:
        f.write('    { "%s", %d, { %s } },\n' % (n, len(b), ", ".join("0x%02X" % x for x in b)))
    f.write("};\nconst int g_text_cmd_count = %d;\n" % len(cmds))
print("%d messages (%d named), %d characters, %d commands, %d enemies, %d items, %d battles, %d PSI" % (len(names), sum(1 for n in names if n), len(chars), len(cmds), enemies, items, battles, psi))
