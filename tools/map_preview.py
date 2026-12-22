"""Draw the world map from --export-data's files, to see what map/*.txt say.

Usage: python tools/map_preview.py <exported folder> [out.png]
                                   [--area x0 y0 x1 y1] [--scale 1|2|4] [--grid]

<exported folder> is what `ProjectPollyanna --export-data` wrote; export
with your mod turned on to see the map with its changes. The picture is
reference only: the game never reads it.

- Without --area, the whole world (chunk rows 32-255) at a quarter of its
  size: one chunk (64x64 pixels in the game) is 16x16 pixels, so pixel
  (x, y) is chunk column x // 16, row y // 16 + 32 in chunks.txt.
- --area x0 y0 x1 y1 draws chunks x0..x1, rows y0..y1 (inclusive), at
  full size unless --scale says otherwise.
- --grid draws a line round each chunk and a stronger one round each
  sector (4x4 chunks).

The layout is map.h's (the port's src/game/map.h); colours are
map/palettes.txt's in the port's default NES colours. A chunk the game
takes from the save (80 and up in chunks.txt) is drawn as a magenta
checker. Needs Pillow and numpy.
"""
import os, re, sys

import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)


def nes_colours():
    """The port's default NES colours (k_fceux in src/gfx/nes_palette.c)."""
    src = open(os.path.join(ROOT, "src", "gfx", "nes_palette.c"), encoding="utf-8").read()
    table = re.search(r"k_fceux\[64\]\s*=\s*\{(.*?)\};", src, re.S).group(1)
    vals = [int(v, 16) for v in re.findall(r"0x([0-9A-Fa-f]{8})", table)]
    return np.array([[(v >> 16) & 255, (v >> 8) & 255, v & 255] for v in vals], dtype=np.uint8)


def rows(path, pattern):
    for line in open(path, encoding="utf-8"):
        line = line.split("#", 1)[0].strip()
        m = re.match(pattern, line)
        if m:
            yield m


def load(folder):
    m = os.path.join(folder, "map")
    chunks = np.zeros((256, 256), dtype=np.int32)
    for r in rows(os.path.join(m, "chunks.txt"), r"(\d+):(.*)"):
        chunks[int(r.group(1))] = [int(v, 16) for v in r.group(2).split()]
    sectors = np.zeros((64, 64, 4), dtype=np.int32)
    for r in rows(os.path.join(m, "sectors.txt"), r"(\d+):(.*)"):
        sectors[int(r.group(1))] = [[int(v, 16) for v in s.split("/")] for s in r.group(2).split()]
    cell_mt = np.zeros((64, 64, 16), dtype=np.int32)
    cell_pal = np.zeros((64, 64, 16), dtype=np.int32)
    meta = np.zeros((64, 128, 4), dtype=np.int32)
    ts = None
    for line in open(os.path.join(m, "tilesets.txt"), encoding="utf-8"):
        line = line.split("#", 1)[0].strip()
        h = re.match(r"\[tileset ([0-9A-Fa-f]+)\]", line)
        if h:
            ts = int(h.group(1), 16)
            continue
        c = re.match(r"chunk ([0-9A-Fa-f]+) =(.*)", line)
        if c:
            cells = [v.split("/") for v in c.group(2).split()]
            cell_mt[ts, int(c.group(1), 16)] = [int(a, 16) for a, _ in cells]
            cell_pal[ts, int(c.group(1), 16)] = [int(b, 16) for _, b in cells]
            continue
        t = re.match(r"metatile ([0-9A-Fa-f]+) =([^/]*)", line)
        if t:
            meta[ts, int(t.group(1), 16)] = [int(v, 16) for v in t.group(2).split()]
    pals = np.zeros((64, 16), dtype=np.int32)
    for r in rows(os.path.join(m, "palettes.txt"), r"palette ([0-9A-Fa-f]+) =(.*)"):
        v = [int(x, 16) for x in r.group(2).split()]
        # As the town map reads them (world_map.c's sector_palette): the
        # colour behind each palette is the first one.
        v[12], v[14] = 0x0F, 0x30
        pals[int(r.group(1), 16)] = [(x if i & 3 else v[0]) & 0x3F for i, x in enumerate(v)]
    # Graphics: 1KB CHR bank b, tile t -> 8x8 colour numbers.
    tiles = np.zeros((256, 64, 8, 8), dtype=np.uint8)
    for b in range(32):
        p = os.path.join(folder, "graphics", "chr_%02X.png" % b)
        if not os.path.exists(p):
            continue
        g = np.asarray(Image.open(p).convert("L"), dtype=np.int32)
        g = ((g + 42) // 85).clip(0, 3).astype(np.uint8)
        t = g.reshape(32, 8, 16, 8).transpose(0, 2, 1, 3).reshape(512, 8, 8)
        tiles[b * 8:(b + 1) * 8] = t.reshape(8, 64, 8, 8)
    return chunks, sectors, cell_mt, cell_pal, meta, pals, tiles


def draw(data, x0, y0, x1, y1):
    """Chunks x0..x1, rows y0..y1 at full size, as NES colour numbers."""
    chunks, sectors, cell_mt, cell_pal, meta, pals, tiles = data
    cy, cx = np.mgrid[y0:y1 + 1, x0:x1 + 1]
    sel = chunks[cy, cx]
    sec = sectors[cy >> 2, cx >> 2]
    ts1, ts2 = sec[..., 2], sec[..., 3]
    # 16 cells per chunk, 4 tiles per cell: a 8x8 grid of tiles per chunk.
    k = np.arange(64)
    cell = ((k // 8) // 2) * 4 + (k % 8) // 2
    q = ((k // 8) % 2) * 2 + (k % 8) % 2
    sel3 = sel[..., None]
    csec = (sel3 & 0x40) != 0
    cts = np.where(csec, ts2[..., None], ts1[..., None])
    mt = cell_mt[cts & 0x3F, sel3 & 0x3F, cell] ^ np.where(csec, 0x80, 0)
    pal = cell_pal[cts & 0x3F, sel3 & 0x3F, cell]
    msec = (mt & 0x80) != 0
    dts = np.where(msec, ts2[..., None], ts1[..., None])
    tile = meta[dts & 0x3F, mt & 0x7F, q] ^ np.where(msec, 0x40, 0)
    bank = np.where(tile & 0x40, ts2[..., None], ts1[..., None])
    px = tiles[bank & 0xFF, tile & 0x3F]                      # (h, w, 64, 8, 8)
    colour = pals[sec[..., 0][..., None, None, None], (pal[..., None, None] * 4 + px) * (px != 0)]
    h, w = sel.shape
    img = colour.reshape(h, w, 8, 8, 8, 8).transpose(0, 2, 4, 1, 3, 5).reshape(h * 64, w * 64)
    # From the save: a checker, as the files can't say which chunk it is.
    save = np.kron(sel >= 0x80, np.ones((64, 64), dtype=bool))
    check = (np.indices(img.shape).sum(0) // 8) % 2 == 0
    img = np.where(save & check, 0x24, np.where(save, 0x0F, img))
    return img


def common(blocks):
    """Each row's most common colour (a tie: the first of them)."""
    counts = (blocks[:, :, None] == blocks[:, None, :]).sum(2)
    return blocks[np.arange(len(blocks)), counts.argmax(1)]


def main():
    args = sys.argv[1:]
    if not args or args[0].startswith("-"):
        print(__doc__)
        return 2
    folder = args.pop(0)
    out = args.pop(0) if args and not args[0].startswith("-") else "map_preview.png"
    area, scale, grid = None, None, False
    while args:
        a = args.pop(0)
        if a == "--area":
            area = [int(args.pop(0)) for _ in range(4)]
        elif a == "--scale":
            scale = int(args.pop(0))
        elif a == "--grid":
            grid = True
        else:
            print("unknown option " + a)
            return 2
    x0, y0, x1, y1 = area or (0, 32, 255, 255)
    y0 = max(y0, 32)
    scale = scale or (1 if area else 4)
    data = load(folder)
    rgb = nes_colours()
    strips = []
    for ys in range(y0, y1 + 1, 16):  # in strips: the whole world at once is too big
        img = draw(data, x0, ys, x1, min(ys + 15, y1))
        if scale > 1:
            h, w = img.shape
            blocks = img.reshape(h // scale, scale, w // scale, scale).transpose(0, 2, 1, 3).reshape(-1, scale * scale)
            img = np.concatenate([common(blocks[i:i + 100000]) for i in range(0, len(blocks), 100000)]).reshape(h // scale, w // scale)
        strips.append(rgb[img])
    pic = Image.fromarray(np.concatenate(strips))
    if grid:
        d = ImageDraw.Draw(pic)
        c = 64 // scale
        for i in range(x1 - x0 + 2):
            d.line([(i * c, 0), (i * c, pic.height)], fill=(255, 0, 255) if (x0 + i) % 4 == 0 else (90, 90, 90))
        for j in range(y1 - y0 + 2):
            d.line([(0, j * c), (pic.width, j * c)], fill=(255, 0, 255) if (y0 + j) % 4 == 0 else (90, 90, 90))
    pic.save(out)
    print("wrote %s (%d x %d): chunks %d-%d, rows %d-%d, 1/%d size" % (out, pic.width, pic.height, x0, x1, y0, y1, scale))
    return 0


if __name__ == "__main__":
    sys.exit(main())
