"""Patch a ROM image: code/data words, small MIPS stubs, textures, archive leaves, header CRC.

Every edit states what it expects to find, so a patch made for one build cannot be
applied to another. Works on the uncompressed ECTS build (code and game data are plain
in the ROM); textures and archive leaves work on any build."""
import re
import struct
import zlib

from .rom import GAME_VA, Rom, inflate, parse_table

SEEDS = {6102: 0xF8CA4DDC, 6103: 0xA3886759, 6105: 0xDF26F436, 6106: 0x1FEA617A}
CICS = {0x6170A4A1: 6101, 0x90BB6CB5: 6102, 0x0B050EE0: 6103, 0x98BC2C86: 6105, 0xACC8580A: 6106}
M = 0xFFFFFFFF


def cic(rom):
    """Lockout chip type, from the CRC32 of the boot block; None if unknown."""
    return CICS.get(zlib.crc32(bytes(rom[0x40:0x1000])))


def header_crc(rom):
    """The two header checksum words (ROM offset 0x10) for the 1 MiB after the boot block."""
    kind = cic(rom)
    if kind is None:
        raise ValueError("unknown boot block, cannot compute the header checksum")
    seed = SEEDS[6102 if kind == 6101 else kind]
    a = b = c = d = e = f = seed
    boot = struct.unpack(">64I", rom[0x750:0x850])
    for i, w in enumerate(struct.unpack(">262144I", rom[0x1000:0x101000])):
        k = (f + w) & M
        if k < f:
            d = (d + 1) & M
        f = k
        c ^= w
        s = w & 31
        r = (w << s | w >> (32 - s)) & M
        e = (e + r) & M
        b ^= r if b > w else f ^ w
        a = (a + ((boot[i & 63] if kind == 6105 else e) ^ w)) & M
    if kind == 6103:
        return ((f ^ d) + c) & M, ((e ^ b) + a) & M
    if kind == 6106:
        return (f * d + c) & M, (e * b + a) & M
    return f ^ d ^ c, e ^ b ^ a


# -- a very small MIPS assembler ---------------------------------------------
REGS = {n: i for i, n in enumerate(
    "zero at v0 v1 a0 a1 a2 a3 t0 t1 t2 t3 t4 t5 t6 t7 s0 s1 s2 s3 s4 s5 s6 s7 t8 t9 k0 k1 gp sp fp ra".split())}
IMM = dict(addiu=9, slti=10, sltiu=11, andi=12, ori=13, xori=14)
MEM = dict(lb=32, lh=33, lw=35, lbu=36, lhu=37, sb=40, sh=41, sw=43, lwc1=49, swc1=57)
ALU = dict(addu=33, subu=35, **{"and": 36, "or": 37, "xor": 38}, slt=42, sltu=43)
SHIFT = dict(sll=0, srl=2, sra=3)
MUL = dict(mult=24, multu=25, div=26, divu=27)
FPU = {"add.s": 0, "sub.s": 1, "mul.s": 2, "div.s": 3}


def assemble(lines, base, symbols=None, export=False):
    """Assemble simple MIPS (no reordering: write the delay slots) to bytes at address base.

    export=True adds the labels to symbols."""
    sym, todo, pc = dict(symbols or {}), [], base
    for line in lines:
        line = line.split("#")[0].strip()
        if m := re.fullmatch(r"(\w+):", line):
            sym[m[1]] = pc
        elif line:
            todo.append((pc, line))
            pc += 4
    if export:
        symbols.update(sym)

    def num(t):
        if m := re.fullmatch(r"%(hi|lo)\((.+)\)", t):
            v = num(m[2])
            return (v + 0x8000 >> 16) & 0xFFFF if m[1] == "hi" else v & 0xFFFF
        if m := re.fullmatch(r"(\w+)\+(\w+)", t):
            return num(m[1]) + num(m[2])
        return sym[t] if t in sym else int(t, 0)

    def one(pc, line):
        op, _, rest = line.partition(" ")
        a = [x.strip() for x in rest.split(",")] if rest else []
        r = lambda i: REGS[a[i]]
        f = lambda i: int(a[i][1:])
        rel = lambda t: (num(t) - pc - 4 >> 2) & 0xFFFF
        if op == "nop":
            return 0
        if op == "lui":
            return 0x3C000000 | r(0) << 16 | num(a[1])
        if op in IMM:
            return IMM[op] << 26 | r(1) << 21 | r(0) << 16 | num(a[2]) & 0xFFFF
        if op in MEM:
            off, reg = re.fullmatch(r"(.*)\((\w+)\)", a[1]).groups()
            rt = f(0) if "c1" in op else r(0)
            return MEM[op] << 26 | REGS[reg] << 21 | rt << 16 | num(off or "0") & 0xFFFF
        if op in ALU:
            return r(1) << 21 | r(2) << 16 | r(0) << 11 | ALU[op]
        if op in SHIFT:
            return r(1) << 16 | r(0) << 11 | num(a[2]) << 6 | SHIFT[op]
        if op in MUL:
            return r(0) << 21 | r(1) << 16 | MUL[op]
        if op in ("mfhi", "mflo"):
            return r(0) << 11 | (16 if op == "mfhi" else 18)
        if op == "jr":
            return r(0) << 21 | 8
        if op in ("j", "jal"):
            return (2 if op == "j" else 3) << 26 | num(a[0]) >> 2 & 0x3FFFFFF
        if op in ("beq", "bne"):
            return (4 if op == "beq" else 5) << 26 | r(0) << 21 | r(1) << 16 | rel(a[2])
        if op in ("bltz", "bgez"):
            return 1 << 26 | r(0) << 21 | (op == "bgez") << 16 | rel(a[1])
        if op in ("bc1f", "bc1t"):
            return 0x45000000 | (op == "bc1t") << 16 | rel(a[0])
        if op in ("mfc1", "mtc1"):
            return (0x44000000 if op == "mfc1" else 0x44800000) | r(0) << 16 | f(1) << 11
        if op in FPU:
            return 0x46000000 | f(2) << 16 | f(1) << 11 | f(0) << 6 | FPU[op]
        if op in ("abs.s", "trunc.w.s"):
            return 0x46000000 | f(1) << 11 | f(0) << 6 | (5 if op == "abs.s" else 13)
        raise ValueError(f"unknown instruction: {line}")

    return b"".join(struct.pack(">I", one(pc, line)) for pc, line in todo)


def deflate(data):
    """Inverse of rom.inflate: u32 size + raw deflate, the smallest zlib can make."""
    tries = [zlib.compressobj(9, zlib.DEFLATED, -15, m, s) for m in range(1, 10) for s in (0, 1, 4)]
    return struct.pack(">I", len(data)) + min((z.compress(data) + z.flush() for z in tries), key=len)


class PatchedRom(Rom):
    """A Rom view of patched data, so the normal extractors can read it back."""

    def __init__(self, data, original):
        self.data, self.build, self.info = bytes(data), original.build, original.info
        self.sha1 = None
        self._code = self._gdata = None


class Patcher:
    def __init__(self, rom):
        self.rom, self.data = rom, bytearray(rom.data)
        self.edits = []                                  # (rom offset, size, what)

    def offset(self, address):
        """ROM offset of a linked address (ECTS only: the other builds page compressed code)."""
        i = self.rom.info
        if "page_table" in i:
            raise ValueError("code patches need the uncompressed ECTS build")
        if GAME_VA <= address < GAME_VA + i["game_text_size"]:
            return i["game_rom"] + address - GAME_VA
        o = address - i["game_data_ram"]
        if 0 <= o < i["game_data_size"]:
            return i["game_rom"] + i["game_text_size"] + o
        raise ValueError(f"{address:#x} is not in the game code or data")

    def poke(self, offset, new, old=None, what=""):
        """Overwrite bytes at a ROM offset, checking the old ones first if given."""
        have = bytes(self.data[offset:offset + len(new)])
        if old is not None and have[:len(old)] != old:
            raise ValueError(f"{what or 'patch'}: ROM offset {offset:#x} holds {have[:len(old)].hex()}, "
                             f"expected {old.hex()}")
        for a, n, w in self.edits:
            if a < offset + len(new) and offset < a + n:
                raise ValueError(f"{what}: overlaps an earlier edit ({w}) at {a:#x}")
        self.data[offset:offset + len(new)] = new
        self.edits.append((offset, len(new), what))

    def stub(self, address, size, lines, symbols, crc32, what=""):
        """Replace a whole unused function (size bytes, checked by CRC32) with assembled code."""
        code, o = assemble(lines, address, symbols), self.offset(address)
        if zlib.crc32(self.data[o:o + size]) != crc32:
            raise ValueError(f"{what}: the function at {address:#x} is not the expected one")
        if len(code) > size:
            raise ValueError(f"{what}: stub needs {len(code)} bytes, only {size} available")
        self.poke(o, code.ljust(size, b"\0"), None, what)

    def texture(self, index, data, what=""):
        """Replace a texture. Texture addresses are running sums of the size table, so the
        new block has to fit the old slot; it is padded and the table stays as it is."""
        o, size = self.rom.texture_offsets()[index]
        block = deflate(data)
        if len(block) > size:
            raise ValueError(f"texture {index}: {len(block)} bytes, slot holds {size}")
        self.poke(o, block.ljust(size, b"\0"), None, what or f"texture {index}")

    def leaf(self, path, data, free=None, what=""):
        """Replace an archive leaf (path as in Rom.walk): in place if it fits, else moved to
        `free`, a ROM offset of unused space after the leaf's own table. Returns the offset."""
        base = self.rom.info["archive"]
        for i, n in enumerate(path):
            off, size, flags = parse_table(self.data, base)[n]
            entry, table, base = base + 8 * n, base, base + off
        block = deflate(data) if flags & 1 else data
        what = what or f"leaf {path}"
        if len(block) > size:
            if free is None or free % 8 or any(b not in (0, 0xFF) for b in self.data[free:free + len(block)]):
                raise ValueError(f"{what}: {len(block)} bytes do not fit in {size} and no free space given")
            base = free
        self.poke(entry, struct.pack(">2I", base - table, flags << 28 | len(block)), None, what)
        self.poke(base, block, None, what)
        return base

    def finish(self):
        """Fix the header checksum and return the ROM."""
        struct.pack_into(">2I", self.data, 0x10, *header_crc(self.data))
        return bytes(self.data)


def compare(original, patched):
    """Re-read both ROMs; return (differing texture indices, differing leaf paths, leaves compared)."""
    a, b = original.texture_offsets(), patched.texture_offsets()
    tex = [i for i, ((o, s), (p, t)) in enumerate(zip(a, b))
           if original.data[o:o + s] != patched.data[p:p + t]]
    leaves, n = [], 0
    for x, y in zip(original.walk(), patched.walk(), strict=True):
        n += 1
        if x[0] != y[0] or x[4] != y[4]:
            leaves.append(x[0])
    return tex, leaves, n
