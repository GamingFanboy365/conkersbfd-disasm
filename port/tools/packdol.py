#!/usr/bin/env python3
"""Pack a DOL: a small first stage at 0x80003100, the program compressed behind it.  packdol.py in.dol unpack.bin out.dol"""
import struct
import sys
import zlib

BASE, LIMIT = 0x80003100, 0x803E0000


def pack(dol, stub):
    v = struct.unpack(">57I", dol[:0xE4])
    parts = [(a, dol[o:o + n]) for o, a, n in zip(v[:18], v[18:36], v[36:54]) if n]
    if any(a < 0x80400000 for a, _ in parts):
        sys.exit("the program to pack must be linked at 0x80400000 or above")
    data = b"".join(d for _, d in parts)
    c = zlib.compressobj(9, zlib.DEFLATED, -15, 9)
    z = c.compress(data) + c.flush()
    body = stub + struct.pack(">4I", v[56], zlib.crc32(data), len(parts), len(z))
    body += b"".join(struct.pack(">2I", a, len(d)) for a, d in parts) + z
    body += b"\0" * (-len(body) & 31)
    if BASE + len(body) > LIMIT:
        sys.exit(f"the packed program is {len(body)} bytes, {BASE + len(body) - LIMIT} too many")
    head = [0] * 64
    head[0], head[18], head[36], head[56] = 0x100, BASE, len(body), BASE
    # A loader may clear this area with a loop that cannot do 0 bytes, so never leave it empty. Nothing is there yet.
    head[54], head[55] = LIMIT, 0x100
    return struct.pack(">64I", *head) + body, len(data)


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    out, n = pack(open(sys.argv[1], "rb").read(), open(sys.argv[2], "rb").read())
    open(sys.argv[3], "wb").write(out)
    print(f"{sys.argv[3]}: {n} bytes packed to {len(out)}")
