#!/usr/bin/env python3
"""What the game shows and says about the N64 controller, changed to the GameCube's.

gcmod.py ROM -o gcmod.h [--preview DIR]

Makes a list of replacements (ROM offset, bytes) that the port lays over the ROM while it reads it. The ROM itself stays as it is.
 - pictures of buttons: drawn here from scratch, packed like the game's textures
 - speech 173 and 226: Conker's "Z" becomes his own "L" from speech 169. The MP3 frames are moved as they are, nothing is encoded
   again. All of that comes from your ROM; this file holds only frame numbers.
"""
import argparse
import struct
import sys
import zlib
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent.parent.parent))
from cbfd import audio, textures as T                    # noqa: E402
from cbfd.rom import Rom, parse_table                    # noqa: E402

# -- pictures --------------------------------------------------------------------------------------------------------
N = 8                                                     # samples a pixel, each way
LETTERS = {                                               # strokes in a box 0..1 across and down: polylines
    "A": [[(0, 1), (.5, 0), (1, 1)], [(.2, .66), (.8, .66)]],
    "B": [[(0, 0), (0, 1), (.65, 1), (.95, .88), (.95, .62), (.65, .48), (0, .48)], [(0, 0), (.6, 0), (.88, .12), (.88, .36), (.6, .48)]],
    "L": [[(0, 0), (0, 1), (.85, 1)]],
    "R": [[(0, 1), (0, 0), (.65, 0), (.95, .13), (.95, .4), (.65, .53), (0, .53)], [(.5, .53), (1, 1)]],
    "S": [[(.95, .12), (.7, 0), (.25, 0), (.03, .14), (.03, .36), (.25, .48), (.75, .52), (.97, .64), (.97, .86), (.75, 1), (.3, 1), (.05, .88)]],
    "T": [[(0, 0), (1, 0)], [(.5, 0), (.5, 1)]],
    "C": [[(1, .18), (.7, 0), (.3, 0), (0, .25), (0, .75), (.3, 1), (.7, 1), (1, .82)]],
}


def field(w, h):
    y, x = np.mgrid[0:h * N, 0:w * N]
    return (x + .5) / N, (y + .5) / N


def stroke(x, y, letter, x0, y0, w, h, thick):
    """Mask of a letter drawn with a round pen."""
    m = np.zeros(x.shape, bool)
    for line in LETTERS[letter]:
        for (ax, ay), (bx, by) in zip(line, line[1:]):
            ax, bx, ay, by = x0 + ax * w, x0 + bx * w, y0 + ay * h, y0 + by * h
            dx, dy = bx - ax, by - ay
            t = np.clip(((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy), 0, 1)
            m |= (x - ax - t * dx) ** 2 + (y - ay - t * dy) ** 2 < (thick / 2) ** 2
    return m


class Picture:
    def __init__(self, w, h):
        self.x, self.y = field(w, h)
        self.w, self.h = w, h
        self.c = np.zeros((h * N, w * N, 4))

    def put(self, mask, colour):
        colour = np.asarray(colour, float)
        self.c[mask] = np.append(colour, 255) if colour.ndim == 1 else np.concatenate([colour[mask], np.full((mask.sum(), 1), 255.)], 1)

    def disc(self, cx, cy, r, colour, light=0.35):
        """A round cap, lighter at the upper left."""
        d = np.hypot(self.x - cx, self.y - cy)
        k = 1 + light * np.clip(-((self.x - cx) + (self.y - cy) * 1.3) / (r * 1.6), -1, 1)
        self.put(d < r, np.clip(k[..., None] * np.array(colour, float), 0, 255))

    def done(self):
        """RGBA rows, 8 bits; alpha is on or off at the edge where the format has one bit."""
        c = self.c.reshape(self.h, N, self.w, N, 4)
        a = c[..., 3].mean((1, 3))
        rgb = (c[..., :3] * c[..., 3:] / 255).mean((1, 3)) / np.maximum(a, 1)[..., None] * 255
        return np.dstack([rgb, a]).round().clip(0, 255).astype(np.uint8)


def round_button(letter, colour, r, size):
    p = Picture(32, 32)
    p.disc(16, 16, r, (24, 24, 28), 0)
    p.disc(16, 16, r - 1.2, colour)
    w, h = size * .8, size
    p.put(stroke(p.x, p.y, letter, 16.9 - w / 2, 16.9 - h / 2, w, h, 2.6), [v * .35 for v in colour])
    p.put(stroke(p.x, p.y, letter, 16 - w / 2, 16 - h / 2, w, h, 2.6), (244, 244, 244))
    return p.done()


def shoulder(letter):
    """L and R: grey, arched at the top, falling off to the outside."""
    p = Picture(32, 16)
    x = p.x if letter == "L" else 32 - p.x
    top = 1 + 6.5 * np.clip(1 - x / 15, 0, 1) ** 2 + 2.2 * np.clip((x - 20) / 12, 0, 1) ** 2
    p.put((p.y > top) & (p.y < 15.5) & (x > .5) & (x < 31.5), (24, 24, 28))
    k = np.clip(1.25 - (p.y - top) / 22, .6, 1.3)
    p.put((p.y > top + 1.1) & (p.y < 14.4) & (x > 1.6) & (x < 30.4), k[..., None] * np.array((150, 152, 160.)))
    p.put(stroke(p.x, p.y, letter, 13.4, 5.2, 6, 7.2, 2.2), (30, 30, 36))
    return p.done()


def start():
    """The small grey button in the middle, stretched so that its name fits on it."""
    p = Picture(32, 16)
    d = np.hypot(np.maximum(np.abs(p.x - 16) - 9, 0), p.y - 8)
    k = np.clip(1.2 - p.y / 28, .6, 1.3)
    p.put(d < 7, (24, 24, 28))
    p.put(d < 6, k[..., None] * np.array((196, 198, 206.)))
    for i, letter in enumerate("START"):
        p.put(stroke(p.x, p.y, letter, 4.2 + 5 * i, 5, 3.4, 6, 1.35), (24, 24, 30))
    return p.done()


def stick(step):
    """The control stick from above in its eight-sided gate; step 0 to 5 moves it from left to right."""
    p = Picture(32, 32)
    a, b = np.abs(p.x - 16), np.abs(p.y - 16)
    p.put(np.maximum(np.maximum(a, b), (a + b) * .7071) < 15, (28, 28, 32))
    p.put(np.maximum(np.maximum(a, b), (a + b) * .7071) < 13.6, (78, 80, 88))
    cx = 16 + (-4, -2.4, -.8, .8, 2.4, 4)[step]
    p.disc(cx + .8, 17, 9.6, (30, 30, 34), 0)
    p.disc(cx, 16, 9.4, (176, 178, 186))
    for r in (7.2, 4.6):
        p.disc(cx, 16, r, (112, 114, 122), .1)
        p.disc(cx, 16, r - 1.1, (176, 178, 186), .2)
    return p.done()


def c_stick(direction, size):
    """The yellow C stick with an arrow for the way it is pushed."""
    p = Picture(size, size)
    dx, dy = {"left": (-1, 0), "right": (1, 0), "up": (0, -1), "down": (0, 1)}[direction]
    s, m = size / 32, size / 2
    p.disc(m - dx * 3 * s, m - dy * 3 * s, 12.4 * s, (60, 48, 8), 0)
    p.disc(m - dx * 3 * s, m - dy * 3 * s, 11.2 * s, (250, 208, 24), .22)
    p.put(stroke(p.x, p.y, "C", m - dx * 3 * s - 4 * s, m - dy * 3 * s - 5 * s, 8 * s, 10 * s, 2.8 * s), (90, 66, 0))
    along, side = (p.x - m) * dx + (p.y - m) * dy, np.abs((p.x - m) * dy - (p.y - m) * dx)
    p.put((along > 7.6 * s) & (side < (16.6 * s - along) * .95), (60, 48, 8))
    p.put((along > 9 * s) & (side < (15 * s - along) * .95), (255, 236, 120))
    return p.done()


def pack(rows, siz, limit):
    """The game's stored form: u32 size and raw deflate; words of odd rows swapped. Fewer shades until it fits."""
    h, w = rows.shape[:2]
    for step in (1, 4, 8, 12, 16, 24, 32, 48):
        c = np.minimum((rows.astype(int) + step // 2) // step * step, 255).astype(np.uint8)
        c[c[..., 3] < 8] = 0
        if siz == 3:
            raw = c.reshape(h, -1).copy()
        else:
            v = c.astype(np.uint32) >> 3
            v = v[..., 0] << 11 | v[..., 1] << 6 | v[..., 2] << 1 | (c[..., 3] >= 128)
            v[c[..., 3] < 128] = 0
            raw = v.astype(">u2").view(np.uint8).reshape(h, -1).copy()
        raw = T.unswizzle(raw, siz).tobytes()               # the swap undoes itself
        z = zlib.compressobj(9, zlib.DEFLATED, -15, 9)
        out = struct.pack(">I", len(raw)) + z.compress(raw) + z.flush()
        if len(out) <= limit:
            back = np.frombuffer(T.decode(raw, 0, siz, w, h), np.uint8).reshape(h, w, 4)
            return out, back
    raise ValueError("picture does not fit")


def pictures(rom):
    """(texture number, size code, rows)"""
    out = [(2164, 3, round_button("A", (0, 164, 120), 14.5, 13)), (2168, 3, round_button("B", (214, 30, 44), 12, 11)),
           (2941, 2, shoulder("L")), (3668, 2, shoulder("R")),
           (7731, 2, start())]                             # in place of Z, which no text shows any more; see controls.c
    out += [(n, 2, c_stick(d, 32)) for n, d in ((2985, "left"), (3744, "right"), (4695, "up"), (1689, "down"))]
    return out + [(2023 + i, 3, stick(i)) for i in range(6)]


# -- speech ----------------------------------------------------------------------------------------------------------
class Mp3:
    """Mono MPEG-2 Layer III as the game stores it, with its lip-sync records between the frames."""

    def __init__(self, data):
        self.data, self.frames, pos = bytearray(data), [], 0
        stream = bytearray()                                # the main data of all frames in a row
        while pos < len(data):
            head = audio.frame_header(data, pos)
            if head:
                if pos + head[0] > len(data):
                    break
                if head[3] != 1 or head[4] != 576 or not data[pos + 1] & 1:
                    raise ValueError("not the kind of MP3 this was made for")
                side = int.from_bytes(data[pos + 4:pos + 13], "big")    # 8 bits main_data_begin, 1 private, 63 for the granule
                start = len(stream) - (side >> 64)
                length = (side >> 51 & 0xFFF) + 7 >> 3
                self.frames.append([pos, head[0] - 13, side & (1 << 63) - 1, start, length, len(stream)])
                stream += data[pos + 13:pos + head[0]]
                pos += head[0]
            elif data[pos:pos + 2] == b"L:":
                pos += 9
            else:
                break
        self.units = [(f[2], bytes(stream[f[3]:f[3] + f[4]])) for f in self.frames]

    def write(self):
        """Lay the units out anew over the frames; they may start up to 255 bytes before their own frame."""
        end = sum(f[1] for f in self.frames)
        stream, at = bytearray(end), 0
        for i, (f, (side, main)) in enumerate(zip(self.frames, self.units)):
            at = max(at, f[5] - 255)
            if at + len(main) > f[5] + f[1]:
                raise ValueError(f"frame {i} does not fit")
            stream[at:at + len(main)] = main
            self.data[f[0] + 4:f[0] + 13] = ((f[5] - at) << 64 | side).to_bytes(9, "big")
            at += len(main)
        for f in self.frames:
            self.data[f[0] + 13:f[0] + 13 + f[1]] = stream[f[5]:f[5] + f[1]]
        return bytes(self.data)


def louder(unit, steps):
    """global_gain in steps of 1.5 dB"""
    side, main = unit
    gain = side >> 34 & 0xFF
    return (side & ~(0xFF << 34) | max(0, min(255, gain + steps)) << 34, main) if len(main) else unit


L_FROM = (169, 83)                                          # speech and first frame of the spoken "L"
Z_AT = ((173, 28, 12, 0), (226, 111, 12, 0))                # speech, first frame of the "Z", frames, louder by


def speeches(rom):
    base, _, _ = rom.section(audio.SPEECH[rom.build])
    table = parse_table(rom.data, base)

    def load(n):
        return base + table[n][0], rom.data[base + table[n][0]:base + table[n][0] + table[n][1]]
    letter = Mp3(load(L_FROM[0])[1])
    for n, first, count, gain in Z_AT:
        at, data = load(n)
        m = Mp3(data)
        m.units[first:first + count] = [louder(u, gain) for u in letter.units[L_FROM[1]:L_FROM[1] + count]]
        yield n, at, data, m.write()


# -- all ---------------------------------------------------------------------------------------------------------------

def replacements(rom, preview=None):
    out, offsets = [], rom.texture_offsets()
    for n, siz, rows in pictures(rom):
        at, size = offsets[n]
        data, back = pack(rows, siz, size)
        out.append((at, data))
        if preview:
            T.write_png(preview / f"{n}.png", back.shape[1], back.shape[0], back.tobytes())
    for n, at, old, new in speeches(rom):
        a = next(i for i in range(len(old)) if old[i] != new[i])
        b = next(i for i in range(len(old), 0, -1) if old[i - 1] != new[i - 1])
        out.append((at + a, new[a:b]))
        if preview:
            (preview / f"{n}.mp3").write_bytes(audio.split_speech(new)[0])
    return sorted(out)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("rom")
    ap.add_argument("-o", "--output", required=True)
    ap.add_argument("--preview", type=Path)
    a = ap.parse_args()
    if a.preview:
        a.preview.mkdir(parents=True, exist_ok=True)
    rom = Rom(a.rom)
    if rom.build != "us":
        sys.exit("the port needs the US ROM")
    s, data = "/* made by port/tools/gcmod.py from your ROM: do not share */\nstatic const struct { u32 at, size, from; } mod_list[] = {\n", b""
    for at, d in replacements(rom, a.preview):
        s += f"\t{{ 0x{at:X}, {len(d)}, {len(data)} }},\n"
        data += d
    s += "};\nstatic const u8 mod_data[] = {\n" + "".join("\t" + "".join(f"{b}," for b in data[i:i + 32]) + "\n" for i in range(0, len(data), 32)) + "};\n"
    Path(a.output).write_text(s)


if __name__ == "__main__":
    main()
