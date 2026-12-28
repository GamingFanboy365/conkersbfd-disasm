"""ROM loading, identification, decompression, paged code and archive access."""
import hashlib
import json
import struct
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BUILDS = json.loads((ROOT / "config" / "builds.json").read_text())
BOOT_ROM, BOOT_VA = 0x1000, 0x80001000
GAME_VA, DEBUGGER_VA, PAGE = 0x15000000, 0x16000000, 0x1000
PAGE_KEY = 0x8039CCCA


def normalise(raw):
    """Return the ROM in big-endian (.z64) order, whatever order it was dumped in."""
    magic = raw[:4]
    if magic == b"\x80\x37\x12\x40":
        return bytes(raw)
    out = bytearray(raw)
    if magic == b"\x37\x80\x40\x12":
        out[0::2], out[1::2] = raw[1::2], raw[0::2]
    elif magic == b"\x40\x12\x37\x80":
        for i in range(4):
            out[i::4] = raw[3 - i::4]
    else:
        raise ValueError("not an N64 ROM image")
    return bytes(out)


def inflate(data, offset=0):
    """Decode one block: u32 uncompressed size, then raw deflate.

    Returns (data, bytes consumed including the size word)."""
    size = struct.unpack_from(">I", data, offset)[0]
    if size > 0x4000000:
        raise ValueError(f"bad block size at {offset:#x}")
    chunk = data[offset + 4:offset + 4 + size + size // 8 + 0x400]
    d = zlib.decompressobj(-15)
    try:
        out = d.decompress(chunk)
    except zlib.error as e:
        raise ValueError(f"bad deflate stream at {offset:#x}: {e}") from None
    if not d.eof or len(out) != size:
        raise ValueError(f"block at {offset:#x} does not match its size word")
    return out, 4 + len(chunk) - len(d.unused_data)


def parse_table(data, base):
    """Parse an archive table; None if there is no valid table at base.

    Entries are (offset from base, size, flags). Flag 1 = compressed, 8 = last."""
    if base + 8 > len(data):
        return None
    first = struct.unpack_from(">I", data, base)[0]
    if first & 7 or not 0 < first <= 0x4000 or base + first > len(data):
        return None
    out = []
    for off, word in struct.iter_unpack(">2I", data[base:base + first]):
        out.append((off, word & 0x0FFFFFFF, word >> 28))
    if not out[-1][2] & 8 or any(e[2] & 8 for e in out[:-1]):
        return None
    if any(a[0] > b[0] for a, b in zip(out, out[1:])):
        return None
    return out


class Rom:
    def __init__(self, path):
        self.data = normalise(Path(path).read_bytes())
        self.sha1 = hashlib.sha1(self.data).hexdigest()
        for key, info in BUILDS.items():
            if info["sha1"] == self.sha1:
                self.build = key
                break
        else:
            raise ValueError(f"unknown ROM (sha1 {self.sha1}); see docs/builds.md")
        self.info = {k: int(v, 16) if isinstance(v, str) and v.startswith("0x") else v
                     for k, v in info.items()}
        self._code = self._gdata = None

    # -- code ---------------------------------------------------------------
    def boot(self):
        return self.data[BOOT_ROM:self.info["boot_end"]]

    def debugger(self):
        return self.data[self.info["debugger_rom"]:self.info["debugger_end"]]

    def _paged(self):
        i = self.info
        if "page_table" not in i:                       # ECTS build: plain, no paging
            a = i["game_rom"]
            b = a + i["game_text_size"]
            self._code, self._gdata = self.data[a:b], self.data[b:b + i["game_data_size"]]
            return
        t, n = i["page_table"], i["pages"]
        words = struct.unpack_from(f">{n + 1}I", self.data, t)
        self._code = b"".join(inflate(self.data, t + (w ^ PAGE_KEY))[0] for w in words[1:])
        self._gdata = inflate(self.data, t + words[0])[0]

    @property
    def code(self):
        """Main game code, linked at 0x15000000."""
        if self._code is None:
            self._paged()
        return self._code

    @property
    def gdata(self):
        """Main game data, loaded at info['game_data_ram']."""
        if self._gdata is None:
            self._paged()
        return self._gdata

    def gdata_offset(self, address):
        return address - self.info["game_data_ram"]

    # -- textures -----------------------------------------------------------
    def texture_offsets(self):
        """[(rom offset, stored size)] for every texture index."""
        i, a, out = self.info, self.info["texture_base"], []
        for s in struct.unpack_from(f">{i['textures']}H", self.gdata, i["texture_table"]):
            out.append((a, s))
            a += s
        return out

    def texture(self, index):
        """Decompressed texture data (pixels, then palette), or None if empty."""
        if not hasattr(self, "_tex"):
            self._tex = self.texture_offsets()
        a, s = self._tex[index]
        return inflate(self.data, a)[0] if s >= 8 else None

    # -- archive ------------------------------------------------------------
    def section(self, index):
        """(rom offset, size, flags) of a top-level archive section."""
        base = self.info["archive"]
        o, s, f = parse_table(self.data, base)[index]
        return base + o, s, f

    def walk(self, section=None):
        """Yield (path tuple, rom offset, stored size, compressed?, data) for every leaf."""
        base = self.info["archive"]
        for i, (o, s, f) in enumerate(parse_table(self.data, base)):
            if s and section in (None, i):
                yield from self._walk(base + o, s, f, (i,))

    def _walk(self, a, size, flags, path):
        if flags & 1:
            yield path, a, size, True, inflate(self.data, a)[0]
            return
        table = parse_table(self.data, a) if size >= 16 and len(path) < 6 else None
        if table and table[-1][0] + table[-1][1] <= size + 8:
            for i, (o, s, f) in enumerate(table):
                if s:
                    yield from self._walk(a + o, s, f, path + (i,))
        else:
            yield path, a, size, False, self.data[a:a + size]
