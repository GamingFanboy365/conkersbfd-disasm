"""Models: container parsing, display-list interpretation and OBJ/MTL export.

See docs/models.md for the formats. Usage: python3 -m cbfd.models ROM OUT [kind ...]"""
import json
import struct
import sys
import zlib
from multiprocessing import Pool
from pathlib import Path

import numpy as np

from .png import write_png
from .rom import Rom

# archive sections by build: every ECTS section is one later
KINDS = {"characters": 1, "props": 3, "levels": 4, "objects": 9}
VOICE = 17                                  # per-character settings (eye textures)

LIGHT, TEXGEN, CULL_FRONT, CULL_BACK = 0x20000, 0x40000, 0x200, 0x400
# blend halves of the state lists the game keeps in segment 8 (16 bytes each, 4 per group of 0x40)
SEG8_HI = (0x182C3F, 0x18AC3F, 0x18EC3F, 0x192C3F, 0x19AC3F, 0x19EC3F)
SEG8_LO = (0x04D12078, 0x04D13078, 0x04D12D58, 0x04D12278)


class ModelError(ValueError):
    pass


def section_of(rom, kind_or_index):
    n = KINDS.get(kind_or_index, kind_or_index)
    return n + (rom.build == "ects")


def chunks(data, base=0):
    """The (offset, size) list that starts every container; bit 31 of a size ends it."""
    out = []
    while True:
        if base + 8 > len(data):
            raise ModelError("unterminated chunk list")
        o, s = struct.unpack_from(">2I", data, base)
        base += 8
        out.append((o, s & 0x7FFFFFFF))
        if s >> 31:
            return out


# -- texture memory ---------------------------------------------------------
class Tmem:
    """Decodes a tile from the list of loads that are live in texture memory."""

    def __init__(self, rom):
        self.rom, self.raw, self.images = rom, {}, {}

    def data(self, index):
        if index not in self.raw:
            ok = 0 <= index < self.rom.info["textures"]
            self.raw[index] = (self.rom.texture(index) if ok else None) or b""
        return self.raw[index]

    def _load(self, mem, pal, load):
        kind, index, off, siz, dst, n, dxt, line = load
        d = self.data(index)
        if kind == "tlut":
            start = max(0, len(d) - 2 * n) if off is None else off
            p = np.frombuffer(d[start:start + 2 * n], ">u2")
            pal[dst:dst + len(p)] = p[:256 - dst]
            return
        src = np.frombuffer(d[off or 0:(off or 0) + n], np.uint8)
        if kind == "tile":
            src = src[:len(src) // dxt * dxt].reshape(-1, dxt)
            rows = np.zeros((len(src), max(line * 8 * (2 if siz == 3 else 1), dxt)), np.uint8)
            rows[:, :dxt] = src
            odd = rows[1::2]
            odd = odd[:, :odd.shape[1] // 8 * 8].reshape(len(odd), -1, 2, 4)[:, :, ::-1]
            rows[1::2, :odd.size // max(1, len(odd))] = odd.reshape(len(odd), -1)
            src = rows.reshape(-1)
        elif dxt:
            w = src[:len(src) // 8 * 8].reshape(-1, 2, 4).copy()
            odd = (np.arange(len(w)) * dxt >> 11) & 1 == 1
            w[odd] = w[odd][:, ::-1]
            src = w.reshape(-1)
        if siz == 3:                                    # 32-bit texels are split over both halves
            q = src[:len(src) // 4 * 4].reshape(-1, 2, 2)
            for half in (0, 1):
                b = q[:, half].reshape(-1)[:2048 - dst * 8]
                mem[dst * 8 + 2048 * half:][:len(b)] = b
        else:
            b = src[:4096 - dst * 8]
            mem[dst * 8:dst * 8 + len(b)] = b

    def image(self, loads, tile, tlut):
        """(RGBA uint8 array, mirrored/clamped sizes baked in) for a tile, or None."""
        fmt, siz, line, addr, palno, cms, masks, cmt, maskt, uls, ult, lrs, lrt = tile
        key = (loads, tile, tlut)
        if key in self.images:
            return self.images[key]
        if loads[-1][1] < 0 or not any(x[0] != "tlut" for x in loads):
            self.images[key] = None                     # chosen at run time: draw untextured
            return None
        _, index, _, size, _, n, _, _ = loads[-1] if loads[-1][0] != "tlut" else loads[-2]
        if size == 2 and siz == 2 and n > len(self.data(index)) == n // 2 + 0x200:
            # the list predates the texture's conversion from 16-bit to 8-bit with a palette
            loads = (("block", index, 0, 2, 0, n // 2, 0, 0), ("tlut", index, None, 2, 0, 256, 0, 0))
            siz, line, addr, tlut = 1, line // 2, 0, 2
        mem, pal = np.zeros(4096, np.uint8), np.zeros(256, np.uint16)
        for load in loads:
            self._load(mem, pal, load)
        w, s = span(cms, masks, uls, lrs)
        h, t = span(cmt, maskt, ult, lrt)
        s, t = s[None, :], t[:, None]
        base, odd = addr * 8 + t * line * 8, (t & 1) * 4
        if siz == 0:
            v = mem[((base + (s >> 1)) ^ odd) & 0xFFF]
            v = np.where(s & 1, v & 15, v >> 4)
        elif siz == 1:
            v = mem[((base + s) ^ odd) & 0xFFF]
        else:
            m16 = mem.view(">u2")
            a = ((base >> 1) + s) ^ (odd >> 1)
            v = m16[a & 0x7FF].astype(np.uint32)
            if siz == 3:
                v = m16[a & 0x3FF].astype(np.uint32) << 16 | m16[(a & 0x3FF) + 0x400]
        img = colour(v.astype(np.uint32), fmt, siz, palno, pal, tlut)
        self.images[key] = img
        return img


def span(cm, mask, lo, hi):
    """Texel coordinates covered by one export period along an axis."""
    size = 1 << mask if mask else 0
    tile = max(1, (hi >> 2) - (lo >> 2) + 1)
    if cm & 2 or not mask:
        n = min(tile, 512)
    else:
        n = size * (2 if cm & 1 else 1)
    x = np.arange(n)
    if mask:
        q = x & (size - 1)
        x = np.where((x >> mask) & 1, size - 1 - q, q) if cm & 1 else q
    return n, x


def colour(v, fmt, siz, palno, pal, tlut):
    out = np.zeros(v.shape + (4,), np.uint8)
    if tlut and siz < 2:
        v = pal[(palno << 4 | v) & 255 if siz == 0 else v].astype(np.uint32)
        fmt, siz = (3 if tlut == 3 else 0), 2
    if siz == 3:
        for i in range(4):
            out[..., i] = v >> (24 - 8 * i)
    elif fmt == 0 and siz == 2:
        for i, sh in enumerate((11, 6, 1)):
            c = v >> sh & 31
            out[..., i] = c << 3 | c >> 2
        out[..., 3] = (v & 1) * 255
    elif fmt == 3:                                      # IA
        if siz == 2:
            i, a = v >> 8, v & 255
        elif siz == 1:
            i, a = (v >> 4) * 17, (v & 15) * 17
        else:
            i, a = (v >> 1) * 255 // 7, (v & 1) * 255
        out[..., :3], out[..., 3] = i[..., None], a
    else:                                               # I, or CI without a palette
        i = v * 17 if siz == 0 else v if siz == 1 else v >> 8
        out[...] = i[..., None]
    return out


# -- display lists ----------------------------------------------------------
class Mesh:
    def __init__(self):
        self.verts, self.groups = [], {}                # groups: material -> [(a, b, c)]
        self.notes = set()

    @property
    def tris(self):
        return sum(len(t) for t in self.groups.values())

    def arrays(self):
        """pos(3) uv(2) rgba(4) normal(3) as one float array."""
        return np.array(self.verts, np.float64).reshape(-1, 12)


class Interp:
    """Runs a display list and collects triangles by material.

    Vertex sets keep the raw s,t; a material is a hashable tuple:
    (tile0, tile1, combine, mode hi, mode lo, prim, env, geometry flags, texture scale)
    where a tile is (loads, tile parameters, shift s, shift t) or None."""

    def __init__(self, data, vtx, mesh, matrices=None, dynamic=None):
        self.d, self.vtx, self.mesh = data, vtx, mesh
        self.mtx, self.dynamic = matrices, dynamic or {}
        self.geom, self.normals = LIGHT | CULL_BACK, None
        self.m = np.eye(4) if matrices is None else matrices[0]
        self.buf = [None] * 64
        self.loads, self.tiles = (), {}
        self.timg = (0, 0, 0, None)
        self.comb, self.hi, self.lo = (0x121824, 0xFF33FFFF), 0x18AC3F, SEG8_LO[0]
        self.prim, self.env, self.scale = (0,) * 4, (0, 0, 0, 255), (0, 1.0, 1.0, False)
        self.key = None

    def run(self, off, depth=0):
        d, n = self.d, 0
        while True:
            if off < 0 or off + 8 > len(d):
                raise ModelError(f"display list runs off the end at {off:#x}")
            a, w = struct.unpack_from(">2I", d, off)
            off += 8
            op = a >> 24
            if op == 0xDF:
                return
            if op == 0xDE:
                if w >> 24 == 8:
                    g, e = (w & 0xFFFFFF) >> 6, w >> 4 & 3
                    if g >= len(SEG8_HI):
                        raise ModelError(f"unknown state list {w:#x}")
                    self.hi, self.lo, self.key = SEG8_HI[g], SEG8_LO[e], None
                elif w >> 24 == 0 and depth < 8:
                    self.run(w, depth + 1)
                    if a >> 16 & 1:
                        return
                else:
                    raise ModelError(f"display list call to {w:#x}")
            elif op == 1:
                self.load_vertices(a >> 12 & 255, (a & 255) >> 1, w)
            elif 0x10 <= op < 0x20:                     # four triangles, 5-bit indices
                self.tri(a >> 23 & 31, a >> 18 & 31, a >> 13 & 28 | w >> 30)
                self.tri(a >> 10 & 31, a >> 5 & 31, a & 31)
                self.tri(w >> 25 & 31, w >> 20 & 31, w >> 15 & 31)
                self.tri(w >> 10 & 31, w >> 5 & 31, w & 31)
            elif op == 5:
                self.tri((a >> 16 & 255) >> 1, (a >> 8 & 255) >> 1, (a & 255) >> 1)
            elif op in (6, 7):
                for q in (a, w):
                    self.tri((q >> 16 & 255) >> 1, (q >> 8 & 255) >> 1, (q & 255) >> 1)
            else:
                self.state(op, a, w)

    def state(self, op, a, w):
        self.key = None
        if op == 0xDA:
            seg, o = w >> 24, w & 0xFFFFFF
            if self.mtx is not None and seg == 3:
                if o >> 6 >= len(self.mtx):
                    raise ModelError(f"matrix {o >> 6} of {len(self.mtx)}")
                self.m = self.mtx[o >> 6]
        elif op == 0xDC:
            if a & 255 == 0x0E:                         # normals: x, y pairs; z is in the vertex
                self.normals = w if w < 0x1000000 else None
        elif op == 0xD9:
            self.geom = self.geom & (a & 0xFFFFFF) | w
        elif op == 0xD7:
            self.scale = (a >> 8 & 7, (w >> 16) / 65536, (w & 0xFFFF) / 65536, bool(a >> 1 & 127))
        elif op == 0xFD:
            self.timg = (a >> 21 & 7, a >> 19 & 3, (a & 0xFFF) + 1, w)
        elif op == 0xF5:
            i = w >> 24 & 7
            old = self.tiles.get(i, (0,) * 17)
            self.tiles[i] = (a >> 21 & 7, a >> 19 & 3, a >> 9 & 0x1FF, a & 0x1FF, w >> 20 & 15,
                             w >> 8 & 3, w >> 4 & 15, w >> 18 & 3, w >> 14 & 15) + old[9:13] + (w & 15, w >> 10 & 15)
        elif op == 0xF2:
            i = w >> 24 & 7
            t = self.tiles.get(i, (0,) * 15)
            self.tiles[i] = t[:9] + (a >> 12 & 0xFFF, a & 0xFFF, w >> 12 & 0xFFF, w & 0xFFF) + t[13:]
        elif op in (0xF3, 0xF4, 0xF0):
            self.load(op, a, w)
        elif op == 0xFC:
            self.comb = (a & 0xFFFFFF, w)
        elif op == 0xEF:
            self.hi, self.lo = a & 0xFFFFFF, w
        elif op in (0xE2, 0xE3):
            n = (a & 255) + 1
            sh = 32 - (a >> 8 & 255) - n
            mask = ((1 << n) - 1) << sh
            if op == 0xE3:
                self.hi = self.hi & ~mask | w & mask
            else:
                self.lo = self.lo & ~mask | w & mask
        elif op == 0xFA:
            self.prim = tuple(w.to_bytes(4, "big"))
        elif op == 0xFB:
            self.env = tuple(w.to_bytes(4, "big"))
        elif op not in (0xE6, 0xE7, 0xE8, 0xF8, 0xF9, 0xDB, 0x00):
            self.mesh.notes.add(f"ignored opcode {op:02X}")

    def load(self, op, a, w):
        fmt, siz, width, ref = self.timg
        if ref is None:
            raise ModelError("texture load before an image is set")
        tile = self.tiles.get(w >> 24 & 7, (0,) * 15)
        off = 0
        if 0 < ref >> 24 < 16:                          # segment 6/7/A/B: textures chosen at run time
            index, off = self.dynamic.get(ref >> 24, -1), ref & 0xFFFFFF
            if index < 0:
                self.mesh.notes.add(f"run-time texture segment {ref >> 24:X}")
        else:
            index = ref & 0xFFFF
            if ref >> 16:
                off = None                              # palette stored at the end of the texture
        dst = tile[3]
        if op == 0xF0:
            n = (w >> 14 & 0x3FF) + 1
            dst = max(0, dst - 0x100)
            load = ("tlut", index, off, 2, dst, n, 0, 0)
        elif op == 0xF3:
            n = ((w >> 12 & 0xFFF) + 1 << siz) >> 1
            load = ("block", index, off, siz, dst, n, w & 0xFFF, 0)
        else:
            row = width << siz >> 1
            rows = ((w & 0xFFF) - (a & 0xFFF) >> 2) + 1
            load = ("tile", index, off, siz, dst, row * rows, row, tile[2])
        same = [x for x in self.loads if (x[0] == "tlut") != (op == 0xF0) or x[4] != dst]
        self.loads = tuple(same[-7:]) + (load,)

    def load_vertices(self, n, end, w):
        o = (w & 0xFFFFFF) + (self.vtx if w >> 24 == 1 else 0)
        if o + 16 * n > len(self.d) or end - n < 0 or end > 64:
            raise ModelError(f"vertex load outside the model ({w:#x})")
        m = self.m
        for i in range(n):
            x, y, z, _, nz, s, t, r, g, b, al = struct.unpack_from(">3hBb2h4B", self.d, o + 16 * i)
            nx = ny = 0
            k = None if self.normals is None else self.normals + 2 * (end - n + i)
            if k is not None and k + 2 <= len(self.d):
                nx, ny = struct.unpack_from(">2b", self.d, k)
            else:
                nz = 0
            p = m @ (x, y, z, 1)
            q = m[:3, :3] @ (nx, ny, nz)
            self.mesh.verts.append((*p[:3], s, t, r, g, b, al, *q))
            self.buf[end - n + i] = len(self.mesh.verts) - 1

    def tri(self, a, b, c):
        if a == b or b == c or a == c:
            return
        t = self.buf[a], self.buf[b], self.buf[c]
        if None in t:
            raise ModelError("triangle uses a vertex slot that was never loaded")
        if self.key is None:
            self.key = self.material()
            self.mesh.groups.setdefault(self.key, [])
        self.mesh.groups[self.key].append(t)

    def material(self):
        first, ss, st, on = self.scale
        tiles = [None, None]
        if on:
            for i in (0, 1):
                t = self.tiles.get(first + i & 7)
                if t and self.loads:
                    tiles[i] = (self.loads, t[:13], t[13], t[14])
        used = combine_inputs(self.comb, self.hi)
        tiles = [t if u else None for t, u in zip(tiles, used)]
        return (*tiles, self.comb, self.hi, self.lo, self.prim, self.env,
                self.geom & (LIGHT | TEXGEN | CULL_FRONT | CULL_BACK), (ss, st))


# -- colour combiner --------------------------------------------------------
def combine_fields(comb):
    a, w = comb
    return (((a >> 20 & 15, w >> 28 & 15, a >> 15 & 31, w >> 15 & 7),
             (a >> 12 & 7, w >> 12 & 7, a >> 9 & 7, w >> 9 & 7)),
            ((a >> 5 & 15, w >> 24 & 15, a & 31, w >> 6 & 7),
             (w >> 21 & 7, w >> 3 & 7, w >> 18 & 7, w & 7)))


def two_cycle(hi):
    return hi >> 20 & 3 == 1


def combine_inputs(comb, hi):
    """Which of texels 0 and 1 the combiner reads."""
    used = [False, False]
    cycles = combine_fields(comb)
    for n, (c, al) in enumerate(cycles if two_cycle(hi) else cycles[1:]):
        flip = n                                        # texels swap in the second cycle
        reads = [v - 1 for v in c[:2] + c[3:] if v in (1, 2)] + [v - 8 for v in c[2:3] if v in (8, 9)] \
            + [v - 1 for v in c[2:3] if v in (1, 2)] + [v - 1 for v in al if v in (1, 2)]
        for r in reads:
            used[r ^ flip] = True
    return used


def combine(mat, t0, t1, shade):
    """Evaluate the colour combiner on (n, 4) float arrays; returns (n, 4)."""
    comb, hi, prim, env = mat[2], mat[3], mat[5], mat[6]
    n = len(shade)
    one, zero = np.ones((n, 4)), np.zeros((n, 4))
    prim, env = (np.broadcast_to(np.array(c) / 255, (n, 4)) for c in (prim, env))
    t0 = one if t0 is None else t0
    t1 = t0 if t1 is None else t1
    cur = zero
    cycles = combine_fields(comb)
    for i, (c, al) in enumerate(cycles if two_cycle(hi) else cycles[1:]):
        x, y = (t1, t0) if i else (t0, t1)
        src = [cur, x, y, prim, shade, env]
        rgb = [s[:, :3] for s in src]
        alp = [s[:, 3:] for s in src]
        z3, o3, z1, o1 = zero[:, :3], one[:, :3], zero[:, 3:], one[:, 3:]
        a = (rgb + [o3, z3 + .5])[c[0]] if c[0] < 8 else z3
        b = (rgb + [z3, z3])[c[1]] if c[1] < 8 else z3
        m = (rgb + [o3] + alp + [z1, z1, o1])[c[2]] if c[2] < 16 else z3
        d = (rgb + [o3, z3])[c[3]]
        abd = alp + [o1, z1]
        mul = [z1] + alp[1:] + [z1, z1]
        cur = np.clip(np.hstack([(a - b) * m + d, (abd[al[0]] - abd[al[1]]) * mul[al[2]] + abd[al[3]]]), 0, 1)
    return cur


# -- texture coordinates ----------------------------------------------------
def tile_uv(tile, scale, st, normals=None):
    """Texel coordinates in a baked tile image; normals switch on sphere mapping."""
    if normals is not None:
        st = (np.clip(normals[:, :2], -1, 1) * .5 + .5) * np.array(scale) * 1024
    else:
        st = st * np.array(scale) / 32
    out = np.empty_like(st)
    for i, (shift, lo) in enumerate(((tile[2], tile[1][9]), (tile[3], tile[1][10]))):
        out[:, i] = st[:, i] * (2.0 ** -shift if shift < 11 else 2.0 ** (16 - shift)) - lo / 4
    return out


def shade(mat, colours, normals, light=(0.35, 0.55, 0.75)):
    """Vertex colour, lit by one white directional light when the list enables lighting."""
    if not mat[7] & LIGHT:
        return colours
    n = np.linalg.norm(normals, axis=1, keepdims=True)
    k = np.clip(normals / np.maximum(n, 1e-9) @ (np.array(light) / np.linalg.norm(light)), 0, 1)
    k = np.where(n[:, 0] < 1, 1, .5 + .6 * k)[:, None]
    return np.hstack([np.clip(colours[:, :3] * k, 0, 1), colours[:, 3:]])


def is_cutout(mat):
    return not is_translucent(mat) and bool(mat[4] & 0x1003)


def is_translucent(mat):
    return bool(mat[4] & 0x4000)


def tlut_mode(mat):
    return mat[3] >> 14 & 3


# -- containers -------------------------------------------------------------
class Model:
    def __init__(self, name, mesh, **info):
        self.name, self.mesh, self.info = name, mesh, info


def skeleton(data, off, size):
    """[(parent, index, (x, y, z))]; positions are relative to the parent bone."""
    out = []
    for i in range(size // 16):
        parent, index, x, y, z = struct.unpack_from(">2B2x3f", data, off + 16 * i)
        out.append((-1 if parent == 255 else parent, index, (x, y, z)))
    return out


def bone_matrices(bones):
    m = [np.eye(4) for _ in range(max([b[1] for b in bones], default=0) + 1)]
    for parent, index, pos in bones:
        t = np.eye(4)
        t[:3, 3] = pos
        m[index] = (m[parent] if parent >= 0 else np.eye(4)) @ t
    return m


def pointers(data, off, size):
    return struct.unpack_from(f">{size // 4}I", data, off)


def run_time_textures(rom, index, data, first, records):
    """Texture for segments 6, 7 (eyes or eyelids), A and B (pupils and other swapped images).

    The per-character settings name the texture record each starts with. Where that record does not
    fit the palette offset the lists use, take the first fitting record no list names directly."""
    try:
        d = rom_leaf(rom, VOICE, index)
        o, s = chunks(d)[0]
        start = {6: d[o + 8], 7: d[o + 11], 10: d[o + 0x3B], 11: d[o + 0x3C]}
    except (KeyError, IndexError, ModelError):
        start = {}
    palette, named = {}, set()
    for i in range(first, len(data) - 7, 8):
        if data[i] == 0xFD:
            w = struct.unpack_from(">I", data, i + 4)[0]
            if 0 < w >> 24 < 16:
                palette[w >> 24] = max(palette.get(w >> 24, 0), w & 0xFFFFFF)
            else:
                named.add(w & 0xFFFF)
    out, sizes, tables = {}, rom.__dict__.setdefault("_model_sizes", {}), [r[0] for r in records]

    def fits(t, seg):
        if t not in sizes:
            sizes[t] = len(rom.texture(t) or b"")
        return not palette[seg] or sizes[t] - palette[seg] in (0x20, 0x200)

    for seg in palette:
        pick = [tables[start[seg]]] if start.get(seg, 999) < len(tables) else []
        pick += [t for t in tables if t not in named]
        out[seg] = next((t for t in pick if fits(t, seg)), -1)
    return out


def rom_leaf(rom, section, index):
    cache = rom.__dict__.setdefault("_model_leaves", {})
    n = section_of(rom, section)
    if n not in cache:
        cache[n] = {p[1]: d for p, _, _, _, d in rom.walk(n)}
    return cache[n][index]


def parse_character(rom, index, data):
    c = chunks(data)
    if len(c) != 7:
        raise ModelError(f"{len(c)} chunks, expected 7")
    (_, _), (lists, nl), (bo, bs), (to, ts) = c[:4]
    bones = skeleton(data, bo, bs)
    mats = bone_matrices(bones) or [np.eye(4)]
    records = [struct.unpack_from(">2I2H", data, to + 12 * i) for i in range(ts // 12)]
    starts = pointers(data, lists, nl)
    dyn = run_time_textures(rom, index, data, min(starts, default=len(data)), records)
    mesh = Mesh()
    for p in starts:
        Interp(data, 0, mesh, mats, dyn).run(p)
    return [Model(f"{index:03d}", mesh, bones=bones, textures=[r[0] for r in records], lists=nl // 4)]


def borrow_list(rom, index, n, size):
    """List n of the nearest earlier object with as many vertices: (offset, data, [its index])."""
    for i in range(index - 1, max(-1, index - 16), -1):
        try:
            d = rom_leaf(rom, "objects", i)
            c = chunks(d)
        except (KeyError, ModelError):
            continue
        if len(c) == 4 and c[0][1] == size and c[n][1]:
            return 0, d[c[n][0]:c[n][0] + c[n][1]], [i]
    raise ModelError("no display list")


def parse_object(rom, index, data):
    c = chunks(data)
    mesh = Mesh()
    if any(o + s > len(data) for o, s in c if s):
        raise NotAModel("point data")
    if len(c) == 5:
        Interp(data, 0x28, mesh).run(c[0][0])
        return [Model(f"{index:03d}", mesh)]
    if len(c) == 3:
        bones = skeleton(data, *c[1])
        for p in pointers(data, *c[0]):
            Interp(data, 0x18, mesh, bone_matrices(bones) if bones else None).run(p)
        return [Model(f"{index:03d}", mesh, bones=bones, lists=c[0][1] // 4)]
    if len(c) == 4:
        starts, at = [o if s else None for o, s in c[2:]], [index]
        for n in (2, 3):
            if not c[n][1] and c[1][1]:                 # animated pairs: a variant without its own lists
                o, extra, at[1:] = borrow_list(rom, index, n, c[0][1])
                starts[n - 2], data = len(data) + o, data + extra
        it = Interp(data, c[0][0], mesh)
        for o in starts:
            if o is not None:
                it.run(o)
        if at[1:]:
            mesh.notes.add(f"display list borrowed from object {at[1]}")
        return [Model(f"{index:03d}", mesh)]
    raise ModelError(f"unknown object layout with {len(c)} chunks")


class NotAModel(ModelError):
    pass


def parse_level(rom, index, data):
    mesh = Mesh()
    for n, (o, s) in enumerate(chunks(data)):
        if not s:
            continue
        room = data[o:o + s]
        c = chunks(room)
        if c[0][1]:
            Interp(room, 8 * len(c), mesh).run(c[0][0])
    return [Model(f"{index:03d}", mesh)]


PARSERS = {"characters": parse_character, "props": parse_object, "objects": parse_object, "levels": parse_level}


def leaves(rom, kind):
    rom_n = section_of(rom, kind)
    return [(p[1], d) for p, _, _, _, d in rom.walk(rom_n)]


# -- export -----------------------------------------------------------------
def bake(tmem, mat):
    """Flat colour or texture for viewers without a combiner: (tile number or None, float RGBA array)."""
    tiles = [None if t is None else tmem.image(t[0], t[1], tlut_mode(mat)) for t in mat[:2]]
    white = np.ones((1, 4))
    probe = [np.array([[v, 1 - v, v / 2, v]]) for v in (.2, .7)]
    needs = [tiles[i] is not None and not np.allclose(
        *(combine(mat, *((p, white) if i == 0 else (white, p)), white) for p in probe)) for i in (0, 1)]
    if not any(needs):
        return None, combine(mat, None if tiles[0] is None else white, None, white)[None]
    n = 0 if needs[0] else 1
    img = tiles[n]
    flat = img.reshape(-1, 4) / 255
    one = np.ones_like(flat)
    out = combine(mat, *((flat, one) if n == 0 else (one, flat)), one)
    return n, out.reshape(img.shape)


def lines(fmt, rows, ids):
    """Number distinct rows from 1; returns (text lines, index per input row)."""
    seen, out, num = ids, [], []
    for r in rows:
        r = fmt % tuple(r)
        if r not in seen:
            seen[r] = len(seen) + 1
            out.append(r)
        num.append(seen[r])
    return out, num


def export_obj(model, tmem, folder, textures):
    """Write NAME.obj and NAME.mtl; textures are shared and named after the ROM's texture index."""
    folder.mkdir(parents=True, exist_ok=True)
    textures.mkdir(parents=True, exist_ok=True)
    v = model.mesh.arrays()
    obj = [f"mtllib {model.name}.mtl"]
    mtl, ids, names = [], ({}, {}, {}), {}
    for mat, tris in model.mesh.groups.items():
        tris = np.array(tris)
        used, inv = np.unique(tris, return_inverse=True)
        inv = inv.reshape(tris.shape)
        q = v[used]
        n, img = bake(tmem, mat)
        rgba = (img.clip(0, 1) * 255 + .5).astype(np.uint8)
        if n is None:
            look = "Kd %.3f %.3f %.3f\nd %.3f" % tuple(img[0, 0])
            uv = np.zeros((len(q), 2))
        else:
            tile = mat[n]
            rgba = rgba[::-1]                           # stored bottom row first
            if not (is_cutout(mat) or is_translucent(mat)):
                rgba = np.dstack([rgba[..., :3], np.full(rgba.shape[:2], 255, np.uint8)])
            body = rgba.tobytes()
            index = [x[1] for x in tile[0] if x[0] != "tlut"][-1]
            name = f"{index:04d}-{zlib.crc32(body):08x}.png"
            if not (textures / name).exists():
                write_png(textures / name, rgba.shape[1], rgba.shape[0], body)
            clamp = "-clamp on " if tile[1][5] & 2 and tile[1][7] & 2 else ""
            path = f"../../textures/{name}"
            look = f"Kd 1 1 1\nmap_Kd {clamp}{path}"
            if is_cutout(mat) or is_translucent(mat):
                look += f"\nmap_d {clamp}{path}"
            uv = tile_uv(tile, mat[8], q[:, 3:5], q[:, 9:12] / 127 if mat[7] & TEXGEN else None)
            uv = (uv + .5) / (rgba.shape[1], rgba.shape[0])
        if look not in names:
            names[look] = f"m{len(names):02d}"
            mtl += [f"newmtl {names[look]}", "Ka 0 0 0", "Ks 0 0 0", look, ""]
        t, vi = lines("v %.3f %.3f %.3f %.3f %.3f %.3f", np.hstack([q[:, :3], q[:, 5:8] / 255]), ids[0])
        obj += t
        t, ti = lines("vt %.5f %.5f", uv, ids[1])
        obj += t
        lit = bool(mat[7] & LIGHT) and np.abs(q[:, 9:12]).max() > 0
        t, ni = lines("vn %.3f %.3f %.3f", q[:, 9:12] / 127, ids[2]) if lit else ([], None)
        obj += t + [f"usemtl {names[look]}"]
        corner = [f"{a}/{b}/{ni[i]}" if lit else f"{a}/{b}" for i, (a, b) in enumerate(zip(vi, ti))]
        obj += ["f " + " ".join(corner[k] for k in f) for f in inv]
    (folder / f"{model.name}.obj").write_text("\n".join(obj) + "\n")
    (folder / f"{model.name}.mtl").write_text("\n".join(mtl) + "\n")


# -- batch ------------------------------------------------------------------
_worker = {}


def _start(rom, out, job):
    _worker.update(rom=rom, out=out, job=job, tmem=Tmem(rom))


def _run(task):
    kind, index = task
    rom = _worker["rom"]
    try:
        data = rom_leaf(rom, kind, index)
        row = []
        for m in PARSERS[kind](rom, index, data):
            folder = Path(_worker["out"]) / "models" / kind / m.name
            state = "ok" if m.mesh.tris else "empty"
            if m.mesh.tris:
                state = _worker["job"](m, _worker["tmem"], folder) or "ok"
            row.append((state, {"triangles": m.mesh.tris, **m.info, "notes": sorted(m.mesh.notes)}))
        return kind, index, row, None
    except NotAModel:
        return kind, index, [("not_models", None)], None
    except Exception as e:                              # one bad item must not stop the batch
        return kind, index, [("failed", None)], f"{type(e).__name__}: {e}"


def batch(rom, out, job, kinds=None, jobs=None):
    """Run job(model, tmem, folder) over every model; returns (counts by kind, index, errors)."""
    tasks = []
    for kind in kinds or KINDS:
        tasks += [(kind, i) for i, _ in leaves(rom, kind)]
        rom_leaf(rom, kind, tasks[-1][1])               # fill the cache before the workers copy it
    rom_leaf(rom, VOICE, 0)
    counts, index, errors = {}, {}, []
    with Pool(jobs, _start, (rom, str(out), job)) as pool:
        for kind, i, row, err in pool.imap(_run, tasks, 4):
            c = counts.setdefault(kind, {"ok": 0, "empty": 0, "not_models": 0, "failed": 0})
            for state, info in row:
                c[state] = c.get(state, 0) + 1
                if info:
                    index.setdefault(kind, {})[f"{i:03d}"] = info
            if err:
                errors.append(f"{kind} {i}: {err}")
    return counts, index, errors


def _export(model, tmem, folder):
    export_obj(model, tmem, folder, folder.parent.parent / "textures")


def extract(rom, out, kinds=None):
    """OBJ+MTL for every model under out/models/<kind>/<id>/, plus models/index.json."""
    counts, index, errors = batch(rom, out, _export, kinds)
    folder = Path(out) / "models"
    folder.mkdir(parents=True, exist_ok=True)
    (folder / "index.json").write_text(json.dumps(index, indent=1) + "\n")
    return {**counts, "failed": sum(c["failed"] for c in counts.values()), "errors": errors}


if __name__ == "__main__":
    print(json.dumps(extract(Rom(sys.argv[1]), Path(sys.argv[2]), sys.argv[3:] or None), indent=1))
