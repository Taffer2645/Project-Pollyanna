"""Lists the DLLs a Windows program loads at start, and fails if one of them
is Visual C++'s own (VCRUNTIME140.dll and the like): a PC without Microsoft's
Visual C++ Redistributable doesn't have those, and the program wouldn't start.

    python tools/check_windows_exe.py build/bin/ProjectPollyanna.exe
"""
import re
import struct
import sys

# (msvcrt.dll and ucrtbase.dll, without a version number, are Windows' own.)
RUNTIME = re.compile(r"(vcruntime|msvcp|msvcr|concrt|vcomp)\d", re.I)


def imports(path):
    d = open(path, "rb").read()
    pe = struct.unpack_from("<I", d, 0x3C)[0]
    if d[:2] != b"MZ" or d[pe:pe + 4] != b"PE\0\0":
        sys.exit(f"{path}: not a Windows program")
    count, opt_size = struct.unpack_from("<H12xH", d, pe + 6)
    opt = pe + 24
    dirs = opt + (112 if struct.unpack_from("<H", d, opt)[0] == 0x20B else 96)
    sections = [struct.unpack_from("<IIII", d, opt + opt_size + 40 * i + 8) for i in range(count)]

    def at(rva):
        for size, start, raw_size, raw in sections:
            if start <= rva < start + max(size, raw_size):
                return rva - start + raw
        sys.exit(f"{path}: address {rva:#x} is in no section")

    names = []
    # The import table, and the delay-loaded one: entry size, name's place.
    for index, entry, name in ((1, 20, 12), (13, 32, 4)):
        rva = struct.unpack_from("<I", d, dirs + 8 * index)[0]
        o = at(rva) if rva else None
        while o is not None and struct.unpack_from("<I", d, o + name)[0]:
            n = at(struct.unpack_from("<I", d, o + name)[0])
            names.append(d[n:d.index(b"\0", n)].decode("ascii"))
            o += entry
    return names


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    found = imports(sys.argv[1])
    print("Loads:", ", ".join(found))
    if not found:
        sys.exit("No DLLs found at all: is this the right file?")
    bad = [n for n in found if RUNTIME.match(n)]
    if bad:
        sys.exit("Needs Visual C++'s files: " + ", ".join(bad))
    print("OK: only Windows' own files.")
