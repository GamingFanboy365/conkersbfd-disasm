#!/usr/bin/env python3
"""Compares memory of the port with memory of the original game, saved when the same graphics task starts.

    compare.py [-v] <directory>

The directory holds ref_<frame>.bin (4 MB of memory and the 64-byte task, from emu/rsp.c) and task_<frame>.bin (4 MB and the address of
the task, from the test host). The heap is not laid out in exactly the same way, so pointers count as equal when both point into memory.

fill/ and fill2/, if there, hold the same frames of the port with two FILL patterns: bytes that differ between the runs hold (or were
computed from) memory that the game never initialised. They are garbage in the original too and count as equal.

Per frame: display lists command by command, with their matrices, vertices, lights and textures; both random seeds; the records of all
characters, objects, cameras, attached props, effects and lights. For numbers the largest difference is shown. DIFFERS marks everything
above the limits below. -v lists the single places."""
import glob, os, struct, sys

TEXTURE_BYTES = 8          # only the start: the size is not known here and small textures are followed by heap headers
SEEDS = (0x800885B0, 8), (0x80091970, 4)
LIMITS = {'matrices': 0.01, 'vertices': 1, 'lights': 1}     # game units, vertex units (also colour steps), colour or direction steps
FLOAT_LIMIT = 0.01         # in records; relative for numbers above 1
# Known harmless, each traced to its source:
#   ambient light (the last one)  its direction is garbage from the stack in lights_apply (0x1515D914); the microcode does not read it
#   first word of effects         byte 2 and 3 are never set by effect_alloc: covered by FILL
#   shadows missing on the N64    inflate's work memory covers the list of drawn triangles; the test host imitates that (host.c)

def pointer(v): return 0x80003000 <= v < 0x80400000 or 0xA0003000 <= v < 0xA0400000

class Memory:
    def __init__(self, path, ref):
        d = open(path, 'rb').read()
        self.ram = d[:0x400000]
        at = 0 if ref else self.word(0, d[0x400000:]) & 0x3FFFFF
        self.list = struct.unpack_from('>16I', d[0x400000:] if ref else self.ram, at)[12]
        self.segment = [0] * 16
    def word(self, a, d=None): return struct.unpack_from('>I', self.ram if d is None else d, a & 0x3FFFFF)[0]
    def address(self, a): return (self.segment[a >> 24 & 15] + (a & 0xFFFFFF)) & 0x3FFFFF
    def block_size(self, a): return (self.word(a - 4) & 0xFFFFFF) - 12          # of a heap block; its header is 12 bytes

def matrix(d): return [a + b / 65536 for a, b in zip(struct.unpack('>16h', d[:32]), struct.unpack('>16H', d[32:]))]
def vertices(d): return [v for i in range(0, len(d), 16) for v in struct.unpack('>6h', d[i:i + 12]) + tuple(d[i + 12:i + 16])]
NUMBERS = {'matrices': matrix, 'vertices': vertices, 'lights': lambda d: d[:3] + d[4:7] + bytes((v + 128) & 255 for v in d[8:])}

def known(x, y, more):
    """x with the bytes of y where the runs differ: those are not initialised"""
    return bytes(t if any(m[i] != t for m in more) else s for i, (s, t) in enumerate(zip(x, y)))

class Result:
    def __init__(self, f): self.f = f; self.garbage = 0; self.commands = 0; self.same = {}; self.bad = []; self.largest = {}; self.over = {}
    def data(self, a, b, p, q, size, what):
        n = self.same.setdefault(what, [0, 0]); n[0] += 1
        x, y = a.ram[p:p + size], b.ram[q:q + size]
        if x == y: return
        if self.f:
            x = known(x, y, [m.ram[q:q + size] for m in self.f])
            if x == y: self.garbage += 1; return
        n[1] += 1
        far = None
        if what in NUMBERS:
            u, v = NUMBERS[what](x), NUMBERS[what](y)
            far, at = max((abs(s - t), i) for i, (s, t) in enumerate(zip(u, v)))
            self.largest[what] = max(self.largest.get(what, 0), far)
        if far is None or far > LIMITS[what]:
            self.over[what] = self.over.get(what, 0) + 1
            text = f'number {at}: {u[at]:g} {v[at]:g}' if far is not None else f'{x.hex()} {y.hex()}'
            self.bad.append((what, self.commands, p, q, text))

def lists(a, b, f=None):
    r, stack, ambient = Result(f), [(a.address(a.list), b.address(b.list))], 0
    while stack:
        p, q = stack.pop()
        w0, w1, v0, v1 = a.word(p), a.word(p + 4), b.word(q), b.word(q + 4)
        r.commands += 1
        op = w0 >> 24
        memory = op in (0x01, 0xDA, 0xDB, 0xDC, 0xDE, 0xFD, 0xFE, 0xFF)
        if w0 != v0 or not memory and w1 != v1:
            r.bad.append(('command', r.commands, p, q, f'{w0:08x} {w1:08x}', f'{v0:08x} {v1:08x}'))
            if op != v0 >> 24: r.bad.append(('the lists part ways here',)); break
        if op == 0xDF: continue
        if op != 0xDE or not w0 >> 16 & 1: stack.append((p + 8, q + 8))
        if op == 0xDE: stack.append((a.address(w1), b.address(v1)))
        elif op == 0xDB and (w0 >> 16 & 255) == 6: a.segment[(w0 & 0xFFFF) // 4], b.segment[(v0 & 0xFFFF) // 4] = w1 & 0xFFFFFF, v1 & 0xFFFFFF
        elif op == 0xDB and (w0 >> 16 & 255) == 2: ambient = w1 + 0x60
        elif op == 0xDB and w1 != v1: r.bad.append(('command', r.commands, p, q, f'{w0:08x} {w1:08x}', f'{v0:08x} {v1:08x}'))
        elif op == 0x01: r.data(a, b, a.address(w1), b.address(v1), (w0 >> 12 & 255) * 16, 'vertices')
        elif op == 0xDA: r.data(a, b, a.address(w1), b.address(v1), 64, 'matrices')
        elif op == 0xDC and (w0 & 255) == 10: r.data(a, b, a.address(w1), b.address(v1), 8 if (w0 >> 8 & 255) * 8 == ambient else 11, 'lights')
        elif op == 0xDC: r.data(a, b, a.address(w1), b.address(v1), min(16, ((w0 >> 19 & 31) + 1) * 8), 'other data')
        elif op == 0xFD: r.data(a, b, a.address(w1), b.address(v1), TEXTURE_BYTES, 'textures')
    return r

def chain(m, p, link):
    out = []
    while pointer(p) and len(out) < 2000: out.append(p); p = m.word(p + link)
    return out

def records(m):
    """{kind: [(type, address, size)]}"""
    r = {'characters': [(m.ram[at & 0x3FFFFF], at, 0x32C) for at in range(0x800CC2D0, 0x800CC2D0 + 25 * 0x32C, 0x32C)]}
    p = m.word(0x800DBEF4)
    r['objects'] = [(m.word(p + i * 0xA0 + 0x70) & 0xFFFF, p + i * 0xA0, 0xA0) for i in range(m.word(0x800DBEF0))] if pointer(p) else []
    p = m.word(0x800DBFF0)
    r['cameras'] = [(0, p + i * 0x9A0, 0x9A0) for i in range(min(4, m.block_size(p) // 0x9A0))] if pointer(p) else []
    nodes = chain(m, m.word(0x800C3EE0), 0x54)
    r['props'] = [(m.ram[p & 0x3FFFFF], p, 0x5C) for p in nodes]
    r['prop models'] = [(m.ram[p & 0x3FFFFF], m.word(p + 0x48), 0x3F8) for p in nodes if pointer(m.word(p + 0x48))]
    r['effects'] = [(t, p, m.block_size(p)) for k in (0, 1) for t in range(0x68) for p in chain(m, m.word(0x800DCE50 + k * 0x1A0 + t * 4), 8)]
    r['light records'] = [(0, p, 0x34) for p in chain(m, m.word(0x800DCD78), 0)]
    return r

def number(v):
    f = struct.unpack('>f', struct.pack('>I', v))[0]
    return f if v == 0 or 1e-6 < abs(f) < 1e7 else None

def compare_records(a, b, fill):
    """per kind: records here and there, words that differ, largest small difference; and the words themselves"""
    out, ra, rb = {}, records(a), records(b)
    for kind in ra:
        words, small = [], 0
        for i, ((t, p, n), (t2, q, n2)) in enumerate(zip(ra[kind], rb[kind])):
            if kind == 'effects' and abs(n - n2) < 20: n = n2 = min(n, n2)         # a block can keep a rest too small to split off
            if (t, n) != (t2, n2): words.append((i, t, -1, t << 16 | n, t2 << 16 | n2)); continue
            for o in range(0, n & ~3, 4):
                x, y = a.word(p + o), b.word(q + o)
                if x == y or pointer(x) and pointer(y): continue
                if fill:
                    x = int.from_bytes(known(x.to_bytes(4, 'big'), y.to_bytes(4, 'big'), [m.word(q + o).to_bytes(4, 'big') for m in fill]), 'big')
                    if x == y or pointer(x) and pointer(y): continue
                f, g = number(x), number(y)
                if f is not None and g is not None and abs(f - g) <= FLOAT_LIMIT * max(1, abs(f)): small = max(small, abs(f - g)); continue
                words.append((i, t, o, x, y))
        out[kind] = len(ra[kind]), len(rb[kind]), words, small
    return out

def main():
    verbose, where = '-v' in sys.argv, sys.argv[-1]
    whole = clean = total = 0
    for path in sorted(glob.glob(where + '/ref_*.bin'), key=lambda s: int(s.split('_')[-1][:-4])):
        frame = path.split('_')[-1][:-4]
        ours = f'{where}/task_{frame}.bin'
        if not os.path.exists(ours): print(f'frame {frame}: no task_{frame}.bin'); continue
        a, b = Memory(path, True), Memory(ours, False)
        f = [Memory(p, False) for p in glob.glob(f'{where}/fill*/task_{frame}.bin')]
        r, rec = lists(a, b, f), compare_records(a, b, f)
        seeds = all(a.ram[s & 0x3FFFFF:][:n] == b.ram[s & 0x3FFFFF:][:n] for s, n in SEEDS)
        commands = sum(x[0] == 'command' for x in r.bad)
        text, bad = [f'{r.commands} commands' + (f', {commands} differ' if commands else '')], commands or not seeds
        for k, n in r.same.items():
            if not n[1]: continue
            far = f' by up to {r.largest[k]:.4g}' if k in r.largest else ''
            text.append(f'{n[1]} of {n[0]} {k}{far}' + (f' ({r.over[k]} DIFFER)' if k in r.over else ''))
            bad = bad or k in r.over
        if len(f) > 1:          # what the pattern changes in the lists themselves; anything but a few vertex bytes needs a look
            for m in f: m.segment = [0] * 16
            g = lists(f[0], f[1])
            hit = {k: n[1] for k, n in g.same.items() if n[1]}
            if any(x[0] == 'command' for x in g.bad): hit['commands'] = sum(x[0] == 'command' for x in g.bad)
            if hit: text.append('never set by the game: ' + ', '.join(f'{n} {k}' for k, n in hit.items()))
            bad = bad or any(k != 'vertices' for k in hit)
        if not seeds: text.append('seeds DIFFER')
        for k, (n, n2, words, small) in rec.items():
            if n != n2: text.append(f'{k} DIFFER in number: {n} {n2}')
            if words: text.append(f'{k}: {len(words)} words DIFFER in {len({w[0] for w in words})} of {n}')
            elif small: text.append(f'{k}: by up to {small:.2g}')
            bad = bad or words or n != n2
        total += 1; whole += not commands and not any(len(x) == 1 for x in r.bad); clean += not bad
        print(f'frame {frame}: level {a.word(0x800BE9F0)}/{b.word(0x800BE9F0)}, ' + '; '.join(text))
        if verbose:
            for x in r.bad[:20]: print('   ', *[f'{v:06x}' if isinstance(v, int) and n in (2, 3) else str(v)[:140] for n, v in enumerate(x)])
            for k, (n, n2, words, small) in rec.items():
                for i, t, o, x, y in words[:20]:
                    f = [struct.unpack('>f', struct.pack('>I', v))[0] for v in (x, y)]
                    print(f'    {k} {i} type {t:X} ' + (f'+{o:X}' if o >= 0 else 'type and size') + f': {x:08X} {y:08X}  {f[0]:g} {f[1]:g}')
    print(f'{whole} of {total} frames with the same commands, {clean} of {total} without any difference above the limits')

main()
