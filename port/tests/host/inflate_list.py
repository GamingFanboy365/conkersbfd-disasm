"""Print "<rom offset> <packed size> <size> <crc32>" for compressed blocks of the US ROM: every n-th texture, all code pages, game data
and archive files. Usage: python3 port/tests/host/inflate_list.py roms/us.z64 [n]"""
import struct
import sys
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3]))
from cbfd import rom as r  # noqa: E402

rom = r.Rom(sys.argv[1])
step = int(sys.argv[2]) if len(sys.argv) > 2 else 1


def show(at):
    data, used = r.inflate(rom.data, at)
    print(f"{at:x} {used} {len(data)} {zlib.crc32(data):x}")


t, n = rom.info["page_table"], rom.info["pages"]
words = struct.unpack_from(f">{n + 1}I", rom.data, t)
show(t + words[0])
for w in words[1::step]:
    show(t + (w ^ r.PAGE_KEY))
for a, s in rom.texture_offsets()[::step]:
    if s >= 8:
        show(a)
for path, a, size, packed, data in list(rom.walk())[::step]:
    if packed:
        print(f"{a:x} {size} {len(data)} {zlib.crc32(data):x}")
