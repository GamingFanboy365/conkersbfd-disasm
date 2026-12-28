#!/usr/bin/env python3
"""Draw the port's own banner (96x32) and memory card icon (32x32): an acorn on a green field.

art.py --bin FILE    disc banner file (opening.bnr)
art.py --header FILE C arrays card_banner[] and card_icon[] in RGB5A3, for the memory card file
"""
import math
import struct
import sys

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


def banner():
    def text(s, n):
        return s.encode("latin-1")[:n - 1].ljust(n, b"\0")
    return (b"BNR1".ljust(0x20, b"\0") + rgb5a3(image(96)) + text("CBFD port", 0x20) + text("Homebrew", 0x20)
            + text("Conker's Bad Fur Day, GameCube port", 0x40) + text("Unofficial homebrew, needs your own ROM", 0x40)
            + text("Recompiled from the Nintendo 64 ROM\nthat this disc was built with.", 0x80))


def header():
    s = "/* made by port/tools/art.py */\n#include <stdint.h>\n"
    for name, w in (("card_banner", 96), ("card_icon", 32)):
        d = struct.unpack(f">{w * 32}H", rgb5a3(image(w)))
        s += f"const uint16_t {name}[{len(d)}] __attribute__((aligned(32))) = {{\n"
        s += "".join(" " + "".join(f"0x{v:04X}," for v in d[i:i + 16]) + "\n" for i in range(0, len(d), 16)) + "};\n"
    return s


if __name__ == "__main__":
    if len(sys.argv) != 3 or sys.argv[1] not in ("--bin", "--header"):
        sys.exit(__doc__)
    if sys.argv[1] == "--bin":
        open(sys.argv[2], "wb").write(banner())
    else:
        open(sys.argv[2], "w").write(header())
