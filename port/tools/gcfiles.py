#!/usr/bin/env python3
"""The game's data as files of a GameCube disc: names, and where each one lies in the ROM.

gcfiles.py us.z64 OUT    writes the files to a folder (for a look, or to change them: mkdisc.py --files OUT)

The game asks for data by its ROM position. data/layout.bin tells the port which file holds which positions:
  8 bytes "CBFDFS2\\0", u32 number of files, 5 u32 SHA-1 of data/checks.bin, then for each file u32 position, u32 size, 40 bytes path
data/checks.bin has a CRC-32 for each 4 KB of the 64 MB of positions, with zeros where no file is. The port checks each piece when it
loads it, so it does not have to read everything at the start.
data/pictures/unpacked_sizes.bin is a table that the game makes from all textures at its start. See port/runtime/textures.c.

Not on the disc, because the port has its own translation of it: the N64's program code (boot segment, game code, debugger).
"""
import hashlib
import struct
import sys
import zlib
from pathlib import Path

PAGE = 4096
SIZE = 0x4000000
ARCHIVE = 0xAB1950
SOUND = 23
# everything before the archive
FIRST = [(0x0, 0x1000, "system/cartridge.bin"),             # the cartridge's header; the game looks at one word of it
         (0x290D0, 0x2D4B0, "system/boot_data.bin"),
         (0x2D4B0, 0x40F10, "system/microcode.bin"),        # the port only uses it to know which one the game wants
         (0x40F10, 0x42450, "system/font.bin"),
         (0x188328, 0x19EA88, "system/game_data.bin"),
         (0x1A33E8, 0x1A37E0, "levels/zone_table.bin"),
         (0x1A37E0, ARCHIVE, "pictures/textures.bin")]
SECTIONS = ["pictures/plants", "models/characters", "animation/characters", "models/props", "models/levels", "levels/visibility",
            "scenes/cutscenes", "system/save_layout", "system/section_08", "models/objects", "animation/objects", "levels/objects",
            "levels/layout", "levels/skies", "levels/zones", "animation/character_sets", "levels/paths", "models/faces",
            "levels/zone_files", "animation/shapes", "scenes/tasks", "levels/headers", "sound/speech", "sound", "pictures/air_meter",
            "levels/waypoints", "text/context", "scenes/camera_steps", "text/menus", "pictures/save_places"]
SOUND_PARTS = ["sound/index", "sound/instruments", "sound/samples", "sound/music", "sound/mp3_offsets", "sound/mp3_values", "sound/mp3_trees"]


def table(data, base):
    count = struct.unpack_from(">I", data, base)[0] // 8
    return [(base + o, s & 0x0FFFFFFF) for o, s in struct.iter_unpack(">2I", data[base:base + 8 * count])]


def files(rom):
    """[(path, position, size)] in order of position, without a gap from the textures to the end"""
    out = [(n, a, b - a) for a, b, n in FIRST]

    def parts(base, end, first, names):
        at = [a for a, _ in table(rom, base)]
        assert len(at) == len(names) and at == sorted(at)
        yield first, base, at[0] - base
        for n, a, b in zip(names, at, at[1:] + [end]):
            yield n, a, b - a

    last, size = table(rom, ARCHIVE)[-1]
    for n, at, size in parts(ARCHIVE, last + size, "archive", SECTIONS):
        out += parts(at, at + size, "sound/table", SOUND_PARTS) if n == "sound" else [(n, at, size)]
    out = [("data/" + (n if n.endswith(".bin") else n + ".bin"), a, s) for n, a, s in out]
    for (n, a, s), (_, b, _) in zip(out, out[1:]):
        assert s > 0 and a + s <= b, n
    return out


def unpacked_sizes(items):
    """the table with the head that port/runtime/textures.c expects"""
    from cbfd.rom import BUILDS, inflate
    b = BUILDS["us"]
    data = {n: (a, d) for n, a, d in items}
    game = data["data/system/game_data.bin"][1]
    stored = struct.unpack_from(f">{b['textures']}H", inflate(game, 0)[0], int(b["texture_table"], 0))
    textures = data["data/pictures/textures.bin"][1]
    at, sizes, mark = 0, [], 0x54535A31
    for s in stored:
        sizes.append(struct.unpack_from(">H", textures, at + 2)[0])
        at += s
    check = mark
    for u, s in zip(sizes, stored):
        check = ((check ^ u ^ s << 16) * 0x01000193 + 1) & 0xFFFFFFFF
    return struct.pack(f">2I{len(sizes)}H", mark, check, *sizes)


def index(items):
    """the port's own files for items [(path, position, data)], in the same form"""
    image = bytearray(SIZE)
    for _, a, d in items:
        image[a:a + len(d)] = d
    checks = b"".join(struct.pack(">I", zlib.crc32(image[a:a + PAGE])) for a in range(0, SIZE, PAGE))
    layout = b"CBFDFS2\0" + struct.pack(">I", len(items)) + hashlib.sha1(checks).digest()
    for name, a, d in items:
        assert len(name) < 40
        layout += struct.pack(">2I40s", a, len(d), name.encode())
    return [("data/layout.bin", 0, layout), ("data/checks.bin", 0, checks), ("data/pictures/unpacked_sizes.bin", 0, unpacked_sizes(items))]


def contents(rom, folder=None):
    """[(path, position, data)]; a file of the same name and size in folder takes the place of the ROM's"""
    out = []
    for name, at, size in files(rom):
        data = bytes(rom[at:at + size])
        mine = Path(folder) / name if folder else None
        if mine and mine.exists():
            data = mine.read_bytes()
            if len(data) != size:
                sys.exit(f"{mine}: {len(data)} bytes, but it must keep its size of {size}")
        out.append((name, at, data))
    return out


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import mkdisc
    for name, at, data in contents(mkdisc.load_rom(sys.argv[1])):
        path = Path(sys.argv[2]) / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        print(f"{at:08X} {len(data):9} {name}")
