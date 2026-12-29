#!/usr/bin/env python3
"""Draw the port's own banner (96x32) and memory card icon (32x32): an acorn on a green field.
Both are made from the game's logo when a ROM is given: the logo is read from your ROM, nothing of it is kept here.

art.py --bin FILE [ROM]   disc banner file (opening.bnr)
art.py --header FILE [ROM]  C arrays card_banner[] and card_icon[] in RGB5A3, for the memory card file
"""
import math
import struct
import sys
from pathlib import Path

FONT = {"C": "0110100110001001 0110", "B": "11101001111010011110", "F": "11111000111010001000", "D": "11101001100110011110"}


def acorn(x, y):
    """Colour of a point of the 32x32 icon."""
    dx, dy = x - 15.5, y - 16
    bg = (28, 96 - int(1.4 * y), 44)
    if -13 <= dy < -9 and abs(dx - 1) < 1.6:
        return (96, 62, 30)                                             # stem
    if -10 <= dy < -1 and (dx / 11.5) ** 2 + ((dy + 1) / 9) ** 2 < 1:   # cup with a scale pattern
        k = 24 if (int(x + y) % 4 == 0 or int(x - y) % 4 == 0) else 0
        return (134 - k - int(dx * 3), 88 - k - int(dx * 2), 44 - k // 2)
    if -1 <= dy < 13 and abs(dx) < 9.5 * math.sqrt(max(0, 1 - ((dy + 1) / 14.5) ** 2)):   # nut
        light = max(0, 1 - math.hypot(dx + 4, dy - 1) / 6)
        return tuple(min(255, int(c - dx * 5 + 70 * light)) for c in (200, 138, 58))
    return bg


def image(width):
    """Rows of RGB tuples, 32 high. 96 wide: the acorn at the left, the letters at the right."""
    rows = [[acorn(x, y) for x in range(32)] for y in range(32)]
    if width > 32:
        for y in range(32):
            rows[y] += [(28, 96 - int(1.4 * y), 44)] * (width - 32)
        for i, c in enumerate("CBFD"):
            bits = FONT[c].replace(" ", "")
            for k, b in enumerate(bits):
                if b == "1":
                    for yy in range(3):
                        for xx in range(3):
                            px, py = 34 + 15 * i + 3 * (k % 4) + xx, 9 + 3 * (k // 4) + yy
                            rows[py][px] = (240, 224, 160)
    return rows


def rgb5a3(rows):
    """4x4 tiles of opaque RGB555."""
    out = bytearray()
    for ty in range(0, len(rows), 4):
        for tx in range(0, len(rows[0]), 4):
            for y in range(4):
                for x in range(4):
                    r, g, b = (max(0, min(255, v)) for v in rows[ty + y][tx + x])
                    out += struct.pack(">H", 0x8000 | r >> 3 << 10 | g >> 3 << 5 | b >> 3)
    return bytes(out)


# The logo stands upright, one word below the other. These outlines cut out BAD (with "Conker's"), FUR and DAY, in pixels of the logo.
WORDS = [[(8, 0), (150, 0), (150, 60), (131, 79), (106, 78), (103, 73), (80, 67.5), (66, 66), (24, 61), (8, 45)],
         [(24, 61), (66, 66), (80, 67.5), (103, 73), (106, 78), (131, 79), (140, 90), (140, 131), (126, 130.5), (116, 128.5), (103, 127.5),
          (83, 125), (64, 125), (50, 120), (22, 121)],
         [(22, 121), (50, 120), (64, 125), (83, 125), (103, 127.5), (116, 128.5), (126, 130.5), (140, 131), (145, 192), (20, 192)]]
# for each word: the logo's x at its left edge, the logo's y at its lower edge at the left and at the right, banner x at its left edge
PLACES = [(28, 63, 79, 2), (28, 120, 131, 32.5), (28, 191, 189, 63.5)]
SCALE_X, SCALE_Y, BOTTOM = 0.27, 0.33, 30
SCRIBBLE = (10, 0, 2, 0.5, 0.56, 0.32)       # "Conker's": the logo's x and y, the banner's x and y, scale across and down

ICON = (20, 143, -30, 192)                   # the part of the logo in the memory card icon: x from, to, y from, to. Room above for "Conker's"
ICON_SCRIBBLE = (10, 0, 1, 0, 0.33, 0.165)


def inside(outline, x, y):
    odd = False
    for (x0, y0), (x1, y1) in zip(outline, outline[1:] + outline[:1]):
        if (y0 > y) != (y1 > y) and x < x0 + (y - y0) * (x1 - x0) / (y1 - y0):
            odd = not odd
    return odd


def logo_parts(rom):
    """The game's logo, the same without "Conker's", the pixels of "Conker's", and those with their neighbours."""
    from cbfd.sprites import grid
    logo = grid(rom, 2412, 5, 6, (0, 3, 32, 32))                        # 192 rows of 160 RGBA pixels
    high, wide = logo.shape[:2]
    # "Conker's" is written over BAD and would be a smudge at this size: take it off and draw it larger on its own
    red = {(x, y) for y in range(43) for x in range(100)
           if y < (43 if x < 35 else 27 if x < 72 else 36) and logo[y, x, 3] > 60 and logo[y, x, 0] > 125
           and max(int(logo[y, x, 1]), int(logo[y, x, 2])) * 2.4 < logo[y, x, 0]}
    clean = logo.copy()
    near = {(x + i, y + k) for x, y in red for i in (-1, 0, 1) for k in (-1, 0, 1)}
    for x, y in near:
        if 0 <= x < wide and 0 <= y < high:
            clean[y, x] = 0
            below = [v for v in range(y, y + 18) if (x, v) not in near and logo[v, x, 3] > 200 and logo[v, x, 0] > 170]
            if x >= 36 and y >= 13 and below:                            # over a letter: the nearest clean, bright pixel below
                clean[y, x] = logo[below[0], x]
    clean[30:52, 122:] = 0                                              # the trademark sign is too small to read
    return logo, clean, red, near


def icon_image(rom):
    """The logo as it is, upright, 32x32."""
    logo, clean, red, near = logo_parts(rom)
    left, right, top, bottom = ICON
    sx, sy, atx, aty, across, down = ICON_SCRIBBLE
    n, rows = 8, []
    for by in range(32):
        row = []
        for bx in range(32):
            back = (22, 14 + by // 4, 30 + by // 2)
            total = [0, 0, 0]
            for k in range(n * n):
                px, py, c = bx + (k % n + 0.5) / n, by + (k // n + 0.5) / n, back
                x, y = left + (px - 1) * (right - left) / 30, top + (py - 0.5) * (bottom - top) / 31
                if 0 <= x < logo.shape[1] and 0 <= y < logo.shape[0]:
                    *p, a = (int(v) for v in clean[int(y), int(x)])
                    c = tuple((v * a + o * (255 - a)) / 255 for v, o in zip(p, c))
                x, y = (px - atx) / across + sx, (py - aty) / down + sy
                if x >= 0 and y >= 0 and (int(x), int(y)) in red:
                    c = (255, 40, 24)
                elif x >= 0 and y >= 0 and (int(x), int(y)) in near:
                    c = tuple(v * 0.45 for v in c)
                total = [t + v for t, v in zip(total, c)]
            row.append(tuple(round(t / (n * n)) for t in total))
        rows.append(row)
    return rows


def logo_image(rom):
    """The game's logo with its three words side by side, 96x32."""
    logo, clean, red, near = logo_parts(rom)
    high, wide = logo.shape[:2]
    words = [[[inside(w, x + 0.5, y + 0.5) for x in range(wide)] for y in range(high)] for w in WORDS]
    sx, sy, atx, aty, across, down = SCRIBBLE
    n, rows = 6, []                                                     # n x n samples a pixel
    for by in range(32):
        row = []
        for bx in range(96):
            back = (22, 14 + by // 4, 30 + by // 2)
            total = [0, 0, 0]
            for k in range(n * n):
                px, py, c = bx + (k % n + 0.5) / n, by + (k // n + 0.5) / n, back
                for word, (left, low0, low1, at) in zip(words, PLACES):
                    x = (px - at) / SCALE_X + left
                    y = low0 + (low1 - low0) * (x - left) / 105 - (BOTTOM - py) / SCALE_Y
                    if 0 <= x < wide and 0 <= y < high and word[int(y)][int(x)]:
                        *p, a = (int(v) for v in clean[int(y), int(x)])
                        c = tuple((v * a + o * (255 - a)) / 255 for v, o in zip(p, c))
                x, y = (px - atx) / across + sx, (py - aty) / down + sy
                if x >= 0 and y >= 0 and (int(x), int(y)) in red:
                    c = (255, 40, 24)
                elif x >= 0 and y >= 0 and (int(x), int(y)) in near:
                    c = tuple(v * 0.45 for v in c)                       # a dark edge
                total = [t + v for t, v in zip(total, c)]
            row.append(tuple(round(t / (n * n)) for t in total))
        rows.append(row)
    return rows


def banner(rom=None):
    def text(s, n):
        return s.encode("latin-1")[:n - 1].ljust(n, b"\0")
    return (b"BNR1".ljust(0x20, b"\0") + rgb5a3(logo_image(rom) if rom else image(96)) + text("Conker's Bad Fur Day", 0x20) + text("Homebrew", 0x20)
            + text("Conker's Bad Fur Day, GameCube port", 0x40) + text("Unofficial homebrew, needs your own ROM", 0x40)
            + text("Recompiled from the Nintendo 64 ROM\nthat this disc was built with.", 0x80))


def header(rom=None):
    s = "/* made by port/tools/art.py */\n#include <stdint.h>\n"
    for name, w, logo in (("card_banner", 96, logo_image), ("card_icon", 32, icon_image)):
        d = struct.unpack(f">{w * 32}H", rgb5a3(logo(rom) if rom else image(w)))
        s += f"const uint16_t {name}[{len(d)}] __attribute__((aligned(32))) = {{\n"
        s += "".join(" " + "".join(f"0x{v:04X}," for v in d[i:i + 16]) + "\n" for i in range(0, len(d), 16)) + "};\n"
    return s


if __name__ == "__main__":
    if len(sys.argv) not in (3, 4) or sys.argv[1] not in ("--bin", "--header"):
        sys.exit(__doc__)
    sys.path.insert(0, str(Path(__file__).resolve().parent.parent.parent))
    from cbfd.rom import Rom
    given = Rom(sys.argv[3]) if len(sys.argv) == 4 else None
    if sys.argv[1] == "--bin":
        open(sys.argv[2], "wb").write(banner(given))
    else:
        open(sys.argv[2], "w").write(header(given))
