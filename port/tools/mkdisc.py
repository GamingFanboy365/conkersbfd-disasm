#!/usr/bin/env python3
"""Build a bootable GameCube disc image from the port's DOL and your own US ROM.

mkdisc.py conker.dol --rom us.z64 -o conker.iso [--apploader apploader.bin] [--files DIR] [--outer] [--no-rom]

The ROM may be in .z64, .v64 or .n64 byte order; its SHA-1 is checked against config/builds.json.
The game's data becomes named files under data/ (see gcfiles.py); the ROM itself and the N64's program code are not on the disc.
--files  folder with changed files, in the same places and of the same sizes as gcfiles.py writes them
--outer  image of full disc size (1.4 GB) with the data at the outer edge, where a real drive reads fastest (for burned discs)
--no-rom image without a ROM: the program then shows its error screen (test)
"""
import argparse
import hashlib
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import art                                       # noqa: E402
import gcfiles                                   # noqa: E402
from cbfd.rom import BUILDS, Rom, normalise           # noqa: E402

GAME_ID, MAKER = b"CBFE", b"HB"
DISC_SIZE = 1459978240
APPLOADER_AT = 0x2440
LOAD_LIMIT, LOW_LIMIT, RAM_END = 0x81200000, 0x80400000, 0x81800000


def align(n, a):
    return (n + a - 1) & -a


def check_dol(dol):
    v = struct.unpack(">57I", dol[:0xE4])
    for off, addr, size in zip(v[0:18], v[18:36], v[36:54]):
        if not size:
            continue
        if off & 31 or addr & 31:
            sys.exit(f"DOL section at {addr:#x} is not 32-byte aligned")
        if off + size > len(dol):
            sys.exit("the DOL is cut off")
        if addr == 0x80003100 and addr + size <= LOW_LIMIT:
            continue                                                    # packed program
        if addr < LOW_LIMIT or addr + size > LOAD_LIMIT:
            sys.exit(f"DOL section {addr:#x}-{addr + size:#x} is outside {LOW_LIMIT:#x}-{LOAD_LIMIT:#x}")


def file_table(files):
    """files: [(path, offset, size)]; folders come from the paths"""
    tree = {}
    for path, off, size in files:
        *folders, name = path.split("/")
        d = tree
        for x in folders:
            d = d.setdefault(x, {})
        d[name] = (off, size)
    names, rows = bytearray(), []

    def add(d, me):
        for name in sorted(d, key=str.lower):
            at, k = len(names), len(rows)
            names.extend(name.encode() + b"\0")
            if isinstance(d[name], dict):
                rows.append(None)
                add(d[name], k + 1)
                rows[k] = (1 << 24 | at, me, len(rows) + 1)        # parent folder, number of the entry after the folder
            else:
                rows.append((at, *d[name]))

    add(tree, 0)
    return b"".join(struct.pack(">3I", *r) for r in [(1 << 24, 0, len(rows) + 1)] + rows) + bytes(names)


def load_rom(path):
    try:
        rom = normalise(Path(path).read_bytes())
    except ValueError as e:
        sys.exit(f"{path}: {e}")
    sha = hashlib.sha1(rom).hexdigest()
    for name, b in BUILDS.items():
        if b["sha1"] == sha:
            if name == "us":
                return rom
            sys.exit(f"{path}: this is the build \"{b['title']}\"; the port needs \"{BUILDS['us']['title']}\"")
    sys.exit(f"{path}: SHA-1 {sha} is not the US retail ROM ({BUILDS['us']['sha1']})")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("dol")
    ap.add_argument("--rom")
    ap.add_argument("-o", "--output", required=True)
    ap.add_argument("--apploader", default=str(ROOT / "build/gc/apploader.bin"))
    ap.add_argument("--outer", action="store_true")
    ap.add_argument("--files", metavar="DIR")
    ap.add_argument("--no-rom", action="store_true")
    ap.add_argument("--pattern", action="store_true", help="test data for the disc test of hwtest")
    ap.add_argument("--add", action="append", default=[], metavar="NAME=FILE", help="one more file on the disc (tests)")
    a = ap.parse_args()
    if not a.rom and not a.no_rom:
        ap.error("--rom is needed")
    dol, loader = Path(a.dol).read_bytes(), Path(a.apploader).read_bytes()
    check_dol(dol)
    rom = b"" if a.no_rom else load_rom(a.rom)
    loader = loader.ljust(align(len(loader), 32), b"\0")
    banner = art.banner(None if a.no_rom else Rom(a.rom))
    banner_at = align(APPLOADER_AT + 0x20 + len(loader), 0x800)
    fst_at = align(banner_at + len(banner), 0x800)
    dol_at = align(fst_at + 0x1000, 0x8000)
    data_at = align(dol_at + len(dol), 0x8000)      # 0x8000 = one error correction block of the disc
    files = [("opening.bnr", banner_at, len(banner)), ("conker.dol", dol_at, len(dol))]
    more, at = [], data_at
    if rom:
        items = gcfiles.contents(rom, a.files)
        items.insert(0, ("data/layout.bin", 0, gcfiles.layout(items)))
        if a.outer:
            at = (DISC_SIZE - sum(len(d) + 0x1000 for _, _, d in items)) & -0x8000
        for name, position, data in items:
            at += (position - at) % 2048            # so that sectors of the file are sectors of the port's pages
            files.append((name, at, len(data)))
            more.append((at, data))
            at += len(data)
        at = align(at, 0x8000)
    for x in a.add:
        name, path = x.split("=", 1)
        data = Path(path).read_bytes()
        files.append((name, at, len(data)))
        more.append((at, data))
        at = align(at + len(data), 0x8000)
    if a.pattern:
        at = align(max(at, 0x100000), 0x8000)
        more.append((at, b"".join(struct.pack(">2I", p, ~p & 0xFFFFFFFF).ljust(2048, b"\0") for p in range(at, at + 0x1C80000, 2048))))
        at += 0x1C80000
    fst = file_table(files)
    if fst_at + len(fst) > dol_at:
        sys.exit("too many files")
    head = bytearray(0x2440)
    head[0:6] = GAME_ID + MAKER
    struct.pack_into(">I", head, 0x1C, 0xC2339F3D)
    head[0x20:0x20 + 35] = b"Conker's Bad Fur Day, GameCube port"
    end = at
    struct.pack_into(">6I", head, 0x420, dol_at, fst_at, len(fst), len(fst), 0, 0)
    struct.pack_into(">8I", head, 0x440, 0, RAM_END - 0x80000000, 0, 0, 0, 0, 1, 1)   # memory size; country code 1 = USA
    parts = [(0, bytes(head)),
             (APPLOADER_AT, struct.pack(">16s4I", b"2026/12/28", 0x81200000, len(loader), 0, 0) + loader),
             (banner_at, banner), (fst_at, fst), (dol_at, dol)] + more
    with open(a.output, "wb") as f:
        for at, data in parts:
            f.seek(at)
            f.write(data)
        f.truncate(DISC_SIZE if a.outer else align(end, 0x8000))
    print(f"{a.output}: DOL at {dol_at:#x}, {len(files)} files, {align(end, 0x8000) / 1e6:.1f} MB")


if __name__ == "__main__":
    main()
