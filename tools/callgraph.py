"""Call graph of the disassembly: python tools/callgraph.py ROOT [ROOT...]
Prints every routine reachable from the roots (jsr/jmp/branch targets and
RTS-trick tables are approximated by .addr references) with its source file
and line count."""
import os, re, sys, glob
HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, "disasm", "src")
files = [f for f in glob.glob(SRC + "/global/**/*.asm", recursive=True) + glob.glob(SRC + "/us/**/*.asm", recursive=True)]
lab = re.compile(r"^([A-Za-z_][A-Za-z0-9_]*):")
ref = re.compile(r"\b(?:jsr|jmp)\s+\(?([A-Za-z_][A-Za-z0-9_]*)|\.addr\s+([A-Za-z_][A-Za-z0-9_]*)|\b(?:bne|beq|bcc|bcs|bpl|bmi|bvc|bvs)\s+([A-Za-z_][A-Za-z0-9_]*)")
body, where, order = {}, {}, []
for f in files:
    cur = None
    for i, line in enumerate(open(f, encoding="utf-8", errors="replace")):
        code = line.split(";", 1)[0]
        m = lab.match(code)
        if m:
            cur = m.group(1); body.setdefault(cur, []); where[cur] = (os.path.relpath(f, SRC), i + 1); order.append(cur)
            continue
        if cur:
            body[cur].append(code)
calls = {}
for k, lines in body.items():
    s = set()
    for l in lines:
        for m in ref.finditer(l):
            t = m.group(1) or m.group(2) or m.group(3)
            if t in body and t != k: s.add(t)
    calls[k] = s
# fallthrough: a routine without rts/jmp/rti at end falls into the next label
for a, b in zip(order, order[1:]):
    lines = [l.strip() for l in body[a] if l.strip()]
    if lines and not re.match(r"(rts|rti|jmp)\b", lines[-1]):
        calls[a].add(b)
roots = sys.argv[1:]
seen, stack = set(), list(roots)
while stack:
    r = stack.pop()
    if r in seen or r not in body: continue
    seen.add(r); stack.extend(calls[r])
tot = 0
for r in sorted(seen, key=lambda r: where[r]):
    n = sum(1 for l in body[r] if l.strip() and not l.strip().startswith("."))
    tot += n
    print(f"{where[r][0]}:{where[r][1]}\t{r}\t{n}")
print("routines", len(seen), "instructions", tot, file=sys.stderr)
