"""Disassemble every code segment of a ROM into asm/<build>/ (git-ignored).

    python3 -m cbfd.disasm roms/us.z64 [more ROMs]

Boot code is loaded at 0x80001000 but nearly all calls to it go through a TLB alias at
0x10001000, so link.ld places its text there. Labels carry the 0x8000xxxx address; code
that uses that address directly is written as `symbol + 0x70000000`.
"""
import re
import shutil
import struct
import sys
from bisect import bisect_right
from pathlib import Path

from .rom import BOOT_VA, DEBUGGER_VA, GAME_VA, ROOT, Rom

ALIAS = 0x70000000
CHUNK = 0x4000              # start a new .s file at the first function past this size
JR_RA, ERET, RA = 0x03E00008, 0x42000018, 31
CALLER_SAVED = [*range(1, 16), 24, 25, RA]
LOADS = {*range(32, 40), 26, 27, 48, 55}
MEM = {*range(32, 47), 48, 49, 53, 55, 56, 57, 61, 63}
NO_RD = {8, 12, 13, 15, 17, 19, *range(24, 32), *range(48, 55)}
COP0 = ("Index Random EntryLo0 EntryLo1 Context PageMask Wired 7 BadVAddr Count EntryHi Compare "
        "Status Cause EPC PRId Config LLAddr WatchLo WatchHi XContext 21 22 23 24 25 PErr CacheErr "
        "TagLo TagHi ErrorEPC 31").split()
SPLIT_AFTER = 0x27BD8000    # addiu $sp, $sp, -n
HARDWARE = {
    0x80000300: "osTvType", 0x80000304: "osRomType", 0x80000308: "osRomBase",
    0x8000030C: "osResetType", 0x80000310: "osCicId", 0x80000314: "osVersion",
    0x80000318: "osMemSize", 0x8000031C: "osAppNMIBuffer",
    **{base + 4 * i: f"{unit}_{reg}_REG" for base, unit, regs in (
        (0xA4040000, "SP", "MEM_ADDR DRAM_ADDR RD_LEN WR_LEN STATUS DMA_FULL DMA_BUSY SEMAPHORE"),
        (0xA4080000, "SP", "PC IBIST"),
        (0xA4100000, "DPC", "START END CURRENT STATUS CLOCK BUFBUSY PIPEBUSY TMEM"),
        (0xA4300000, "MI", "MODE VERSION INTR INTR_MASK"),
        (0xA4400000, "VI", "STATUS ORIGIN WIDTH INTR CURRENT BURST V_SYNC H_SYNC LEAP H_START"
                           " V_START V_BURST X_SCALE Y_SCALE"),
        (0xA4500000, "AI", "DRAM_ADDR LEN CONTROL STATUS DACRATE BITRATE"),
        (0xA4600000, "PI", "DRAM_ADDR CART_ADDR RD_LEN WR_LEN STATUS BSD_DOM1_LAT BSD_DOM1_PWD"
                           " BSD_DOM1_PGS BSD_DOM1_RLS BSD_DOM2_LAT BSD_DOM2_PWD BSD_DOM2_PGS"
                           " BSD_DOM2_RLS"),
        (0xA4700000, "RI", "MODE CONFIG CURRENT_LOAD SELECT REFRESH LATENCY RERROR WERROR"),
        (0xA4800000, "SI", "DRAM_ADDR PIF_ADDR_RD64B X8 XC PIF_ADDR_WR64B X14 STATUS"),
    ) for i, reg in enumerate(regs.split())},
}


def signed(x):
    return (x & 0xFFFF) - ((x & 0x8000) << 1)


def dest(w):
    """General register written by an instruction, or 0."""
    op = w >> 26
    if op == 0:
        return 0 if w & 63 in NO_RD else w >> 11 & 31
    if 8 <= op <= 15 or op in (24, 25, 56) or op in LOADS:
        return w >> 16 & 31
    if op in (16, 17) and (w >> 21 & 31) < 3:
        return w >> 16 & 31
    return 0


def branch(w, pc):
    """(target, unconditional) of a PC-relative branch, else None."""
    op = w >> 26
    rs, rt = w >> 21 & 31, w >> 16 & 31
    if op in (4, 5, 6, 7, 20, 21, 22, 23) or op == 1 and rt in (0, 1, 2, 3, 16, 17, 18, 19) \
            or op == 17 and rs == 8:
        return pc + 4 + signed(w) * 4, op == 4 and rs == rt or op == 1 and rt == 1 and not rs
    return None


class Segment:
    def __init__(self, name, va, data, text_size, rom=None):
        self.name, self.va, self.data, self.rom = name, va, data, rom
        self.end = va + len(data)
        self.words = [w for w, in struct.iter_unpack(">I", data[:len(data) & ~3])]
        self.text_end = va + text_size
        self.funcs = []         # (start, end) in address order
        self.islands = []       # (start, end) of data inside text


class Program:
    """Control-flow analysis of one build: functions, labels, tables, references."""

    def __init__(self, rom):
        i = rom.info
        boot, dbg = rom.boot(), rom.debugger()
        self.build = rom.build
        self.segments = [
            Segment("boot", BOOT_VA, boot, i["boot_text_end"] - 0x1000, 0x1000),
            # the game segment is linked with all its constants elsewhere: text to the end
            Segment("game", GAME_VA, rom.code, len(rom.code) & ~3, i.get("game_rom")),
            Segment("game_data", i["game_data_ram"], rom.gdata, 0),
            Segment("debugger", DEBUGGER_VA, dbg, i["debugger_text_end"] - i["debugger_rom"],
                    i["debugger_rom"]),
        ]
        # boot_text_end takes in RSP microcode; CPU text stops at the RSP boot code,
        # whose first instruction is a jump into RSP instruction memory (0x04001xxx)
        self.boot = self.segments[0]
        self.boot.text_end = next((self.boot.va + 4 * k for k, w in enumerate(self.boot.words)
                                   if w & 0xFFFFF000 == 0x09000000), self.boot.text_end)
        self.tables = {}        # table address -> [targets]
        self.jumps = {}         # address of `jr` -> table address
        self.labels = set()
        self.entries = set()    # call targets inside another function
        self.refs = {}          # instruction address -> (kind, address); kind hi/lo
        self.pointers = {}      # data address -> function start
        self.callers = {}
        self._targets()
        for s in self.segments:
            if s.text_end > s.va:
                self._islands(s)
                self._split(s)
        self.starts = sorted(a for s in self.segments for a, _ in s.funcs)
        self.ends = {a: b for s in self.segments for a, b in s.funcs}
        for a, b in self.ends.items():
            self._references(a, b)
        self._data_pointers()

    # -- addresses ----------------------------------------------------------
    def canon(self, a):
        """Undo the 0x1000xxxx alias of boot code and data."""
        return a + ALIAS if 0x10000400 <= a < 0x10000000 + (self.boot.end & 0xFFFFFFF) else a

    def segment(self, a):
        for s in self.segments:
            if s.va <= a < s.end:
                return s

    def word(self, a):
        s = self.segment(a)
        return s.words[a - s.va >> 2] if s and not a & 3 and a - s.va >> 2 < len(s.words) else None

    def in_text(self, a):
        s = self.segment(a)
        return bool(s) and not a & 3 and a < s.text_end

    def jump_target(self, w, pc):
        return self.canon(0x10000000 | (w & 0x3FFFFFF) << 2)

    def function(self, a):
        """Start of the function containing a, or None."""
        i = bisect_right(self.starts, a) - 1
        return self.starts[i] if i >= 0 and a < self.ends[self.starts[i]] else None

    # -- function boundaries ------------------------------------------------
    def _targets(self):
        self.called = set()
        for s in self.segments:
            for i in range(s.text_end - s.va >> 2):
                w = s.words[i]
                if w >> 26 == 3:
                    t = self.jump_target(w, s.va + 4 * i)
                    if self.in_text(t):
                        self.called.add(t)
                elif w & 0xFC1FFFFF == 8 and w != JR_RA:
                    self._table(s, i)
        # a table without a bounds check ends where the next one starts
        order = sorted(self.tables)
        for t, following in zip(order, order[1:]):
            del self.tables[t][following - t >> 2:]

    def _table(self, s, i):
        """Recognise `lui; addu; lw r, lo(...); jr r` and read its table."""
        reg, base, lo, limit = s.words[i] >> 21 & 31, None, 0, None
        for k in range(i - 1, max(i - 24, -1), -1):
            w = s.words[k]
            if base is None:
                if w >> 26 == 35 and w >> 16 & 31 == reg:
                    base, lo = w >> 21 & 31, signed(w)
                elif dest(w) == reg:
                    return
            elif w >> 26 == 9 and w >> 16 & 31 == base and w >> 21 & 31 == base:
                lo += signed(w)
            elif w >> 26 == 15 and w >> 16 & 31 == base:
                break
        else:
            return
        table = self.canon((w & 0xFFFF) * 0x10000 + lo & 0xFFFFFFFF)
        for k in range(i - 1, max(i - 24, -1), -1):
            if s.words[k] >> 26 == 11 and s.words[k] >> 16 & 31 == 1:    # sltiu $at, index, count
                limit = s.words[k] & 0xFFFF
                break
        out = []
        while limit is None or len(out) < limit:
            v = self.word(table + 4 * len(out))
            v = v and self.canon(v)
            if not v or not s.va <= v < s.text_end or v & 3:
                break
            out.append(v)
        if out and (limit is None or len(out) == limit):
            self.tables[table] = out
            self.jumps[s.va + 4 * i] = table

    def _islands(self, s):
        """Data inside text: around undecodable words, from the previous return to the
        next address something calls."""
        import rabbitizer
        n = s.text_end - s.va >> 2
        bad = [i for i in range(n) if not rabbitizer.Instruction(s.words[i]).isValid()]
        targets = sorted(t for t in self.called if s.va <= t < s.text_end)
        done = -1
        for i in bad:
            if i < done:
                continue
            a = i
            while a > max(done, 1) and s.words[a - 2] & 0xFC1FFFFF != 8:
                a -= 1
            k = bisect_right(targets, s.va + 4 * i)
            done = (targets[k] - s.va >> 2) if k < len(targets) else n
            s.islands.append((s.va + 4 * a, s.va + 4 * done))

    def _split(self, s):
        islands = dict(s.islands)
        pos, end = s.va, s.text_end
        word = lambda a: s.words[a - s.va >> 2]
        while pos < end:
            if pos in islands:
                pos = islands[pos]
                continue
            if not word(pos) and pos not in self.called:
                pos += 4
                continue
            start = far = a = pos
            after = 0           # first instruction past the last return or jump
            while a < end:
                if a > start and a in self.called:
                    if a > far or after == a:
                        break
                    self.entries.add(a)
                if a in islands:
                    break
                w, stop = word(a), 0
                b = branch(w, a)
                if b:
                    far = max(far, b[0])
                    self.labels.add(b[0])
                    stop = b[1]
                elif w >> 26 == 2:
                    t = self.jump_target(w, a)
                    if start <= t < start + 0x8000:
                        far = max(far, t)
                    self.labels.add(t)
                    stop = 1
                elif a in self.jumps:
                    far = max(far, *self.tables[self.jumps[a]])
                    self.labels.update(self.tables[self.jumps[a]])
                elif w & 0xFC1FFFFF == 8:
                    stop = 2 if w == JR_RA else 1
                elif w == ERET:
                    stop = 2
                    a -= 4
                a += 4
                if stop:
                    after = a + 4
                    while after < end and not word(after):
                        after += 4
                if stop and a + 4 > far:
                    a += 4
                    if stop == 2:
                        break
                    # an endless loop or tail jump ends a function only if one starts next
                    n = a
                    while n < end and not word(n):
                        n += 4
                    if n >= end or n in self.called or word(n) & 0xFFFF8000 == SPLIT_AFTER:
                        break
            s.funcs.append((start, min(a, end)))
            pos = a

    # -- %hi/%lo ------------------------------------------------------------
    def plausible(self, a, indexed, hi):
        c = self.canon(a)
        if 0x80000300 <= c < 0x80800000:
            return not (indexed and hi == 0x8000)
        return a in HARDWARE or c != a or bool(self.segment(a))

    def _references(self, start, end):
        """Forward data flow of `lui` values through the function's basic blocks."""
        s = self.segment(start)
        base = s.va
        words, states, work, his = s.words, {start: {}}, [start], {}
        for e in self.entries:
            if start < e < end:
                states[e] = {}
                work.append(e)
        found = {}

        def flow(target, state):
            if not start <= target < end:
                return
            old = states.get(target)
            new = dict(state) if old is None else \
                {r: v for r, v in old.items() if state.get(r) == v}
            if new != old:
                states[target] = new
                work.append(target)

        def step(a, st):
            w = words[a - base >> 2]
            op, rs, rt = w >> 26, w >> 21 & 31, w >> 16 & 31
            found.pop(a, None)
            new = None
            if op == 15:
                new = ((w & 0xFFFF) << 16, a, False)
            elif (op == 9 or op in MEM) and rs in st:
                hi, lui, indexed = st[rs]
                addr = hi + signed(w) & 0xFFFFFFFF
                if self.plausible(addr, indexed, hi >> 16):
                    found[a] = (lui, addr)
            elif op == 0 and w & 63 in (0x21, 0x2D, 0x25):
                if (rs in st) != (rt in st) and (w & 63 != 0x25 or 0 in (rs, rt)):
                    hi, lui, ix = st[rs if rs in st else rt]
                    new = (hi, lui, ix or 0 not in (rs, rt))
            d = dest(w)
            if d:
                st.pop(d, None)
                if new:
                    st[d] = new

        while work:
            a = work.pop()
            st = dict(states[a])
            while a < end:
                w = words[a - base >> 2]
                b, op = branch(w, a), w >> 26
                if not b and op not in (2, 3) and not (op == 0 and w & 63 in (8, 9)):
                    step(a, st)
                    a += 4
                    if a in self.labels or a in states:
                        flow(a, st)
                        break
                    continue
                taken = dict(st)
                if a + 4 < end:
                    step(a + 4, taken)
                if b:
                    flow(b[0], taken)
                    if not b[1]:
                        likely = op in (20, 21, 22, 23) or op == 1 and w >> 17 & 1 \
                            or op == 17 and w >> 17 & 1
                        flow(a + 8, st if likely else taken)
                elif op == 2:
                    flow(self.jump_target(w, a), taken)
                elif op == 3 or w & 63 == 9:
                    for r in CALLER_SAVED:
                        taken.pop(r, None)
                    flow(a + 8, taken)
                elif a in self.jumps:
                    for t in self.tables[self.jumps[a]]:
                        flow(t, taken)
                break
        for a, (lui, addr) in sorted(found.items()):
            his.setdefault(lui, addr)
            self.refs[a] = ("lo", addr)
        for lui, addr in his.items():
            self.refs[lui] = ("hi", addr)

    def _data_pointers(self):
        known = set(self.starts)
        for s in self.segments:
            for i in range(s.text_end - s.va >> 2 if s.name != "game_data" else 0, len(s.words)):
                if s.words[i] >> 24 in (0x10, 0x15, 0x16, 0x80):
                    v = self.canon(s.words[i])
                    if v in known:
                        self.pointers[s.va + 4 * i] = v


# -- symbols ----------------------------------------------------------------
def load_symbols(build):
    """{address: (name, evidence)} from config/symbols/<build>.txt."""
    path, out = ROOT / "config" / "symbols" / f"{build}.txt", {}
    for line in path.read_text().splitlines() if path.exists() else ():
        m = re.match(r"(\w+)\s*=\s*0x([0-9A-Fa-f]{8});\s*(?://\s*(.*))?$", line)
        if m:
            out[int(m[2], 16)] = (m[1], m[3] or "")
    return out


# -- output -----------------------------------------------------------------
class Writer:
    def __init__(self, program, out):
        import rabbitizer
        rabbitizer.config.regNames_vr4300Cop0NamedRegisters = False
        self.rz = rabbitizer
        self.p, self.out = program, out
        self.names = {a: n for a, (n, _) in load_symbols(program.build).items()}
        self.undefined = {}
        self.known = set(program.starts) | program.entries
        self.data_labels = {a for k, a in ((k, program.canon(a)) for k, a in program.refs.values())}
        self.data_labels |= set(program.tables)
        self.stats = dict(instructions=0, word_fallback=0)

    def symbol(self, a):
        """Expression for an address; registers it if nothing in the output defines it."""
        c = self.p.canon(a)
        s = self.p.segment(c)
        code = True
        if c in self.known:
            name = self.names.get(c, f"func_{c:08X}")
        elif c in self.p.labels and s and c < s.text_end and self.p.function(c):
            name = f".L{c:08X}"
        else:
            code = False
            name = self.names.get(c) or HARDWARE.get(c) or f"D_{c:08X}"
            if not s or c & 3 or self.p.function(c) or c >= s.va + len(s.words) * 4:
                self.undefined[name] = c
        value = c - ALIAS if code and s is self.p.boot else c
        return name if value == a else f"({name} {'+' if a > value else '-'} 0x{ALIAS:X})"

    def instruction(self, a, w):
        ins = self.rz.Instruction(w, a)
        if not ins.isValid():
            self.stats["word_fallback"] += 1
            return f".word 0x{w:08X}"
        self.stats["instructions"] += 1
        op, over = w >> 26, None
        b = branch(w, a)
        if b:
            over = self.symbol(b[0] - (ALIAS if b[0] >= BOOT_VA else 0)) if self.p.function(b[0]) else f". + 4 + ({signed(w)} << 2)"
        elif op in (2, 3):
            over = self.symbol(0x10000000 | (w & 0x3FFFFFF) << 2)
        elif a in self.p.refs:
            kind, addr = self.p.refs[a]
            over = f"%{kind}({self.symbol(addr)})".replace("((", "(").replace("))", ")")
        text = ins.disassemble(over).replace("$FpcCsr", "$31")
        if op == 16 and (w >> 21 & 31) in (0, 1, 4, 5):
            text += f"  # {COP0[w >> 11 & 31]}"
        return text

    def write(self):
        shutil.rmtree(self.out, ignore_errors=True)
        order = []
        for s in self.p.segments:
            (self.out / s.name).mkdir(parents=True)
            n = 0
            lines, begin = [], s.va
            items = [(a, b, "func") for a, b in s.funcs] + [(a, b, "data") for a, b in s.islands]
            pos = s.va

            def flush(kind):
                nonlocal lines, begin, n
                if not lines:
                    return
                name = f"{s.name}/{begin:08X}.{kind}.s"
                head = [".set noat", ".set noreorder", ".set gp=64",
                        f'.section .{s.name}_{n:04}, "ax"', ""]
                (self.out / name).write_text("\n".join(head + lines) + "\n")
                order.append((s.name, f".{s.name}_{n:04}", name))
                n += 1
                lines = []

            for a, b, kind in sorted(items):
                lines += self.padding(s, pos, a)
                if kind == "data":
                    flush("text")
                    begin, lines = a, self.data(s, a, b)
                    flush("data")
                    begin = b
                else:
                    lines += self.func(s, a, b)
                    if b - begin >= CHUNK:
                        flush("text")
                        begin = b
                pos = b
            if s.text_end > s.va:
                lines += self.padding(s, pos, s.text_end)
                flush("text")
                begin = s.text_end
            for a in range(begin, s.end, CHUNK):
                lines = self.data(s, a, min(a + CHUNK, s.end))
                begin = a
                flush("data")
        ld = [f"{n} = 0x{a:08X};" for n, a in sorted(self.undefined.items(), key=lambda x: x[1])]
        ld += ["SECTIONS {"]
        for s in self.p.segments:
            secs = [(sec, file) for seg, sec, file in order if seg == s.name]
            parts = [(s.name, s.va, secs)]
            if s is self.p.boot:
                text = [x for x in secs if x[1].endswith(".text.s")]
                parts = [(s.name, s.va - ALIAS, text),
                         (s.name + "_data", s.text_end, [x for x in secs if x not in text])]
            for name, va, inputs in parts:
                ld += [f"  .{name} 0x{va:08X} : {{", *(f"    *({x})" for x, _ in inputs), "  }"]
        ld += ["  /DISCARD/ : { *(*) }", "}"]
        (self.out / "link.ld").write_text("\n".join(ld) + "\n")
        return self.stats

    def padding(self, s, a, b):
        """Alignment between functions: all zero, or it would have been a function."""
        out = []
        for x in range(a, b, 4):
            assert not s.words[x - s.va >> 2]
            out.append(f"    /* {x:08X} 00000000 */  nop  # padding")
        return out

    def func(self, s, a, b):
        name = self.names.get(a, f"func_{a:08X}")
        out = ["", f".globl {name}", f"{name}:"]
        for x in range(a, b, 4):
            if x > a and x in self.known:
                n = self.names.get(x, f"func_{x:08X}")
                out += [f".globl {n}", f"{n}:  # second entry point"]
            elif x > a and x in self.p.labels:
                out += [f".globl .L{x:08X}", f".L{x:08X}:"]
            w = s.words[x - s.va >> 2]
            out.append(f"    /* {x:08X} {w:08X} */  {self.instruction(x, w)}")
        return out

    def data(self, s, a, b):
        out = []
        labels, words = self.data_labels, s.words
        table = {t + 4 * i for t, v in self.p.tables.items() if a - 0x1000 < t < b
                 for i in range(len(v))}
        x = a
        while x < b:
            if x in labels:
                n = self.names.get(x) or f"D_{x:08X}"
                out += [f".globl {n}", f"{n}:"]
                text = self.string(s, x, b)
                if text:
                    out.append(f"    .ascii {text[0]}")
                    x += text[1]
                    continue
            if x + 4 > s.va + 4 * len(words):
                out += [f"    .byte 0x{v:02X}" for v in s.data[x - s.va:]]
                break
            w = words[x - s.va >> 2]
            if x in self.p.pointers or x in table:
                out.append(f"    .word {self.symbol(w)}")
            else:
                out.append(f"    .word 0x{w:08X}")
            x += 4
        return out

    def string(self, s, a, b):
        """Quoted, zero-padded string at a, if there plainly is one."""
        d, i = s.data, a - s.va
        z = d.find(b"\0", i, b - s.va)
        size = (z - i + 4) & ~3
        if z - i < 4 or a + size > b or any(d[z:i + size]) or \
                any(a + k in self.data_labels for k in range(4, size, 4)) or \
                not all(32 <= c < 127 or c in (9, 10, 13) for c in d[i:z]):
            return None
        return '"' + "".join(chr(c) if 32 <= c < 127 and c not in b'"\\' else f"\\{c:03o}"
                             for c in d[i:i + size]) + '"', size


def disassemble(rom, out=None):
    p = Program(rom)
    return p, Writer(p, out or ROOT / "asm" / rom.build).write()


def main(argv=None):
    for path in (argv if argv is not None else sys.argv[1:]) or sorted((ROOT / "roms").glob("*.z64")):
        rom = Rom(path)
        p, st = disassemble(rom)
        print(f"{rom.build}: {len(p.starts)} functions, {st['instructions']} instructions, "
              f"{st['word_fallback']} undecodable words, {len(p.tables)} jump tables, "
              f"{len(p.refs)} %hi/%lo -> asm/{rom.build}/")


if __name__ == "__main__":
    main()
