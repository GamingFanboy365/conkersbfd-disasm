#!/usr/bin/env python3
"""Build a ROM close to Conker's Bad Fur Day as shown at E3 2000, from your own ECTS ROM.

    python3 reconstruct.py ects.z64 [--donor us.z64] [-o out.z64] [--list]

What is changed, and the footage behind each change, is in config/reconstruct/*.json and
docs/e3-2000.md. No game data is stored here: everything comes from the ROMs you supply."""
import argparse
import json
import struct
import sys
import zlib
from pathlib import Path

from cbfd import patch
from cbfd.rom import ROOT, Rom

CONFIG = ROOT / "config" / "reconstruct"


def ints(text):
    return [int(w, 16) for w in text.split()]


def apply(p, change, symbols, donors):
    """Apply one change's edits to Patcher p."""
    name = change["id"]
    for e in change.get("edits", []):
        if "words" in e or "code" in e:                  # data words, or instructions one for one
            at = int(e.get("words") or e["code"], 16)
            new = patch.assemble(e["asm"], at, symbols) if "code" in e else b"".join(
                struct.pack(">I", symbols[w] if w in symbols else int(w, 16)) for w in e["new"].split())
            o = p.offset(at)
            if zlib.crc32(p.rom.data[o:o + len(new)]) != int(e["crc32"], 16):
                raise ValueError(f"{name}: unexpected contents at {at:#x}")
            p.poke(o, new, what=name)
        elif "stub" in e:                                # new code in place of an unused function
            p.stub(int(e["stub"], 16), e["size"], e["asm"], symbols, int(e["crc32"], 16), name)
        elif "texture" in e:                             # a texture copied from a donor ROM
            p.texture(e["texture"], donors[e["donor"]].texture(e["from"]), name)
        elif "leaf_bytes" in e:                          # single bytes inside an archive leaf
            path = tuple(e["leaf_bytes"])
            data = bytearray(next(x[4] for x in p.rom.walk(path[0]) if x[0] == path))
            for at, old, new in zip(e["at"], ints(e["old"]), ints(e["new"]), strict=True):
                if data[at] != old:
                    raise ValueError(f"{name}: leaf {path} byte {at} is {data[at]:02x}, not {old:02x}")
                data[at] = new
            p.leaf(path, bytes(data), e.get("free"), name)
        elif "leaf_text" in e:                           # part of a text; the rest moves up, zeros at the end
            path = tuple(e["leaf_text"])
            data = next(x[4] for x in p.rom.walk(path[0]) if x[0] == path)
            old = bytes.fromhex(e["old"])
            if data.count(old) != 1:
                raise ValueError(f"{name}: text {path} is not as expected")
            p.leaf(path, data.replace(old, e["new"].encode("ascii")).ljust(len(data), b"\0"), what=name)
        elif "leaf" in e:                                # an archive leaf copied from a donor ROM
            path = tuple(e["leaf"])
            data = next(x[4] for x in donors[e["donor"]].walk(e["from"][0]) if x[0] == tuple(e["from"]))
            p.leaf(path, data, e.get("free"), name)
        else:
            raise ValueError(f"{name}: unknown edit {list(e)}")


def build(rom, config, donors=None, log=print):
    """Return the patched image; changes needing an absent donor are skipped."""
    p, donors = patch.Patcher(rom), donors or {}
    symbols = {k: int(v, 16) for k, v in config["symbols"].items()}
    for c in config["changes"]:                          # labels in stubs are visible to every edit
        for e in c.get("edits", []):
            if "stub" in e:
                patch.assemble(e["asm"], int(e["stub"], 16), symbols, export=True)
    for c in config["changes"]:
        lack = [e["donor"] for e in c.get("edits", []) if e.get("donor", rom.build) not in (rom.build, *donors)]
        if lack:
            log(f"skipped    {c['title']} (needs --donor {lack[0]})")
            continue
        apply(p, c, symbols, donors)
        log(f"{c['status']:<10} {c['title']}")
    return p.finish(), p


def check(rom, data, p):
    """Re-read the result: checksum right, nothing changed outside the edits."""
    new = patch.PatchedRom(data, rom)
    if patch.header_crc(data) != struct.unpack(">2I", data[0x10:0x18]):
        raise ValueError("header checksum is wrong")
    left = bytearray(rom.data)
    for o, n, _ in (*p.edits, (0x10, 8, "header checksum")):
        left[o:o + n] = data[o:o + n]
    if left != data:
        raise ValueError("bytes changed outside the listed edits")
    return patch.compare(rom, new)


def show(config):
    print(f"{config['title']} (base: {config['base']})\n")
    for c in config["changes"]:
        print(f"[{c['status']}] {c['title']}")
        for v in c["evidence"]:
            print(f"    {v['video']} {v['time']}: {v['seen']}")
        print(f"    base ROM: {c['base_has']}")
        if c.get("note"):
            print(f"    note: {c['note']}")
    print("\nSeen in the footage, not reconstructed:")
    for c in config["not_possible"]:
        print(f"  - {c['title']} ({c['video']} {c['time']}): {c['why']}")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("rom", nargs="?", help="your ECTS build ROM (.z64, .v64 or .n64)")
    ap.add_argument("--donor", action="append", default=[], help="another of your ROMs (us, eu, debug)")
    ap.add_argument("-o", "--output", help="default: build/<config>.z64")
    ap.add_argument("--config", default="e3-2000", choices=sorted(f.stem for f in CONFIG.glob("*.json")))
    ap.add_argument("--list", action="store_true", help="list the changes and their evidence, build nothing")
    a = ap.parse_args()
    config = json.loads((CONFIG / f"{a.config}.json").read_text())
    if a.list:
        return show(config)
    if not a.rom:
        ap.error("a ROM is needed (or --list)")
    try:
        rom = Rom(a.rom)
        if rom.build != config["base"]:
            sys.exit(f"{a.rom} is the {rom.build} build; this reconstruction starts from {config['base']}")
        donors = {d.build: d for d in map(Rom, a.donor)}
        data, p = build(rom, config, donors)
        tex, leaves, n = check(rom, data, p)
    except (OSError, ValueError, zlib.error) as e:
        sys.exit(f"error: {e}")
    out = Path(a.output) if a.output else ROOT / "build" / f"{a.config}.z64"
    if out.exists() and out.resolve() in {Path(x).resolve() for x in (a.rom, *a.donor)}:
        sys.exit("error: refusing to overwrite an input ROM")
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(data)
    print(f"\n{len(p.edits)} edits, {sum(e[1] for e in p.edits)} bytes; {len(tex)} textures and {len(leaves)} of {n} "
          f"archive leaves differ\nwrote {out}")


if __name__ == "__main__":
    main()
