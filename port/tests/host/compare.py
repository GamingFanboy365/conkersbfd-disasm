#!/usr/bin/env python3
"""Compares memory of the port with memory of the original game, saved when the same graphics task starts.

    compare.py [-v] <directory>

The directory holds ref_<frame>.bin (4 MB of memory and the 64-byte task, from emu/rsp.c) and task_<frame>.bin (4 MB and the address of
the task, from the test host). The heap is not laid out in exactly the same way, so pointers count as equal when both point into memory.

Per frame: display lists command by command, with their matrices, vertices and lights; both random seeds; all characters."""
import glob, os, struct, sys

TEXTURE_BYTES = 8          # only the start: the size is not known here and small textures are followed by heap headers
SEEDS = 0x800885B0, 0x80091970
CHARACTERS, CHARACTER_COUNT, CHARACTER_SIZE = 0x800CC2D0, 25, 0x32C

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

class Result:
    def __init__(self): self.commands = 0; self.same = {}; self.bad = []
    def data(self, a, b, p, q, size, what):
        n = self.same.setdefault(what, [0, 0]); n[0] += 1
        x, y = a.ram[p:p + size], b.ram[q:q + size]
        if x != y: n[1] += 1; self.bad.append((what, self.commands, p, q, x.hex(), y.hex()))

def lists(a, b):
    r, stack = Result(), [(a.address(a.list), b.address(b.list))]
    while stack:
        p, q = stack.pop()
        w0, w1, v0, v1 = a.word(p), a.word(p + 4), b.word(q), b.word(q + 4)
        r.commands += 1
        op = w0 >> 24
        memory = op in (0x01, 0xDA, 0xDB, 0xDC, 0xDE, 0xFD, 0xFE, 0xFF)
        if w0 != v0 or not memory and w1 != v1:
            n = r.same.setdefault('commands', [0, 0]); n[1] += 1
            r.bad.append(('command', r.commands, p, q, f'{w0:08x} {w1:08x}', f'{v0:08x} {v1:08x}'))
            if op != v0 >> 24: r.bad.append(('the lists part ways here',)); break
        if op == 0xDF: continue
        if op != 0xDE or not w0 >> 16 & 1: stack.append((p + 8, q + 8))
        if op == 0xDE: stack.append((a.address(w1), b.address(v1)))
        elif op == 0xDB and (w0 >> 16 & 255) == 6: a.segment[(w0 & 0xFFFF) // 4], b.segment[(v0 & 0xFFFF) // 4] = w1 & 0xFFFFFF, v1 & 0xFFFFFF
        elif op == 0xDB and w1 != v1: r.bad.append(('command', r.commands, p, q, f'{w0:08x} {w1:08x}', f'{v0:08x} {v1:08x}'))
        elif op == 0x01: r.data(a, b, a.address(w1), b.address(v1), (w0 >> 12 & 255) * 16, 'vertices')
        elif op == 0xDA: r.data(a, b, a.address(w1), b.address(v1), 64, 'matrices')
        elif op == 0xDC and (w0 & 255) == 10: r.data(a, b, a.address(w1), b.address(v1), 12, 'lights')
        elif op == 0xDC: r.data(a, b, a.address(w1), b.address(v1), min(16, ((w0 >> 19 & 31) + 1) * 8), 'other data')
        elif op == 0xFD: r.data(a, b, a.address(w1), b.address(v1), TEXTURE_BYTES, 'textures')
    return r

def characters(a, b):
    out, present = [], 0
    for i in range(CHARACTER_COUNT):
        at = CHARACTERS + i * CHARACTER_SIZE
        if a.word(at) | a.word(at + 4) | a.word(at + 0x14): present += 1
        for o in range(0, CHARACTER_SIZE, 4):
            x, y = a.word(at + o), b.word(at + o)
            if x != y and not (pointer(x) and pointer(y)): out.append((i, o, x, y))
    return present, out

def main():
    verbose, where = '-v' in sys.argv, sys.argv[-1]
    whole = total = 0
    for path in sorted(glob.glob(where + '/ref_*.bin'), key=lambda s: int(s.split('_')[-1][:-4])):
        frame = path.split('_')[-1][:-4]
        ours = f'{where}/task_{frame}.bin'
        if not os.path.exists(ours): print(f'frame {frame}: no task_{frame}.bin'); continue
        a, b = Memory(path, True), Memory(ours, False)
        r = lists(a, b)
        present, chars = characters(a, b)
        seeds = [a.ram[s & 0x3FFFFF:][:8 if s == SEEDS[0] else 4] == b.ram[s & 0x3FFFFF:][:8 if s == SEEDS[0] else 4] for s in SEEDS]
        commands = sum(x[0] in ('command',) for x in r.bad)
        total += 1; whole += not commands and not any(len(x) == 1 for x in r.bad)
        print(f"frame {frame}: level {a.word(0x800BE9F0)}/{b.word(0x800BE9F0)}, {r.commands} commands, {commands} differ" +
              ''.join(f'; {k} {n[1]} of {n[0]}' for k, n in r.same.items() if n[1] and k != 'commands') +
              f"; seeds {'equal' if all(seeds) else 'DIFFER'}; {present} characters, {len(chars)} words differ")
        if verbose:
            for x in r.bad[:20]: print('   ', *[f'{v:06x}' if isinstance(v, int) and n in (2, 3) else str(v)[:140] for n, v in enumerate(x)])
            for i, o, x, y in chars[:20]:
                f = [struct.unpack('>f', struct.pack('>I', v))[0] for v in (x, y)]
                print(f'    character {i} +{o:X}: {x:08X} {y:08X}  {f[0]:g} {f[1]:g}')
    print(f'{whole} of {total} frames with the same commands')

main()
