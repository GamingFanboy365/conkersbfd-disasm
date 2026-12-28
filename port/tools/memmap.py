#!/usr/bin/env python3
"""Memory summary of the linked port from the linker's map file; fails when a limit is passed.  memmap.py conker.map conker.elf"""
import re
import struct
import sys

START, LOAD_END, RAM_END = 0x80400000, 0x81200000, 0x81800000
HEAP_MIN = 4 << 20                          # taken at run time: pictures, texture store, thread stacks
BUDGET = {"game": 10 << 20, "renderer": 4 << 20, "audio": 512 << 10}
PARTS = [("librecomp", "game"), ("/runtime/", "runtime"), ("/gx/", "renderer"), ("/audio/", "audio"), ("/platform/", "platform"),
         ("names.o", "platform")]


def part(path):
    return next((p for k, p in PARTS if k in path), "libraries")


def main(mapfile, elf):
    sizes, pending, started = {}, None, False
    for line in open(mapfile):
        if line.startswith("Linker script and memory map"):
            started = True
        if not started:
            continue
        m = re.match(r"^ (\S+)?\s+0x([0-9a-f]+)\s+0x([0-9a-f]+) (\S.*)$", line)
        if m:
            sec, addr, size, path = m[1] or pending, int(m[2], 16), int(m[3], 16), m[4]
            if sec and START <= addr < RAM_END and size:
                kind = "bss" if re.match(r"\.s?bss|COMMON|\.dynbss|\.dynsbss", sec) else "code" if re.match(r"\.(text|init|fini)", sec) else "data"
                row = sizes.setdefault(part(path), {"code": 0, "data": 0, "bss": 0})
                row[kind] += size
            pending = None
        else:
            m = re.match(r"^ (\.\S+|COMMON)$", line)
            pending = m[1] if m else None
    e = open(elf, "rb").read()
    phoff, n = struct.unpack_from(">I", e, 28)[0], struct.unpack_from(">H", e, 44)[0]
    load = end = 0
    low = RAM_END
    for i in range(n):
        t, off, va, pa, fs, ms = struct.unpack_from(">6I", e, phoff + 32 * i)
        if t == 1 and ms:
            low, end = min(low, va), max(end, va + ms)
            if fs:
                load = max(load, va + fs)
    print(f"{'part':10} {'code':>8} {'data':>8} {'bss':>8} {'total':>8}  KB")
    bad = []
    for p, r in sorted(sizes.items(), key=lambda x: -sum(x[1].values())):
        t = sum(r.values())
        over = t > BUDGET.get(p, RAM_END)
        print(f"{p:10} " + " ".join(f"{v / 1024:8.0f}" for v in (*r.values(), t)) + (f"  over its {BUDGET[p] >> 10} KB" if over else ""))
        if over:
            bad.append(f"{p} is over its budget")
    print(f"loaded {low:#x}-{load:#x} (limit {LOAD_END:#x}), with bss up to {end:#x}, heap {(RAM_END - end) / 1048576:.1f} MB")
    if low < START:
        bad.append(f"something is linked below {START:#x}")
    if load > LOAD_END:
        bad.append(f"loaded sections end above {LOAD_END:#x}")
    if RAM_END - end < HEAP_MIN:
        bad.append(f"less than {HEAP_MIN >> 20} MB left for the heap")
    if bad:
        sys.exit("memory: " + "; ".join(bad))


if __name__ == "__main__":
    main(*sys.argv[1:])
