"""Translate the CPU code of the US ROM to C for the GameCube port (port/README.md).

    python3 -m cbfd.recomp [-o build/gc/gen] [roms/us.z64]

Every function of the boot and game segments becomes one C function with the same meaning. The output holds
translated game code, so it goes to build/ (git-ignored) and must never be committed.

Steps:
 1. Control flow: blocks reachable from the entry, with delay slots folded in. Hand-written functions that jump
    into each other get a copy of the shared code.
 2. Values: a forward pass follows constants, stack addresses and the caller's register values. It finds saves and
    restores of registers, constant addresses, and stack slots that can become C locals.
 3. Registers: whole-program liveness gives each function its parameters and results.
 4. C: one local per general register, one per live range of a floating-point register, typed by its use.
"""
import argparse
import json
import re
import struct
import sys
import time
from collections import Counter, defaultdict
from multiprocessing import get_context
from pathlib import Path

from .disasm import Program, load_symbols, branch, signed, JR_RA
from .rom import ROOT, Rom

# -- registers: 0-31 general, 32-63 floating point, then the special ones, then stack slots kept as C locals ------
HI, LO, CC, FCSR, TMP, WEAK, SLOT0 = 64, 65, 66, 67, 68, 69, 70
AT, V0, V1, A0, A1, A2, A3, SP, RA = 1, 2, 3, 4, 5, 6, 7, 29, 31
F0, F2, F12, F14 = 32, 34, 44, 46
# WEAK: v0 of a function called through a pointer, when no caller is known to use it
GPR = ("zero at v0 v1 a0 a1 a2 a3 t0 t1 t2 t3 t4 t5 t6 t7 s0 s1 s2 s3 s4 s5 s6 s7 t8 t9 k0 k1 gp sp fp ra").split()


def reg_name(r):
    return GPR[r] if r < 32 else f"f{r - 32}" if r < 64 else ("hi", "lo", "cc", "fcsr", "tmp")[r - 64] if r < 69 else f"slot {r - 70}"


def bit(*r):
    m = 0
    for x in r:
        m |= 1 << x
    return m


bits = lambda m: [i for i in range(m.bit_length()) if m >> i & 1]
SAVED = bit(*range(16, 24), 28, 30, *range(52, 64))         # s0-s7, gp, fp, f20-f31
CALLER = bit(*range(1, 16), 24, 25, RA, *range(32, 52), HI, LO, CC)
KEPT = SAVED | bit(RA)
ARGS = (A0, A1, A2, A3)
STD_IN = bit(*ARGS, F12, F14)
STD_OUT = bit(V0, V1, F0, F2)
INDIRECT_OUT = bit(V0)       # results that callers through a pointer use
ENTRY_FCSR = 0x01000800     # osCreateThread: flush to zero, invalid operation traps

# Functions the general rules cannot express
# task_native_fixed_multiply and _divide return 64 bits in v0, but task_run stores only the low word (0x150AE00C)
NARROW_OK = {0x150AE1C0, 0x150AE1DC}
TASK_RUN, TASK_EXIT = 0x150ADAF0, 0x150AE280                # task_exit unwinds the stack to task_run's caller
BOOT_VARS = 0x80000300, 0x80000320                          # moved to rt_boot_vars
LOW_END = 0x80003100                                        # GameCube system area below this


# -- decoder --------------------------------------------------------------------------------------------------------
class Ins:
    """One operation. d, s, t: registers (None if unused). so: stack offset from the entry sp. ca: constant address.
    val: constant result."""
    __slots__ = "pc op d s t imm defs uses so ca val out spo web tab".split()

    def __init__(self, pc, op, d=None, s=None, t=None, imm=0, defs=0, uses=0):
        self.pc, self.op, self.d, self.s, self.t, self.imm = pc, op, d, s, t, imm
        self.defs, self.uses = defs, uses
        self.so = self.ca = self.val = self.spo = self.web = self.tab = None
        self.out = 0

    def __repr__(self):
        n = lambda r: None if r is None else GPR[r] if r < 32 else f"f{r - 32}" if r < 64 else r
        return f"{self.pc:08X} {self.op} {n(self.d)} {n(self.s)} {n(self.t)} {self.imm if type(self.imm) is str else hex(self.imm or 0)} so={self.so} ca={self.ca}"


SPECIAL = {0: "sll", 2: "srl", 3: "sra", 4: "sllv", 6: "srlv", 7: "srav", 8: "jr", 9: "jalr", 12: "syscall", 13: "break",
           15: "nop", 16: "mfhi", 17: "mthi", 18: "mflo", 19: "mtlo", 20: "dsllv", 22: "dsrlv", 23: "dsrav", 24: "mult",
           25: "multu", 26: "div", 27: "divu", 28: "dmult", 29: "dmultu", 30: "ddiv", 31: "ddivu", 32: "addu", 33: "addu",
           34: "subu", 35: "subu", 36: "and", 37: "or", 38: "xor", 39: "nor", 42: "slt", 43: "sltu", 44: "daddu",
           45: "daddu", 46: "dsubu", 47: "dsubu", 56: "dsll", 58: "dsrl", 59: "dsra", 60: "dsll32", 62: "dsrl32",
           63: "dsra32"}
IMMOP = {8: "addiu", 9: "addiu", 10: "slti", 11: "sltiu", 12: "andi", 13: "ori", 14: "xori", 15: "lui", 24: "daddiu",
         25: "daddiu"}
LOAD = {26: "ldl", 27: "ldr", 32: "lb", 33: "lh", 34: "lwl", 35: "lw", 36: "lbu", 37: "lhu", 38: "lwr", 39: "lwu",
        55: "ld"}
STORE = {40: "sb", 41: "sh", 42: "swl", 43: "sw", 44: "sdl", 45: "sdr", 46: "swr", 63: "sd"}
FLOAD, FSTORE = {49: "lwc1", 53: "ldc1"}, {57: "swc1", 61: "sdc1"}
FOP = {0: "add", 1: "sub", 2: "mul", 3: "div", 4: "sqrt", 5: "abs", 6: "mov", 7: "neg", 12: "round.w", 13: "trunc.w",
       14: "ceil.w", 15: "floor.w", 32: "cvt.s", 33: "cvt.d", 36: "cvt.w", 37: "cvt.l", 9: "trunc.l"}
COND = "f un eq ueq olt ult ole ule sf ngle seq ngl lt nge le ngt".split()
SIZE = dict(lb=1, lbu=1, sb=1, lh=2, lhu=2, sh=2, lw=4, lwu=4, sw=4, lwc1=4, swc1=4, ld=8, sd=8, ldc1=8, sdc1=8,
            ulw=4, usw=4, uld=8, usd=8, lwl=4, lwr=4, swl=4, swr=4, ldl=8, ldr=8, sdl=8, sdr=8)
LOADS = {"lb", "lbu", "lh", "lhu", "lw", "lwu", "lwc1", "ld", "ldc1", "ulw", "uld", "lwl", "lwr", "ldl", "ldr"}
STORES = {"sb", "sh", "sw", "swc1", "sd", "sdc1", "usw", "usd", "swl", "swr", "sdl", "sdr"}
WIDE = {"dsllv", "dsrlv", "dsrav", "dmult", "dmultu", "ddiv", "ddivu", "daddu", "dsubu", "dsll", "dsrl", "dsra", "dsll32",
        "dsrl32", "dsra32", "daddiu", "ld", "sd", "ldl", "ldr", "sdl", "sdr", "uld", "usd", "dmtc1", "dmfc1", "lwu"}
EFFECT = STORES | {"call", "icall", "trap", "cop0", "break", "hook"}
_cache = {}


def decode(w):
    """(op, d, s, t, imm, defs, uses) of a word, or None for a no-op."""
    try:
        return _cache[w]
    except KeyError:
        r = _cache[w] = _decode(w)
        return r


def _decode(w):
    op, rs, rt, rd, sa, fn = w >> 26, w >> 21 & 31, w >> 16 & 31, w >> 11 & 31, w >> 6 & 31, w & 63
    G = lambda *r: bit(*r) & ~1                     # register zero is never defined or used
    if op == 0:
        n = SPECIAL.get(fn)
        if n in (None, "nop"):
            return None if n else ("cop0", None, None, None, w, 0, 0)
        if n in ("sll", "srl", "sra", "dsll", "dsrl", "dsra", "dsll32", "dsrl32", "dsra32"):
            if not rd:
                return None
            if not rt:
                return "li", rd, None, None, 0, G(rd), 0
            if n[-2:] == "32":
                n, sa = n[:-2], sa + 32
            if not sa and n[0] != "d":
                return ("move" if n == "sll" else n), rd, rt, None, 0, G(rd), G(rt)
            return n, rd, rt, None, sa, G(rd), G(rt)
        if n in ("sllv", "srlv", "srav", "dsllv", "dsrlv", "dsrav"):
            return (n, rd, rt, rs, 0, G(rd), G(rs, rt)) if rd else None
        if n in ("mult", "multu", "div", "divu", "dmult", "dmultu", "ddiv", "ddivu"):
            return n, None, rs, rt, 0, bit(HI, LO), G(rs, rt)
        if n in ("mfhi", "mflo"):
            return ("move", rd, HI if n == "mfhi" else LO, None, 0, G(rd), bit(HI if n == "mfhi" else LO)) if rd else None
        if n in ("mthi", "mtlo"):
            return "move", HI if n == "mthi" else LO, rs, None, 0, bit(HI if n == "mthi" else LO), G(rs)
        if n in ("jr", "jalr", "syscall"):
            return n, rd, rs, None, 0, 0, G(rs)
        if n == "break":
            return n, None, None, None, w >> 16 & 0x3FF, 0, 0
        if not rd:
            return None
        if n in ("addu", "or", "daddu", "xor") and not (rs and rt):
            r = rs or rt
            if not r:
                return "li", rd, None, None, 0, G(rd), 0
            return "move", rd, r, None, 0, G(rd), G(r)
        if n in ("subu", "dsubu") and not rt:
            return "move", rd, rs, None, 0, G(rd), G(rs)
        return n, rd, rs, rt, 0, G(rd), G(rs, rt)
    if op in IMMOP:
        n = IMMOP[op]
        if not rt:
            return None
        if n == "lui":
            return "li", rt, None, None, (w & 0xFFFF) << 16, G(rt), 0
        imm = w & 0xFFFF if n in ("andi", "ori", "xori") else signed(w)
        if not rs and n in ("addiu", "ori", "xori", "daddiu"):
            return "li", rt, None, None, imm & 0xFFFFFFFF, G(rt), 0
        if not imm and n in ("addiu", "ori", "xori"):
            return "move", rt, rs, None, 0, G(rt), G(rs)
        return n, rt, rs, None, imm, G(rt), G(rs)
    if op in LOAD:
        n = LOAD[op]
        return n, rt, rs, None, signed(w), G(rt), G(rs) | (G(rt) if n in ("lwl", "lwr", "ldl", "ldr") else 0)
    if op in STORE:
        return STORE[op], None, rs, rt, signed(w), 0, G(rs, rt)
    if op in FLOAD:
        return FLOAD[op], rt + 32, rs, None, signed(w), bit(rt + 32), G(rs)
    if op in FSTORE:
        return FSTORE[op], None, rs, rt + 32, signed(w), 0, G(rs) | bit(rt + 32)
    if op == 17:
        if rs in (0, 1):
            return ("mfc1", "dmfc1")[rs], rt, rd + 32, None, 0, G(rt), bit(rd + 32)
        if rs in (4, 5):
            return ("mtc1", "dmtc1")[rs - 4], rd + 32, rt, None, 0, bit(rd + 32), G(rt)
        if rs == 2:
            return "move", rt, FCSR, None, 0, G(rt), bit(FCSR)
        if rs == 6:
            return "move", FCSR, rt, None, 0, bit(FCSR), G(rt)
        if rs in (16, 17, 20):
            f = {16: "s", 17: "d", 20: "w"}[rs]
            d, s, t = sa + 32, rd + 32, rt + 32
            if fn >= 48:
                return f"c.{COND[fn - 48]}.{f}", CC, s, t, 0, bit(CC), bit(s, t)
            n = f"{FOP[fn]}.{f}"
            if fn < 4:
                return n, d, s, t, 0, bit(d), bit(s, t)
            if FOP[fn] in ("cvt.w", "trunc.w", "floor.w", "ceil.w", "round.w"):
                rm = FOP[fn] == "cvt.w"
                return n, d, s, None, 0, bit(d, FCSR) if rm else bit(d), bit(s, FCSR) if rm else bit(s)
            return n, d, s, None, 0, bit(d), bit(s)
    if op == 47:
        return "cop0", None, rs, None, w, 0, G(rs)
    if op == 16:
        return "cop0", None, None, None, w, G(rt) if rs == 0 else 0, G(rt) if rs == 4 else 0
    return "cop0", None, None, None, w, 0, 0


class Block:
    __slots__ = "key ins term live succ".split()

    def __init__(self, key):
        self.key, self.ins, self.term, self.live, self.succ = key, [], None, 0, ()


class Fn:
    def __init__(self, addr, name):
        self.addr, self.name = addr, name
        self.blocks = {}
        self.targets = {}           # address of a `jr` -> list of targets (0: none)
        self.codeptrs = set()       # code addresses built as constants, used as return addresses
        self.expose = set()
        self.clob = self.preserved = 0
        self.live_in = self.live_out = 0
        self.notes = []
        self.argmax = 0             # bytes of stack arguments read
        self.dropped = []           # stores to the stack that nothing reads
        self.slots = {}
        self.taken = self.weak = False
        self.wide = False


# -- whole program ----------------------------------------------------------------------------------------------------
class Recompiler:
    plain = False       # True: keep every stack access and no stack values, to find out if that part has an error

    def __init__(self, rom, hle=None, patches=None):
        self.rom = rom
        self.p = p = Program(rom)
        self.names = {a: n for a, (n, _) in load_symbols(rom.build).items()}
        self.by_name = {n: a for a, n in self.names.items()}
        self.log = []
        self.patched = {}
        for a, w in (patches or {}).items():
            s = p.segment(a)
            self.patched[a] = w
            s.words[a - s.va >> 2] = w
        self.hle, self.hooks, self.exports = {}, set(), set()
        for name, sig in (hle or {}).items():
            a = self.by_name.get(name)
            if a is None:
                self.log.append(f"hle.def: no function named {name}")
            elif sig == "hook":
                self.hooks.add(a)
            elif sig == "call":         # the runtime calls it with rc_call
                self.exports.add(a)
            else:
                self.hle[a] = None if sig == "drop" else tuple(sig.split(":"))
        self.segs = [s for s in p.segments[:2]]
        self.starts = [a for s in self.segs for a, _ in s.funcs]
        self.called = p.called | set(p.pointers.values()) | self.exports
        self.ends = p.ends
        self.fns = {}

    def in_text(self, a):
        return any(s.va <= a < s.text_end for s in self.segs) and \
            not any(x <= a < y for s in self.segs for x, y in s.islands)

    # -- 1. control flow ----------------------------------------------------
    def build(self, f):
        """Blocks of f: decode everything reachable from its entry."""
        p, word = self.p, self.p.word
        leaders, seen, work = {f.addr}, set(), [f.addr, *f.codeptrs]
        leaders |= f.codeptrs
        likely = set()

        def go(t):
            leaders.add(t)
            if t not in seen:
                work.append(t)

        def inline(t):
            """True if a jump to t stays in this function."""
            return t == f.addr or t not in self.called

        while work:
            a = work.pop()
            while a not in seen:
                if not self.in_text(a):
                    f.notes.append(f"runs into data at {a:08X}")
                    break
                seen.add(a)
                w = word(a)
                b = branch(w, a)
                op = w >> 26
                if b:
                    if op in (20, 21, 22, 23) or op in (1, 17) and w >> 17 & 1:
                        likely.add(a)
                    if inline(b[0]):
                        go(b[0])
                    if b[1]:
                        break
                    leaders.add(a + 8)
                    a += 8
                    continue
                if op == 2:
                    t = p.jump_target(w, a)
                    if inline(t):
                        go(t)
                    elif a in f.targets:            # `j F` with ra = a constant: a call
                        go(f.targets[a][0])
                    break
                if w & 0xFC1FFFFF == 8:
                    for t in f.targets.get(a, ()):
                        if t:
                            go(t)
                    break
                if op == 3 or w & 0xFC1F003F == 9:
                    a += 8
                    continue
                if w == 0x42000018:
                    break
                a += 4
        f.seen = seen
        # second pass: build
        f.blocks = {}
        todo = sorted(leaders)
        for k in todo:
            if self.in_text(k):
                self._block(f, k, leaders, inline)
        return f

    def _ins(self, a, out):
        x = decode(self.p.word(a))
        if x:
            out.append(Ins(a, *x))

    def _block(self, f, key, leaders, inline):
        p, word = self.p, self.p.word
        b = f.blocks[key] = Block(key)
        ins, a = b.ins, key
        if key == f.addr and f.addr in self.hooks:
            ins.append(Ins(key, "hook", uses=bit(*ARGS)))
        while True:
            if a != key and a in leaders:
                b.term = ("goto", a)
                return
            if not self.in_text(a):
                b.term = ("trap",)
                return
            w = word(a)
            op = w >> 26
            br = branch(w, a)
            if br:
                t, always = br
                likely = op in (20, 21, 22, 23) or op in (1, 17) and w >> 17 & 1
                delay = []
                self._ins(a + 4, delay)
                rs, rt = w >> 21 & 31, w >> 16 & 31
                target = t if inline(t) else ("T", t)
                if op == 17:
                    cond = ("cc", CC, None) if w >> 16 & 1 else ("ncc", CC, None)
                elif op == 1:
                    cond = ("gez" if rt & 1 else "ltz", rs, None)
                elif op in (6, 22):
                    cond = ("lez", rs, None)
                elif op in (7, 23):
                    cond = ("gtz", rs, None)
                else:
                    cond = ("eq" if op in (4, 20) else "ne", rs, rt)
                    if not rs:
                        cond = cond[0], rt, 0
                if always:
                    ins += delay
                    b.term = ("goto", target) if target == t else ("tail", t)
                    if target != t:
                        self._tail(f, b, a, t)
                    return
                if likely:
                    if delay or target != t:
                        k = a | 1
                        e = f.blocks[k] = Block(k)
                        e.ins = delay
                        e.term = ("goto", t)
                        if target != t:
                            self._tail(f, e, a, t)
                        target = k
                else:
                    if target != t:
                        k = a | 1
                        e = f.blocks[k] = Block(k)
                        self._tail(f, e, a, t)
                        target = k
                    if delay and delay[0].defs & bit(cond[1], cond[2] or 0) & ~1:
                        ins.append(Ins(a, "cond", TMP, cond[1], cond[2], cond[0], bit(TMP), bit(cond[1], cond[2] or 0) & ~1))
                        cond = ("ne", TMP, 0)
                    ins += delay
                if cond[2] is not None and cond[0] in ("eq", "ne") and cond[1] == cond[2]:
                    b.term = ("goto", target if cond[0] == "eq" else a + 8)
                    return
                b.term = ("br", cond, target, a + 8)
                return
            if op in (2, 3) or op == 0 and w & 63 in (8, 9) and not w & 0x7C0:
                delay = []
                self._ins(a + 4, delay)
                reg = w >> 21 & 31
                if op == 0 and delay and delay[0].defs >> reg & 1:
                    ins.append(Ins(a, "move", TMP, reg, None, 0, bit(TMP), bit(reg)))
                    reg = TMP
                ins += delay
                if op == 3:
                    ins.append(Ins(a, "call", imm=p.jump_target(w, a)))
                    a += 8
                    continue
                if op == 2:
                    t = p.jump_target(w, a)
                    if inline(t):
                        b.term = ("goto", t)
                    elif a in f.targets:
                        ins.append(Ins(a, "call", imm=t))
                        b.term = ("goto", f.targets[a][0])
                    else:
                        self._tail(f, b, a, t)
                    return
                if w & 63 == 9:
                    ins.append(Ins(a, "icall", s=reg, uses=bit(reg)))
                    a += 8
                    continue
                b.term = ("jr", reg, a)
                return
            if w == 0x42000018:
                ins.append(Ins(a, "cop0", imm=w))
                b.term = ("trap",)
                return
            self._ins(a, ins)
            a += 4

    def _tail(self, f, b, a, t):
        b.ins.append(Ins(a, "call", imm=t))
        b.term = ("ret", a, True)

    # -- 2. values ----------------------------------------------------------
    def pair_unaligned(self, f):
        """lwl/lwr and similar pairs become one access."""
        kinds = {"lwl": ("lwr", 3, "ulw"), "swl": ("swr", 3, "usw"), "ldl": ("ldr", 7, "uld"), "sdl": ("sdr", 7, "usd")}
        kinds.update({v[0]: (k, -v[1], v[2]) for k, v in list(kinds.items())})
        for b in f.blocks.values():
            ins = b.ins
            if not any(i.op in kinds for i in ins):
                continue
            i = 0
            while i < len(ins):
                x = ins[i]
                if x.op in kinds:
                    other, delta, new = kinds[x.op]
                    r = x.d if x.d is not None else x.t
                    for j in range(i + 1, min(i + 12, len(ins))):
                        y = ins[j]
                        ry = y.d if y.d is not None else y.t
                        if y.op == other and y.s == x.s and ry == r and y.imm == x.imm + delta:
                            z = Ins(y.pc, new, x.d, x.s, x.t, min(x.imm, y.imm), y.defs, bit(x.s) | (0 if x.d is not None else bit(r) & ~1))
                            ins[j] = z
                            del ins[i]
                            i -= 1
                            break
                        if (y.defs | y.uses) & bit(r) & ~1 or y.defs >> x.s & 1 or y.op in ("call", "icall") \
                                or y.op in STORES and y.op not in kinds:
                            break
                i += 1

    def values(self, f):
        """Forward pass. Returns a list of unresolved `jr` (address, value)."""
        blocks = f.blocks
        entry = {r: ("E", r) for r in range(1, 68)}
        entry[SP] = ("S", 0)
        entry[FCSR] = ("RM", 0)
        states = {f.addr: entry}
        work = [f.addr]
        for k in f.codeptrs:
            if k in blocks:
                states.setdefault(k, None)
        while work:
            k = work.pop()
            st = dict(states[k])
            b = blocks[k]
            for i in b.ins:
                self._step(f, i, st, False)
            for t in self._succ(f, b):
                old = states.get(t)
                if old is None:
                    states[t] = st if t not in states or True else {}
                    states[t] = dict(st)
                    work.append(t)
                else:
                    new = {r: v for r, v in old.items() if st.get(r) == v}
                    if len(new) != len(old):
                        states[t] = new
                        if t not in work:
                            work.append(t)
        # final pass: record
        f.expose = set()
        f.restores = set()
        f.stores_sp = []
        pres = None
        changed = 0
        open_jr = []
        dead = [k for k in blocks if states.get(k) is None]
        for k in dead:
            del blocks[k]
        f.rets = 0
        for k, b in blocks.items():
            st = dict(states[k])
            for i in b.ins:
                self._step(f, i, st, True)
                if i.op == "call":
                    changed |= self.clobbers(i.imm)
                elif i.op == "icall":
                    changed |= CALLER
                else:
                    changed |= i.defs
            t = b.term
            if t[0] == "jr":
                v = st.get(t[1])
                if t[2] in f.targets:
                    b.term = self._switch(f, b, t, v)
                elif type(v) is tuple and v[0] == "E" and v[1] < 32:
                    if v[1] != RA:
                        f.notes.append(f"returns through {GPR[v[1]]}")
                        f.retreg = v[1]
                    b.term = t = ("ret", t[2], False)
                else:
                    open_jr.append((t[2], v))
            if t[0] == "ret":
                f.rets += 1
                if st.get(SP) != ("S", 0) and not t[2]:
                    f.notes.append(f"sp at return {t[1]:08X}: {st.get(SP)}")
                same = 0
                for r in range(1, 64):
                    if st.get(r) == ("E", r):
                        same |= 1 << r
                pres = same if pres is None else pres & same
            for t in self._succ(f, b):
                nx = states[t]
                for r, v in st.items():
                    if type(v) is tuple and v[0] in ("S", "SI") and r != SP and r < 0x1000 and nx.get(r) != v:
                        f.expose.add(v[1])
        f.preserved = (pres if pres is not None else -1 & (1 << 64) - 1) | bit(SP)
        f.clob = changed & ~f.preserved & ~bit(SP, FCSR, TMP) & (1 << 67) - 1
        return open_jr

    def _switch(self, f, b, t, v):
        """`jr` with known targets."""
        targets = f.targets[t[2]]
        if type(v) is tuple and v[0] == "TL":
            load = v[2]
            for i in b.ins:
                if i is load and load.op == "lw":
                    if not any(j.uses >> load.d & 1 for j in b.ins[b.ins.index(load) + 1:] if not (j.op == "move" and j.d == TMP)):
                        load.op, load.imm = "tableindex", load.imm
                        load.val = v[1]
                        return ("switch", t[1], targets, t[2])
        return ("cjump", t[1], targets, t[2])

    def _succ(self, f, b):
        t = b.term
        k = t[0]
        if k == "goto":
            return (t[1],)
        if k == "br":
            return (t[2], t[3])
        if k in ("switch", "cjump"):
            return tuple(dict.fromkeys(x for x in t[2] if x))
        if k == "jr":
            return tuple(dict.fromkeys(x for x in f.targets.get(t[2], ()) if x))
        return ()

    def clobbers(self, a):
        g = self.fns.get(a)
        if g is None or not g.clob and not g.preserved:
            return CALLER
        return g.clob

    def _step(self, f, i, st, final):
        """Transfer function of the value pass."""
        op, d, s = i.op, i.d, i.s
        v = None
        if final:
            v = st.get(SP)
            i.spo = v[1] if type(v) is tuple and v[0] == "S" else None
            v = None
        if op == "li":
            v = i.imm
        elif op in ("move", "mtc1", "mfc1"):
            v = st.get(s) if s else 0
            if d == FCSR:
                v = ("RM", v & 3) if type(v) is int else v if type(v) is tuple and v[0] == "RM" else None
        elif op == "addiu" or op == "ori":
            v = st.get(s)
            if type(v) is int:
                v = (v + i.imm if op == "addiu" else v | i.imm) & 0xFFFFFFFF
            elif type(v) is tuple and v[0] in ("S", "SI", "T") and op == "addiu":
                v = (v[0], v[1] + i.imm if v[0] != "T" else v[1] + i.imm & 0xFFFFFFFF)
            else:
                v = None
        elif op in ("addu", "subu"):
            x, y = st.get(s) if s else 0, st.get(i.t) if i.t else 0
            if op == "subu":
                if type(y) is int:
                    y = -y & 0xFFFFFFFF
                elif type(x) is int and type(y) is not int:
                    x = None
                elif type(y) is tuple and y[0] in ("S", "SI"):
                    if final:
                        f.expose.add(y[1])
                    y = None
            if type(x) is int and type(y) is int:
                v = x + y & 0xFFFFFFFF
            else:
                if type(x) is int or type(y) is tuple and y[0] in ("S", "SI"):
                    x, y = y, x
                if type(x) is tuple and x[0] in ("S", "SI"):
                    if type(y) is int:
                        v = (x[0], x[1] + (y - (y >> 31 << 32)))
                    else:
                        v = ("SI", x[1])
                        if type(y) is tuple and y[0] in ("S", "SI") and final:
                            f.expose.add(y[1])
                elif type(y) is int and (0x80000000 <= y < 0x80400000 or 0x15000000 <= y < 0x15200000):
                    v = ("T", y) if not (type(x) is tuple and x[0] == "T") else None
        elif op in SIZE:
            base = st.get(s) if s else 0
            if final:
                i.so = i.ca = None
            if type(base) is int:
                if final:
                    i.ca = base + i.imm & 0xFFFFFFFF
                    if d is None or not i.defs & i.uses:
                        i.uses = i.uses & ~(bit(s) if s != i.t or d is not None else 0) if s else i.uses
                    if s and s == i.t and d is None:
                        pass
            elif type(base) is tuple and base[0] == "S":
                o = base[1] + i.imm
                if final:
                    i.so = o
                    if s != SP and s != i.t and i.spo is not None:
                        i.uses &= ~bit(s)
                n = SIZE[op]
                k = (0x100000 if n < 8 else 0x200000) + o
                if op in STORES:
                    for q in range(o - 7, o + n):
                        st.pop(0x200000 + q, None)
                        if q > o - 4:
                            st.pop(0x100000 + q, None)
                    if op in ("sw", "swc1", "sd", "sdc1"):
                        x = st.get(i.t) if i.t else 0
                        if x is not None:
                            st[k] = x
                elif op in ("lw", "lwc1", "ld", "ldc1"):
                    v = st.get(k)
                    if d == SP:         # anim_decode_frame saves the stack pointer in its own frame
                        v = st.get(SP)
                    elif self.plain and not (type(v) is tuple and v[0] == "E" and KEPT >> v[1] & 1):
                        v = None
            elif type(base) is tuple and base[0] == "SI" and final:
                f.expose.add(base[1] + i.imm)
            elif type(base) is tuple and base[0] == "T" and op == "lw":
                v = ("TL", base[1] + i.imm & 0xFFFFFFFF, i)
            if op in STORES and type(base) is not int and not (type(base) is tuple and base[0] in ("S", "T")):
                self._forget(st)
            if final and v is not None:
                i.val = v if type(v) is tuple and v[0] == "E" else None
                if i.val and i.val[1] == d and i.so is not None:
                    f.restores.add((i.so, SIZE[op]))
            if final and op in STORES:
                x = st.get(i.t) if i.t else None
                i.val = x if type(x) is tuple and x[0] == "E" else None
                if type(x) is tuple and x[0] in ("S", "SI"):
                    f.expose.add(x[1])
                    f.stores_sp.append(i)
        elif op == "call" or op == "icall":
            clob = self.clobbers(i.imm) if op == "call" else CALLER
            if final:
                hand = op == "call" and self.special(i.imm)
                for r in range(1, 32) if hand else range(4, 16):
                    x = st.get(r) if r != SP else None
                    if type(x) is tuple and x[0] in ("S", "SI"):
                        f.expose.add(x[1])
                x = st.get(SP)
                i.so = x[1] if type(x) is tuple and x[0] == "S" else None
                if op == "icall":
                    x = st.get(s)
                    i.val = x if type(x) is int else None
                    if type(x) is tuple and x[0] == "TL":
                        i.tab = self.pointer_table(x[1])
                i.ca = st.get(8)
            for r in bits(clob):
                st.pop(r, None)
            st.pop(RA, None)
            self._forget(st)
            return
        elif op == "and" or op == "andi":
            x = st.get(s)
            if type(x) is int and op == "andi":
                v = x & i.imm
            if final:
                for r in (s, i.t):
                    x = st.get(r) if r else None
                    if type(x) is tuple and x[0] in ("S", "SI"):
                        f.expose.add(x[1])
        elif op.startswith("cvt.w"):
            if final:
                x = st.get(FCSR)
                i.val = x[1] if x else None
                if x:
                    i.uses &= ~bit(FCSR)
        elif final and i.uses & ~bit(SP):
            for r in (s, i.t):
                x = st.get(r) if r else None
                if type(x) is tuple and x[0] in ("S", "SI"):
                    f.expose.add(x[1])
        if d is not None and d:
            if v is None:
                st.pop(d, None)
            else:
                st[d] = v
            if final and type(v) is int and op != "tableindex" and d < 32 and op not in ("lw", "lwc1", "ld", "ldc1"):
                i.val = v
                i.uses = 0

    @staticmethod
    def _forget(st):
        """A call or a store through an unknown pointer can change every stack slot but the saved registers."""
        for k in [k for k, v in st.items() if k >= 0x1000 and not (type(v) is tuple and v[0] == "E" and KEPT >> v[1] & 1)]:
            del st[k]

    def pointer_table(self, t):
        """Functions in the table of pointers at t."""
        out = []
        while True:
            w = self.p.word(t)
            if w is None or w and self.p.canon(w) not in self.called:
                return out
            if w:
                out.append(self.p.canon(w))
            t += 4

    def analyse(self, f):
        """Control flow and values, repeated until every `jr` is resolved."""
        for _ in range(12):
            self.build(f)
            self.pair_unaligned(f)
            open_jr = self.values(f)
            again = False
            for a, v in open_jr:
                t = self.jr_targets(f, a, v)
                if t:
                    f.targets[a] = t
                    again = True
                else:
                    f.notes.append(f"jr at {a:08X} not resolved: {v}")
            # `j F` with ra = constant is a call that continues at the constant
            for b in f.blocks.values():
                if b.term[0] == "ret" and b.term[2]:
                    ra = self.reg_before(b, RA)
                    if ra and b.term[1] not in f.targets:
                        f.targets[b.term[1]] = [ra]
                        again = True
            if f.codeptrs:
                new = self.code_constants(f)
                if not new <= f.codeptrs:
                    f.codeptrs |= new
                    for a in f.open:
                        f.targets[a] = sorted(f.codeptrs)
                    again = True
            if not again:
                break
        else:
            f.notes.append("control flow did not settle")
        f.wide = any(i.op in WIDE or i.op.startswith("dm") for b in f.blocks.values() for i in b.ins)

    def reg_before(self, b, r):
        for i in reversed(b.ins[:-1]):
            if i.d == r:
                return i.val if type(i.val) is int and self.in_text(i.val) else None
        return None

    def code_constants(self, f):
        """Addresses inside this function's code that it builds as constants."""
        out = set()
        for b in f.blocks.values():
            for i in b.ins:
                if type(i.val) is int and i.op == "addiu" and self.in_text(i.val) and i.val not in self.called and not i.val & 3:
                    out.add(i.val)
        return out

    open = ()

    def jr_targets(self, f, a, v):
        if type(v) is tuple and v[0] == "TL":
            # the bound in front of the jump is not reliable: read on while the words point into this function
            out, t = [], v[1]
            here = self.p.function(a)
            while t == v[1] or t not in self.p.tables:
                w = self.p.word(t)
                w = w and self.p.canon(w)
                if w is None or w and not (here <= w < self.ends[here]) or not w and out:
                    break
                out.append(w)
                t += 4
            if any(out):
                return out
        c = self.code_constants(f)
        if type(v) is int and self.in_text(v) and v not in c:
            return [v]                  # else: a return address, and more code with others may still be found
        if c:
            f.codeptrs = c
            f.open = getattr(f, "open", set()) | {a}
            return sorted(c)
        return None

    # -- driver -------------------------------------------------------------
    def discover(self):
        """The functions to translate, and entries that only data points to."""
        p = self.p
        extra = set()
        table_words = {t + 4 * i for t, v in p.tables.items() for i in range(len(v))}
        known = set(self.starts)
        for s in p.segments[:3]:
            for i in range(s.text_end - s.va >> 2 if s.name != "game_data" else 0, len(s.words)):
                w = s.words[i]
                a = s.va + 4 * i
                if w >> 24 in (0x10, 0x15, 0x80) and a not in table_words and not w & 3:
                    c = p.canon(w)
                    if c not in known and self.in_text(c) and self.in_text(c - 8):
                        j = p.word(c - 8)           # an entry follows the end of other code
                        b = branch(j, c - 8)
                        if j & 0xFC1FFFFF == 8 or j >> 26 == 2 or b and b[1]:
                            extra.add(c)
        extra -= {t for f in self.fns.values() for v in f.targets.values() for t in v}
        return extra

    def order(self, addrs):
        """Call graph order, callees first (iterative Tarjan)."""
        p, done, out = self.p, {}, []
        for root in addrs:
            if root in done:
                continue
            stack = [(root, iter(self.calls(root)))]
            done[root] = 1
            while stack:
                a, it = stack[-1]
                for t in it:
                    if t not in done:
                        done[t] = 1
                        stack.append((t, iter(self.calls(t))))
                        break
                else:
                    out.append(a)
                    stack.pop()
        return out

    def calls(self, a):
        p, out = self.p, []
        for x in range(a, self.ends.get(a, a), 4):
            w = p.word(x)
            if w >> 26 in (2, 3):
                t = p.jump_target(w, x)
                if t in self.ends and t not in self.hle:
                    out.append(t)
        return out

    def run(self):
        # pieces that are only jumped into, and functions nothing refers to, are not translated on their own
        used = self.called | {self.p.canon(a) for _, a in self.p.refs.values()} | {TASK_EXIT}
        self.unused = [a for a in self.starts if a not in used]
        order = self.order([a for a in self.starts if a not in self.hle and a in used])
        for a in order:
            f = self.fns[a] = Fn(a, self.names.get(a, f"func_{a:08X}"))
            self.analyse(f)
        self.sequence = list(order)
        for a in sorted(self.discover()):
            f = self.fns[a] = Fn(a, f"entry_{a:08X}")
            f.taken = True
            self.analyse(f)
            self.sequence.append(a)

    # -- 3. registers -------------------------------------------------------
    def hle_uses(self, a):
        """(registers, stack bytes) that a replaced function reads."""
        sig = self.hle[a]
        if sig is None:
            return 0, 0
        regs, words, ints = 0, 0, False
        for c in sig[1]:
            if c == "v":
                break
            if c in "ld":
                words += words & 1
            if c in "fd" and not ints and words < 4:
                regs |= bit(F12 if not regs else F14)
            else:
                ints = True
                for w in range(words, words + (2 if c in "ld" else 1)):
                    if w < 4:
                        regs |= bit(A0 + w)
            words += 2 if c in "ld" else 1
        return regs, max(0, 4 * words) if words > 4 else 0

    def callee(self, a, f=None):
        """(uses, kills, stack bytes read) of a direct call, by the function f. Compiled C can only pass something in the
        argument registers; other registers that an assembly function reads hold nothing useful then."""
        if a in self.hle:
            u, n = self.hle_uses(a)
            return u, CALLER, n
        g = self.fns.get(a)
        if g is None:
            return 0, CALLER, 0
        u = g.live_in if g.done else STD_IN
        return u & STD_IN if f and not self.special(f.addr) else u, g.clob if g.done else CALLER, g.argmax

    def icall_args(self, f):
        """Argument registers that can hold an argument at each indirect call: not killed by a call since they were set."""
        if not any(i.op == "icall" for b in f.blocks.values() for i in b.ins):
            return
        state, work = {f.addr: STD_IN}, [f.addr]
        while work:
            k = work.pop()
            m = state[k]
            for i in f.blocks[k].ins:
                if i.op in ("call", "icall"):
                    if i.op == "icall":
                        i.uses = bit(i.s) | m
                    m = 0
                else:
                    m |= i.defs & STD_IN
            for t in self._succ(f, f.blocks[k]):
                new = state.get(t, -1) & m
                if new != state.get(t):
                    state[t] = new
                    work.append(t)

    def liveness(self, f, ret):
        """Live registers at the start of each block; ret: live at returns. Returns the demand on callees."""
        blocks = f.blocks
        for b in blocks.values():
            b.succ = self._succ(f, b)
            b.live = 0
        preds = defaultdict(list)
        for k, b in blocks.items():
            for t in b.succ:
                preds[t].append(k)
        demand = {}
        work = sorted(blocks)
        inwork = set(work)
        while work:
            k = work.pop()
            inwork.discard(k)
            b = blocks[k]
            live = self.live_end(f, b, ret)
            for i in reversed(b.ins):
                if i.op == "call":
                    u, c, _ = self.callee(i.imm, f)
                    if c & 4:
                        c |= 1 << WEAK
                    demand[i.imm] = demand.get(i.imm, 0) | live & c
                    live = live & ~c | u
                elif i.op == "icall":
                    m = live & CALLER
                    if i.tab and m & bit(F0):       # a table of functions that return a float
                        for t in i.tab:
                            demand[t] = demand.get(t, 0) | bit(F0)
                        m &= ~bit(F0, V0)
                    demand[0] = demand.get(0, 0) | m
                    live = live & ~(CALLER | 1 << WEAK) | i.uses
                else:
                    d = i.defs
                    live = live & ~(d | 1 << WEAK if d & 4 else d) | i.uses
            if live != b.live:
                b.live = live
                for q in preds[k]:
                    if q not in inwork:
                        inwork.add(q)
                        work.append(q)
        return demand

    def live_end(self, f, b, ret):
        t = b.term
        live = 0
        for x in b.succ:
            live |= f.blocks[x].live
        if t[0] == "ret":
            live |= ret | bit(SP)       # the caller goes on with its own stack pointer
        elif t[0] == "br":
            live |= bit(t[1][1], t[1][2] or 0) & ~1
        elif t[0] in ("switch", "cjump", "jr"):
            live |= bit(t[1])
        return live

    def sweep(self, f, ret):
        """Remove operations whose result is never used. Sets i.out: the live results of each operation."""
        n = 0
        if ret >> WEAK & 1:
            ret |= bit(V0)
        for b in f.blocks.values():
            live = self.live_end(f, b, ret)
            if live >> WEAK & 1:
                live |= bit(V0)
            keep = []
            for i in reversed(b.ins):
                if i.op == "call":
                    u, c, _ = self.callee(i.imm, f)
                    i.out = live & c
                    live = live & ~c | u
                elif i.op == "icall":
                    i.out = live & CALLER
                    live = live & ~CALLER | i.uses
                else:
                    i.out = live & i.defs
                    if not i.out and i.op not in EFFECT:
                        n += 1
                        continue
                    live = live & ~i.defs | i.uses
                keep.append(i)
            keep.reverse()
            b.ins = keep
        return n

    def exposed(self, f, o, n):
        return any(o + n > e and (e >= 0 or o < 0) for e in f.expose)

    def stack(self, f):
        """Delete stores to stack slots that nothing reads, turn private slots into C locals."""
        slots, calls, icall = defaultdict(list), [], False
        for b in f.blocks.values():
            for i in b.ins:
                if i.so is not None and i.op in SIZE:
                    slots[i.so, SIZE[i.op]].append(i)
                elif i.op == "call":
                    calls.append((i.so, self.callee(i.imm)[2]))
                elif i.op == "icall":
                    icall = True
        read = set()
        for (o, n), v in slots.items():
            if any(i.op in LOADS for i in v):
                read.add((o, n))
        overlap = lambda o, n, group: any(o < q + m and q < o + n and (q, m) != (o, n) for q, m in group)
        gone, new = set(), {}
        for (o, n), v in slots.items():
            # hand-written code can get arguments in saved registers: there a save must also have its restore
            saves = (not self.special(f.addr) or (o, n) in f.restores) and all(type(i.val) is tuple and (SAVED | bit(RA)) >> i.val[1] & 1 for i in v)
            if saves and (o, n) not in read and not overlap(o, n, read):
                gone.update(id(i) for i in v)
                continue
            # above the function's own frame: assembly helpers work in the frame of their caller; compiled code only has its
            # own argument slots there, which its callers do not look at
            if o >= 0 and (o >= 16 or self.special(f.addr)):
                continue
            if self.plain or self.exposed(f, o, n) or any(s is None and m or s is not None and s <= o + n and o < s + m for s, m in calls):
                continue
            if (o, n) not in read and not overlap(o, n, read):
                if not icall or o >= 0:
                    gone.update(id(i) for i in v)
                    f.dropped.append((o, v[0].pc))
                continue
            if f.codeptrs or o >= 16 or overlap(o, n, slots) or (o, n) not in read or \
                    any(i.op not in ("lw", "sw", "lwc1", "swc1", "ldc1", "sdc1") for i in v):
                continue
            new[o, n] = SLOT0 + len(new) + len(f.slots)
        if new:
            for o, n in list(new):
                if o >= 0 and self.slot_live_in(f, o, n):
                    del new[o, n]
        f.slots.update(new)
        for b in f.blocks.values():
            if gone:
                b.ins = [i for i in b.ins if id(i) not in gone]
            for i in b.ins:
                if i.so is not None and i.op in SIZE:
                    r = new.get((i.so, SIZE[i.op]))
                    if r:
                        i.imm = 0
                        if i.op in LOADS:
                            i.op, i.s, i.uses = "getslot", r, bit(r)
                        else:
                            i.op, i.s, i.d, i.t, i.defs, i.uses = "setslot", i.t, r, None, bit(r), bit(i.t) & ~1
                        i.so = None
        return len(gone) + len(new)

    def slot_live_in(self, f, o, n):
        """True if the slot can be read before it is written."""
        seen, work = set(), [f.addr]
        while work:
            k = work.pop()
            if k in seen:
                continue
            seen.add(k)
            for i in f.blocks[k].ins:
                if i.so == o and i.op in SIZE:
                    if i.op in LOADS:
                        return True
                    break
            else:
                work += self._succ(f, f.blocks[k])
        return False

    def stack_reads(self):
        """For every function: how many bytes above its entry sp it reads (argmax). Assembly functions also read the
        arguments of their caller's caller, so what a callee reads above this function's frame counts too."""
        fns, callers = self.fns, defaultdict(set)
        self.from_asm = set()       # compiled functions that assembly code calls
        for f in fns.values():
            f.argread, f.argcalls = 0, []
            for b in f.blocks.values():
                for i in b.ins:
                    if i.so is not None and i.so >= 0 and (i.op in LOADS or i.op in SIZE and self.special(f.addr)):
                        f.argread = max(f.argread, i.so + SIZE[i.op])
                    elif i.op == "call" and i.imm in fns:
                        callers[i.imm].add(f.addr)
                        if self.special(f.addr) and not self.special(i.imm):
                            self.from_asm.add(i.imm)
                        f.argcalls.append((i.so, i.imm))
        work = set(fns)
        while work:
            f = fns[work.pop()]
            top = max([f.argread] + [(s or 0) + fns[a].argread for s, a in f.argcalls])
            if top > f.argread:
                f.argread = top
                work |= callers[f.addr]
        for f in fns.values():      # a pointer to the arguments (varargs) can reach all of them, but not another frame
            f.argmax = 1 << 20 if any(e >= 0 for e in f.expose) else f.argread

    def in_island(self, a):
        return any(x <= a < y for s in self.segs for x, y in s.islands)

    def widths(self):
        """Which general registers can hold more than a sign-extended 32-bit value between functions.
        Sets f.wide_in, f.wide_out, and f.wide for functions that only get or pass on such values."""
        fns = self.fns
        callers = defaultdict(set)
        for f in fns.values():
            f.wide_in = f.wide_out = 0
            for b in f.blocks.values():
                b.succ = self._succ(f, b)
                for i in b.ins:
                    if i.op == "call":
                        callers[i.imm].add(f.addr)
        work = [f.addr for f in fns.values() if f.wide]
        while work:
            f = fns[work.pop()]
            f.wide = True
            state, todo, out = {f.addr: f.wide_in}, [f.addr], 0
            while todo:
                k = todo.pop()
                b = f.blocks[k]
                m = state[k]
                for i in b.ins:
                    if i.op in ("call", "icall"):
                        g = fns.get(i.imm) if i.op == "call" else None
                        if g:
                            new = m & g.live_in & ~g.wide_in & (1 << 32) - 1
                            if new:
                                if g.taken:
                                    self.odd[f"NARROW: {f.name} passes 64-bit {', '.join(map(reg_name, bits(new)))} to {g.name}"] += 1
                                else:
                                    g.wide_in |= new
                                    work.append(g.addr)
                            m = m & ~g.clob | g.wide_out
                        else:
                            if m & i.uses & ~bit(SP):
                                self.odd[f"NARROW: {f.name} passes 64-bit values to a call at {i.pc:08X}"] += 1
                            m &= ~CALLER
                        continue
                    op = i.op
                    if op == "dsra" and i.imm >= 32 or op == "dsrl" and i.imm > 32:
                        m &= ~i.defs            # fits in 32 bits, sign-extended
                    elif op in ("ld", "uld", "ldl", "ldr", "lwu", "dmfc1", "dsll", "dsrl", "dsra", "dsllv", "dsrlv", "dsrav",
                              "dmult", "dmultu", "ddiv", "ddivu", "daddu", "dsubu", "daddiu"):
                        m |= i.defs
                    elif op in ("move", "and", "or", "xor", "nor", "ori", "xori") and m & i.uses:
                        m |= i.defs
                    else:
                        m &= ~i.defs
                if b.term[0] == "ret":
                    out |= m
                for t in b.succ:
                    if state.get(t, -1) | m != state.get(t):
                        state[t] = state.get(t, 0) | m
                        todo.append(t)
            out &= f.live_out & (1 << 32) - 1
            if out & ~f.wide_out:
                if f.addr in NARROW_OK:
                    pass
                elif f.taken:
                    self.odd[f"NARROW: {f.name} returns 64-bit {', '.join(map(reg_name, bits(out)))}"] += 1
                else:
                    f.wide_out |= out
                    work += callers[f.addr]

    def doubles(self):
        """Floating-point registers that carry 64 bits between functions: join the live ranges on both sides of
        each call, then see how they are used."""
        fns = self.fns
        up, ids = [], {}

        def node(f, x):
            k = f.addr, find(f.webs.up, x)
            if k not in ids:
                ids[k] = len(up)
                up.append(len(up))
            return find(up, ids[k])

        for f in fns.values():
            for b in f.blocks.values():
                for i in b.ins:
                    g = fns.get(i.imm) if i.op == "call" and i.web else None
                    if not g or g.taken:
                        continue
                    for key, x in i.web.items():
                        if type(key) is tuple:
                            ends = [w.get(key[0]) for _, w in g.webs.rets]
                        else:
                            ends = [g.webs.entry.get(key)]
                        for y in ends:
                            if y is not None:
                                up[node(f, x)] = node(g, y)
        total = defaultdict(Counter)
        for (a, x), n in ids.items():
            total[find(up, n)] += fns[a].webs.total.get(x, Counter())
        kinds = defaultdict(dict)
        for (a, x), n in ids.items():
            v = total[find(up, n)]
            if (v["D"] or v["L"]) and not v["F"] and not v["W"]:
                kinds[a][x] = "D" if v["D"] else "L"
        for f in fns.values():
            f.webs.types(kinds[f.addr])

    def signatures(self):
        """C types of all functions."""
        fns = self.fns
        self.widths()
        for f in fns.values():
            f.webs = Webs(self, f)
        self.doubles()
        for f in fns.values():
            f.fparams = self.float_params(f) if not f.taken else {}
        for f in fns.values():
            sig = []
            regs = bits(f.live_in)
            if f.taken:                 # fixed positions: a call through a pointer passes everything
                g = [r for r in regs if r in ARGS]
                regs = list(range(A0, g[-1] + 1)) if g else []
                regs += [F12, F14] if f.live_in >> F14 & 1 else [F12] if f.live_in >> F12 & 1 else []
            for r in regs:
                k = "L" if r < 32 and f.wide_in >> r & 1 else "W"
                if r >= 32:
                    k = f.webs.var(r, f.webs.entry[r])[1] if r in f.webs.entry else "F"
                    if f.taken or r in (F12, F14) and k == "W":
                        k = "F"
                sig.append((r, k))
            f.sig = sig
            ret = {}
            for r in bits(f.live_out):
                k = "L" if r < 32 and f.wide_out >> r & 1 else "W"
                if r >= 32:
                    ks = Counter(f.webs.var(r, w[r])[1] for _, w in f.webs.rets)
                    k = "D" if ks["D"] else "L" if ks["L"] else "F"
                ret[r] = k
            f.ret = ret
            first = next(iter(ret), None)
            f.rtype = "void" if first is None else "u64" if is_pair(ret) else CTYPE[ret[first]]

    def float_params(self, f):
        """Integer argument registers that only carry a float: {register: addresses of the moves that read it}."""
        out = {}
        if f.wide:
            return out
        for r in ARGS:
            if not f.live_in >> r & 1:
                continue
            state, work, moves, ok = {f.addr: 1}, [f.addr], {}, True
            done = {}
            while work and ok:
                k = work.pop()
                m = done[k] = state[k]
                for i in f.blocks[k].ins:
                    uses = self.callee(i.imm, f)[0] if i.op == "call" else i.uses
                    if uses >> r & 1 and m & 1:
                        if i.op != "mtc1" or m != 1:
                            ok = False
                            break
                        moves[i.pc] = 1
                    if (self.callee(i.imm)[1] >> r & 1 if i.op == "call" else i.op == "icall" or i.defs >> r & 1):
                        m = 2
                if not ok:
                    break
                t = f.blocks[k].term
                if m & 1 and t[0] in ("br", "jr", "switch", "cjump") and r in ((t[1][1], t[1][2]) if t[0] == "br" else (t[1],)):
                    ok = False
                if t[0] == "ret" and f.live_out >> r & 1:
                    ok = False
                for x in f.blocks[k].succ:
                    n = state.get(x, 0) | m
                    if n != done.get(x) or n != state.get(x):
                        state[x] = n
                        work.append(x)
            # a move that both the parameter and another value reach
            if ok and moves:
                for k, m in state.items():
                    if m == 3:
                        for i in f.blocks[k].ins:
                            if i.defs >> r & 1 or i.op == "icall" or i.op == "call" and self.callee(i.imm)[1] >> r & 1:
                                break
                            if i.uses >> r & 1:
                                ok = False
                                break
                if ok:
                    out[r] = moves
        return out

    def special(self, a):
        return a != TASK_RUN and any(x <= a < y for x, y in HAND)

    def registers(self):
        """Parameters and results of every function."""
        fns = self.fns
        for f in fns.values():
            f.done = False
        self.addresses_taken()
        self.stack_reads()
        for a in self.sequence:
            f = fns[a]
            self.icall_args(f)
            ret = f.clob & (STD_OUT if not self.special(a) else -1)
            for _ in range(6):
                self.liveness(f, ret)
                n = self.sweep(f, ret)
                n += self.stack(f)
                if not n:
                    break
            f.live_in = f.blocks[a].live & ~bit(SP, RA, FCSR)
            f.done = True
        for round_ in range(2):
            self.odd = Counter()
            self.fixpoint()
            n = 0
            for a, f in fns.items():
                self.liveness(f, f.live_out)
                n += self.sweep(f, f.live_out)
                n += self.stack(f)

    def fixpoint(self):
        fns = self.fns
        callers = defaultdict(set)
        for a, f in fns.items():
            f.live_out = f.direct = 0
            for b in f.blocks.values():
                for i in b.ins:
                    if i.op == "call" and i.imm in fns:
                        callers[i.imm].add(a)
        for f in fns.values():
            f.live_in = 0
        work = list(reversed(self.sequence))
        inwork = set(work)
        self.idemand = 0
        while work:
            a = work.pop()
            inwork.discard(a)
            f = fns[a]
            demand = self.liveness(f, f.live_out)
            new = f.blocks[a].live & ~bit(SP, RA, FCSR)
            if not self.special(a):
                for r in bits(new & ~STD_IN):
                    self.odd[f"{f.name} reads {r}"] += 1
                new &= STD_IN
            elif f.taken:
                new &= STD_IN
            if new != f.live_in:
                f.live_in = new
                for c in callers[a]:
                    if c not in inwork:
                        inwork.add(c)
                        work.append(c)
            for t, m in demand.items():
                if t == 0:
                    m &= ~bit(WEAK)
                    if m & ~INDIRECT_OUT:
                        self.odd[f"{f.name} wants {bits(m & ~INDIRECT_OUT)} from an indirect call"] += 1
                    if not m & ~self.idemand & INDIRECT_OUT:
                        continue
                    self.idemand |= m & INDIRECT_OUT
                    group = [x for x in fns if fns[x].taken]
                elif t in fns:
                    group = [t]
                else:
                    continue
                for t2 in group:
                    g = fns[t2]
                    if t:
                        x = m & (g.clob | 1 << WEAK)
                        if not self.special(t2):
                            if x & ~STD_OUT & ~bit(WEAK):
                                self.odd[f"{f.name} wants {bits(x & ~STD_OUT)} from {g.name}"] += 1
                            x &= STD_OUT | bit(WEAK)
                            if not x & bit(V0):
                                x &= ~bit(V1)
                        g.direct |= x
                    # a function that returns a float leaves nothing useful in v0
                    x = g.direct | (bit(WEAK) if g.taken and self.idemand & g.clob & bit(V0) else 0)
                    if x & bit(V0, F0):
                        x &= ~bit(WEAK)
                    if x != g.live_out:
                        g.live_out = x
                        if t2 not in inwork:
                            inwork.add(t2)
                            work.append(t2)

        for f in fns.values():
            if f.addr in (TASK_EXIT, TASK_RUN):
                f.live_out = 0
            if f.live_out >> WEAK & 1:
                f.live_out = f.live_out & ~bit(WEAK) | bit(V0)
                f.weak = True           # no caller is known to use v0

    def hand_written(self):
        """Functions outside HAND that seem to use registers against the calling convention: their own code reads a
        register before it is set, or reads something other than a result after a call."""
        out = []
        std = STD_IN | STD_OUT | SAVED | bit(SP, RA, FCSR, WEAK, AT) | ~((1 << 67) - 1)
        for f in self.fns.values():
            if self.special(f.addr):
                continue
            live, work = dict.fromkeys(f.blocks, 0), list(f.blocks)
            preds = defaultdict(list)
            for k, b in f.blocks.items():
                for t in b.succ:
                    preds[t].append(k)
            after = {}
            while work:
                k = work.pop()
                b = f.blocks[k]
                t = b.term
                m = 0
                for x in b.succ:
                    m |= live[x]
                if t[0] == "br":
                    m |= bit(t[1][1], t[1][2] or 0) & ~1
                for i in reversed(b.ins):
                    if i.op in ("call", "icall"):
                        after[i.pc, i.imm] = m & CALLER
                        m &= ~CALLER
                    else:
                        m = m & ~i.defs | i.uses
                if m != live[k]:
                    live[k] = m
                    work += preds[k]
            x = live[f.addr] & ~std
            if x:
                out.append(f"{f.name} reads {', '.join(map(reg_name, bits(x)))} before setting it")
            for (pc, a), m in after.items():
                g = self.fns.get(a)
                m &= ~STD_OUT & ~bit(AT) & (g.clob if g and g.done else 0)
                if m and not self.special(a):
                    out.append(f"{f.name} reads {', '.join(map(reg_name, bits(m)))} after the call of {g.name} at {pc:08X}")
        return out

    def addresses_taken(self):
        """Functions that can be called through a pointer."""
        for v in self.exports.union(self.p.pointers.values()):
            if v in self.fns:
                self.fns[v].taken = True
        self.hle_taken = {v for v in self.p.pointers.values() if v in self.hle}
        for f in self.fns.values():
            for b in f.blocks.values():
                for i in b.ins:
                    if type(i.val) is int and i.d is not None and i.d < 32:
                        a = self.p.canon(i.val)
                        if a in self.fns:
                            self.fns[a].taken = True
                        elif a in self.hle:
                            self.hle_taken.add(a)


# Hand-written code: other registers than those of the usual calling convention may carry values
HAND = [(0x80006240, 0x800077C0), (0x15018000, 0x150186D0), (0x150A3000, 0x150AE2A0), (0x151F8870, 0x151F8CEC)]


# -- 4. C -----------------------------------------------------------------------------------------------------------
FPR = ((1 << 64) - 1) ^ ((1 << 32) - 1)
is_fp = lambda r: 32 <= r < 64 or r >= SLOT0


def find(up, x):
    while up[x] != x:
        up[x] = up[up[x]]
        x = up[x]
    return x


class Webs:
    """Live ranges of the floating-point registers and stack slots of a function, each with one C type:
    F float, W 32-bit word, D double, L 64 bits."""

    def __init__(self, rc, f):
        self.f = f
        up = self.up = []
        start, end = {}, {}
        slots = {r: n for (o, n), r in f.slots.items()}
        fpmask = FPR | sum(1 << r for r in slots)

        def new():
            up.append(len(up))
            return up[-1]

        self.entry = {}
        for k, b in f.blocks.items():
            start[k] = {r: new() for r in bits(b.live & fpmask)}
        self.entry = start[f.addr]
        self.votes = votes = defaultdict(Counter)
        self.rets = []
        for k, b in f.blocks.items():
            cur = dict(start[k])
            for i in b.ins:
                w = {}
                if i.op == "call":
                    uses = rc.callee(i.imm, f)[0] & FPR
                elif i.op == "icall":
                    uses = i.uses & FPR
                else:
                    uses = i.uses & fpmask
                for r in bits(uses):
                    if r not in cur:
                        cur[r] = new()
                    w[r] = cur[r]
                for r in bits(i.out & fpmask if i.op in ("call", "icall") else i.defs & fpmask):
                    w[r, 1] = cur[r] = new()
                i.web = w or None
            for t in b.succ:
                for r, x in start[t].items():
                    y = cur.get(r)
                    if y is None:
                        y = cur[r] = new()
                    a, c = find(up, x), find(up, y)
                    if a != c:
                        up[a] = c
            if b.term[0] == "ret":
                self.rets.append((b, {r: cur.get(r) for r in bits(f.live_out & FPR)}))
        # votes for the types
        for b in f.blocks.values():
            for i in b.ins:
                if i.web:
                    self.vote(i, votes)
        self.total = defaultdict(Counter)
        for x, v in votes.items():
            self.total[find(up, x)] += v
        self.kind = {}
        self.names = {}

    def types(self, doubles):
        """Choose the types. doubles: {live range: type} for those that hold 64 bits because of other functions."""
        up = self.up
        for r in {find(up, x) for x in range(len(up))}:
            v = self.total.get(r, Counter())
            if r in doubles:
                k = doubles[r]
            elif v["D"] and not v["F"] and not v["W"]:
                k = "D"
            elif v["L"] and not v["F"] and not v["W"]:
                k = "L"
            elif v["W"] > v["F"] + v["C"]:
                k = "W"
            else:
                k = "F"
            self.kind[r] = k

    @staticmethod
    def vote(i, votes):
        op, w = i.op, i.web
        if op in ("lwc1", "swc1"):
            return
        if op in ("ldc1", "sdc1"):
            k = "L"
        elif op in ("mtc1", "mfc1"):
            if op == "mtc1" and (i.s == 0 or type(i.val) is int):
                return
            k = "W"
        elif op in ("dmtc1", "dmfc1"):
            k = "L"
        elif op in ("getslot", "setslot"):
            other = i.d if op == "getslot" else i.s
            if other is None or other < 32:
                k = "W"
            else:
                return
        elif op in ("call", "icall"):
            for x in w.values():
                votes[x]["F" if op == "icall" else "C"] += 1
            return
        elif op[:4] in ("cvt.", "trun", "floo", "ceil", "roun"):
            to = {"s": "F", "d": "D", "w": "W", "l": "L"}[op.split(".")[1]]
            fr = {"s": "F", "d": "D", "w": "W"}[op.split(".")[2]]
            for key, x in w.items():
                votes[x][to if type(key) is tuple else fr] += 1
            return
        else:
            k = "D" if op.endswith(".d") else "F"
        for x in w.values():
            votes[x][k] += 1

    def var(self, r, x):
        x = find(self.up, x)
        n = self.names.get(x)
        if n is None:
            base = f"f{r - 32}" if r < 64 else f"k{r - SLOT0}"
            n = self.names[x] = f"{base}{self.kind[x].lower()}{x}"
        return n, self.kind[x]


CTYPE = {"F": "f32", "W": "u32", "D": "f64", "L": "u64"}
CONV = {("F", "W"): "RC_BITS({})", ("W", "F"): "RC_FLOAT({})", ("D", "L"): "RC_DBITS({})", ("L", "D"): "RC_DOUBLE({})",
        ("L", "W"): "(u32)({})", ("W", "L"): "(u64)({})", ("L", "F"): "RC_FLOAT((u32)({}))", ("F", "L"): "(u64)RC_BITS({})",
        ("D", "F"): "RC_FLOAT((u32)RC_DBITS({}))", ("D", "W"): "(u32)RC_DBITS({})", ("F", "D"): "RC_DOUBLE((u64)RC_BITS({}))",
        ("W", "D"): "RC_DOUBLE((u64)({}))"}
conv = lambda e, a, b: e if a == b else CONV[a, b].format(e)
CONDS = {"eq": "{} == {}", "ne": "{} != {}", "lez": "(s32){} <= 0", "gtz": "(s32){} > 0", "ltz": "(s32){} < 0",
         "gez": "(s32){} >= 0", "cc": "{}", "ncc": "!{}"}
NOT = {"eq": "ne", "ne": "eq", "lez": "gtz", "gtz": "lez", "ltz": "gez", "gez": "ltz", "cc": "ncc", "ncc": "cc"}
hexs = lambda v: f"{v:#x}u" if v > 9 else f"{v}u"


def float_const(v):
    """C constant for the single with the bits v."""
    x = struct.unpack(">f", struct.pack(">I", v))[0]
    if x != x or x in (float("inf"), float("-inf")):
        return f"RC_FLOAT({v:#x}u)"
    if x == int(x) and abs(x) < 1e6 and (x or not v):
        return f"{int(x)}.0f"
    return x.hex() + "f"


# v0 and v1, 32 bits each, go into one u64
is_pair = lambda ret: ret.get(V0) == "W" and ret.get(V1) == "W"
X_FIELD = {"F": "f", "W": "w", "D": "d", "L": "ud"}         # member of RcReg


class Emit:
    """Text of one function."""

    def __init__(self, rc, f):
        self.rc, self.f = rc, f
        self.w = f.webs
        self.wide = f.wide
        self.used = set()
        self.out = []
        self.notes = []
        self.touched = 0

    # -- operands
    def g(self, r):
        if not r:
            return "0"
        if r == SP:
            return "SP"
        self.used.add(r)
        self.touched |= 1 << r
        return {HI: "hi", LO: "lo", CC: "cc", FCSR: "fcsr", TMP: "tmp"}.get(r) or GPR[r]

    def u(self, r):
        """As an unsigned 32-bit value."""
        return f"(u32){self.g(r)}" if self.wide and r and r != SP else self.g(r)

    def fp(self, i, r, k):
        n, kind = self.w.var(r, i.web[r])
        self.vars[n] = kind
        return conv(n, kind, k)

    def setf(self, i, r, e, k):
        n, kind = self.w.var(r, i.web[r, 1])
        self.vars[n] = kind
        return f"{n} = {conv(e, k, kind)};"

    def set(self, d, e):
        if d == SP:
            return f"SP = {e};"
        return f"{self.g(d)} = {f'RC_W({e})' if self.wide else e};"

    def addr(self, i):
        """Address operands `base, offset` of a memory access."""
        if i.ca is not None:
            a = i.ca
            c = a & 0xDFFFFFFF
            if BOOT_VARS[0] <= c < BOOT_VARS[1]:
                return f"(u32)rt_boot_vars, {c - BOOT_VARS[0]}"
            if 0x80000000 <= c < LOW_END or not 0x80000000 <= c < 0x80800000:
                if not self.rc.in_island(c):
                    self.notes.append(f"access to {a:08X} at {i.pc:08X}")
                    if not 0x80000000 <= c < 0x80800000:
                        return None
            return f"RC_HI({(a + 0x8000 >> 16) & 0xFFFF:#x}), {signed(a)}"
        if i.so is not None and i.spo is not None:      # the base can be another register that holds sp + constant
            return f"SP, {i.so - (self.flat if self.leaf else i.spo)}"
        if i.s == SP and self.leaf:
            raise ValueError(f"stack access at {i.pc:08X} in a function without a frame")
        return f"{self.u(i.s)}, {i.imm}"

    # -- operations
    def ins(self, i):
        """C for one operation. Every register that it names must be one that liveness knows about."""
        self.touched = 0
        r = self._ins(i)
        known = i.defs | i.uses | bit(SP, FCSR)
        if i.op == "call":
            u, c, _ = self.rc.callee(i.imm, self.f)
            known |= u | c
        elif i.op == "icall":
            known |= CALLER
        if self.touched & ~known:
            self.notes.append(f"UNSET: {bits(self.touched & ~known)} at {i.pc:08X}: {r}")
        return r

    def _ins(self, i):
        op, d, s, t, imm = i.op, i.d, i.s, i.t, i.imm
        g, u = self.g, self.u
        wide = self.wide
        if type(i.val) is int and d is not None and d < 32 and op != "tableindex" and op not in LOADS and op != "icall":
            if d == SP:
                self.notes.append(f"sp set to a constant at {i.pc:08X}")
            v = i.val
            if BOOT_VARS[0] <= v & 0xDFFFFFFF < BOOT_VARS[1] and v & 0xFFFF:
                return f"{g(d)} = (u32)rt_boot_vars + {v - BOOT_VARS[0]};"
            return f"{g(d)} = {hexs(v)};" if not wide else f"{g(d)} = {v - (v >> 31 << 32)};"
        if op in SIZE:
            return self.memory(i)
        if d == SP:
            if self.leaf:
                return ""
            if op == "addiu":
                return f"SP += {imm};"
            self.notes.append(f"sp set at {i.pc:08X}")
            return f"SP = {u(s)}{' + ' + u(t) if op == 'addu' else ' - ' + u(t) if op == 'subu' else ''};"
        sp = SP in (s, t) and self.leaf and not is_fp(s or 0)
        if sp:
            off = f"(SP + {i.spo - self.flat})"
            g = lambda r, g=g: off if r == SP else g(r)
            u = lambda r, u=u: off if r == SP else u(r)
        if op == "move":
            return f"{g(d)} = {g(s)};"
        if op == "addiu":
            return self.set(d, f"{u(s)} + {hexs(imm)}" if imm >= 0 else f"{u(s)} - {hexs(-imm)}")
        if op in ("addu", "subu"):
            o = "+" if op == "addu" else "-"
            return self.set(d, f"{u(s)} {o} {u(t)}")
        if op in ("and", "or", "xor"):
            return f"{g(d)} = {g(s)} {dict(zip(('and', 'or', 'xor'), '&|^'))[op]} {g(t)};"
        if op == "nor":
            return f"{g(d)} = ~({g(s)} | {g(t)});"
        if op in ("andi", "ori", "xori"):
            return f"{g(d)} = {g(s)} {dict(andi='&', ori='|', xori='^')[op]} {hexs(imm)};"
        S = "s64" if wide else "s32"
        U = "u64" if wide else "u32"
        if op == "slt":
            return f"{g(d)} = ({S}){g(s)} < ({S}){g(t)};"
        if op == "sltu":
            return f"{g(d)} = ({U}){g(s)} < ({U}){g(t)};" if s else f"{g(d)} = {g(t)} != 0;"
        if op == "slti":
            return f"{g(d)} = ({S}){g(s)} < {imm};"
        if op == "sltiu":
            return f"{g(d)} = ({U}){g(s)} < {hexs(imm & 0xFFFFFFFF) if not wide else f'(u64)(s64){imm}'};" if imm != 1 else f"{g(d)} = !{g(s)};"
        if op in ("sll", "srl", "sra"):
            e = {"sll": f"{u(s)} << {imm}", "srl": f"{u(s)} >> {imm}", "sra": f"(s32){g(s)} >> {imm}"}[op]
            return self.set(d, e)
        if op in ("sllv", "srlv", "srav"):
            e = {"sllv": f"{u(s)} << ({u(t)} & 31)", "srlv": f"{u(s)} >> ({u(t)} & 31)",
                 "srav": f"(s32){g(s)} >> ({u(t)} & 31)"}[op]
            return self.set(d, e)
        if op in ("mult", "multu", "div", "divu"):
            hi, lo = i.out >> HI & 1, i.out >> LO & 1
            W = (lambda e: f"RC_W({e})") if wide else (lambda e: e)
            a, b = u(s), u(t)
            if op[0] == "m":
                sg = "s" if op == "mult" else "u"
                if not hi:
                    return f"{g(LO)} = {W(f'{a} * {b}')};"
                r = f"{{ u64 m_ = (u64)(({sg}64)({sg}32){a} * ({sg}32){b}); "
                return r + (f"{g(LO)} = {W('(u32)m_')}; " if lo else "") + f"{g(HI)} = {W('(u32)(m_ >> 32)')}; }}"
            m = "RC_DIV" if op == "div" else "RC_DIVU"
            r = f"{{ u32 a_ = {a}, b_ = {b}, q_ = {m}(a_, b_); "
            return r + (f"{g(LO)} = {W('q_')}; " if lo else "") + (f"{g(HI)} = {W('a_ - q_ * b_')}; " if hi else "") + "}"
        if op == "getslot":
            if d < 32:
                e = self.fp(i, s, "W")
                return self.set(d, e)
            n, k = self.w.var(d, i.web[d, 1])
            return self.setf(i, d, self.fp(i, s, k), k)
        if op == "setslot":
            n, k = self.w.var(d, i.web[d, 1])
            if s is None or s < 32:
                if k == "F" and (not s):
                    return self.setf(i, d, "0.0f", "F")
                return self.setf(i, d, u(s) if s else "0", "W" if not wide or k != "L" else "L")
            return self.setf(i, d, self.fp(i, s, k), k)
        if op == "tableindex":
            return f"{g(d)} = {u(s)} + {hexs(imm - i.val & 0xFFFFFFFF)};"
        if op == "call":
            return self.call(i)
        if op == "icall":
            return self.icall(i)
        if op == "hook":
            return f"hook_{self.f.name}({', '.join(g(r) for r in ARGS)});"
        if op == "break":
            return f"RC_DIVCHECK({i.pc:#x}u);" if imm in (6, 7) else f"rc_trap({i.pc:#x}u);"
        if op == "cond":
            return f"{g(TMP)} = {self.cond(imm, s, t)};"
        if op in ("cop0", "syscall", "trap"):
            self.notes.append(f"{op} {i.pc:08X}")
            return f"rc_trap({i.pc:#x}u);"
        r = self.float(i) if not wide or i.web else None
        if r is not None:
            return r
        if wide:
            r = self.long(i)
            if r is not None:
                return r
        raise NotImplementedError(f"{op} in {self.f.name} at {i.pc:08X}")

    def cond(self, c, s, t):
        if c in ("cc", "ncc"):
            return CONDS[c].format(self.g(s))
        a = self.g(s)
        if self.wide:
            return CONDS[c].replace("(s32)", "(s64)").format(a, self.g(t or 0))
        return CONDS[c].format(a, self.g(t or 0))

    def memory(self, i):
        op, a = i.op, self.addr(i)
        if i.d == SP:       # anim_decode_frame reloads the stack pointer that it saved in the same frame
            return ""
        if a is None:
            return f"rc_trap({i.pc:#x}u);" + (f" {self.g(i.d)} = 0;" if i.d and i.d < 32 else "")
        if i.op in ("lwl", "lwr", "swl", "swr", "ldl", "ldr", "sdl", "sdr"):
            self.notes.append(f"single {op} at {i.pc:08X}")
            if op[0] == "l":
                return self.set(i.d, f"RC_{op.upper()}({a}, {self.g(i.d)})")
            return f"RC_{op.upper()}({a}, {self.g(i.t)});"
        if op == "lwc1":
            n, k = self.w.var(i.d, i.web[i.d, 1])
            return self.setf(i, i.d, f"LW({a})", "W") if k in "WL" else self.setf(i, i.d, f"LF({a})", "F")
        if op == "ldc1":
            n, k = self.w.var(i.d, i.web[i.d, 1])
            return self.setf(i, i.d, f"LFD({a})", "D") if k == "D" else self.setf(i, i.d, f"LD({a})", "L")
        if op == "swc1":
            n, k = self.w.var(i.t, i.web[i.t])
            return f"SW({a}, {self.fp(i, i.t, 'W')});" if k in "WL" else f"SF({a}, {self.fp(i, i.t, 'F')});"
        if op == "sdc1":
            n, k = self.w.var(i.t, i.web[i.t])
            return f"SFD({a}, {self.fp(i, i.t, 'D')});" if k == "D" else f"SD({a}, {self.fp(i, i.t, 'L')});"
        if op in LOADS:
            e = f"{op.upper()}({a})"
            if self.wide and op in ("lw", "ulw"):
                return self.set(i.d, e)
            if op in ("lb", "lh"):
                return f"{self.g(i.d)} = (s32){e};"
            return f"{self.g(i.d)} = {e};"
        v = self.g(i.t)
        if i.t == SP and self.leaf:
            v = f"SP + {i.spo - self.flat}"
        return f"{op.upper()}({a}, {v});"

    def float(self, i):
        op, d, s, t = i.op, i.d, i.s, i.t
        if op == "mtc1":
            n, k = self.w.var(d, i.web[d, 1])
            if not s or type(i.val) is int:
                v = i.val if type(i.val) is int else 0
                return self.setf(i, d, float_const(v), "F") if k == "F" else self.setf(i, d, hexs(v), "W")
            if s in self.f.fparams and i.pc in self.f.fparams[s]:
                self.used.add(("p", s))
                return self.setf(i, d, f"p_{GPR[s]}", "F")
            return self.setf(i, d, self.u(s), "W")
        if op == "mfc1":
            return self.set(d, self.fp(i, s, "W"))
        if op == "dmtc1":
            return self.setf(i, d, f"(u64){self.g(s)}", "L")
        if op == "dmfc1":
            return f"{self.g(d)} = (s64){self.fp(i, s, 'L')};"
        if op[:2] == "c.":
            _, c, k = op.split(".")
            k = "D" if k == "d" else "F"
            a, b = self.fp(i, s, k), self.fp(i, t, k)
            # `le` and `nge`-like tests trap on NaN on the N64, so the cheaper negated form gives the same result
            e = {"eq": "{0} == {1}", "seq": "{0} == {1}", "ueq": "!({0} < {1} || {0} > {1})", "lt": "{0} < {1}",
                 "nge": "!({0} >= {1})", "le": "!({0} > {1})", "ngt": "!({0} > {1})", "olt": "{0} < {1}", "ult": "!({0} >= {1})",
                 "ole": "{0} <= {1}", "ule": "!({0} > {1})", "un": "__builtin_isunordered({0}, {1})", "f": "0", "sf": "0"}[c]
            return f"{self.g(CC)} = {e.format(a, b)};"
        name, k = op.rsplit(".", 1)
        K = {"s": "F", "d": "D", "w": "W"}[k]
        if name in ("add", "sub", "mul", "div"):
            a, b = self.fp(i, s, K), self.fp(i, t, K)
            return self.setf(i, d, f"{a} {dict(add='+', sub='-', mul='*', div='/')[name]} {b}", K)
        a = self.fp(i, s, K)
        if name == "mov":
            return self.setf(i, d, a, K)
        if name == "neg":
            return self.setf(i, d, f"-{a}", K)
        if name == "abs":
            return self.setf(i, d, f"RC_{'F' if K == 'F' else 'D'}ABS({a})", K)
        if name == "sqrt":
            return self.setf(i, d, f"rc_sqrt{'f' if K == 'F' else 'd'}({a})", K)
        if name == "cvt.s":
            return self.setf(i, d, f"rc_itof({a})" if K == "W" else f"(f32){a}", "F")
        if name == "cvt.d":
            return self.setf(i, d, f"(f64)(s32){a}" if K == "W" else f"(f64){a}", "D")
        kk = "f" if K == "F" else "d"
        if name in ("trunc.w", "floor.w", "ceil.w", "round.w"):
            return self.setf(i, d, f"rc_{name[:-2]}{kk}({a})", "W")
        if name == "cvt.w":
            m = i.val
            r = ""
            if i.out >> FCSR & 1:
                r = f"{self.g(FCSR)} = rc_cvtflags{kk}({a}, {self.g(FCSR) if m is None else hexs(m)}); "
            if m is None:
                self.notes.append(f"rounding mode unknown at {i.pc:08X}")
                return r + self.setf(i, d, f"rc_cvtw{kk}({a}, {self.g(FCSR)})", "W")
            return r + self.setf(i, d, f"rc_{('round', 'trunc', 'ceil', 'floor')[m]}{kk}({a})", "W")
        return None

    def long(self, i):
        op, d, s, t, imm = i.op, i.d, i.s, i.t, i.imm
        g = self.g
        if op == "daddiu":
            return f"{g(d)} = {g(s)} + {imm};"
        if op in ("daddu", "dsubu"):
            return f"{g(d)} = {g(s)} {'+' if op == 'daddu' else '-'} {g(t)};"
        if op in ("dsll", "dsrl", "dsra"):
            return f"{g(d)} = (s64)(({'s' if op == 'dsra' else 'u'}64){g(s)} {'<<' if op == 'dsll' else '>>'} {imm});"
        if op in ("dsllv", "dsrlv", "dsrav"):
            return f"{g(d)} = (s64)(({'s' if op == 'dsrav' else 'u'}64){g(s)} {'<<' if op == 'dsllv' else '>>'} ({g(t)} & 63));"
        if op in ("dmult", "dmultu"):
            if i.out >> HI & 1:
                return None
            return f"{g(LO)} = (s64)((u64){g(s)} * (u64){g(t)});"
        if op in ("ddiv", "ddivu"):
            c = "s64" if op == "ddiv" else "u64"
            r = f"{{ {c} a_ = {g(s)}, b_ = {g(t)}, q_ = b_ ? a_ / b_ : 0; "
            return r + (f"{g(LO)} = q_; " if i.out >> LO & 1 else "") + (f"{g(HI)} = a_ - q_ * b_; " if i.out >> HI & 1 else "") + "}"
        return None

    # -- calls
    def result(self, i, call, kinds):
        """Store the results of a call. kinds: what the callee returns, {reg: C kind}, first the C return value."""
        out = []
        regs = list(kinds)
        if not regs:
            return f"{call};"
        first = regs[0]
        want = lambda r: i.out >> r & 1
        whole = lambda r, e: f"{self.g(r)} = (s64){e};"      # a 64-bit integer result
        if is_pair(kinds):
            if want(V1):
                out.append(f"{{ u64 r_ = {call}; {self.set(V0, '(u32)(r_ >> 32)')} {self.set(V1, '(u32)r_')} }}")
            elif want(V0):
                out.append(self.set(V0, f"(u32)({call} >> 32)"))
            else:
                out.append(f"{call};")
            regs = regs[2:]
        else:
            if not want(first):
                out.append(f"{call};")
            elif first < 32:
                out.append(whole(first, call) if kinds[first] == "L" else self.set(first, call))
            else:
                out.append(self.setf(i, first, call, kinds[first]))
            regs = regs[1:]
        for r in regs:
            if want(r):
                k = kinds[r]
                e = f"rc_x[{r}].{X_FIELD[k]}"
                out.append(self.setf(i, r, e, k) if r >= 32 else whole(r, e) if k == "L" else self.set(r, e))
        return " ".join(out)

    def call(self, i):
        rc = self.rc
        a = i.imm
        if a in rc.hle:
            return self.hle(i, a)
        h = rc.fns.get(a)
        if h is None:
            self.notes.append(f"call of {a:08X}, which is not translated")
            return f"rc_trap({i.pc:#x}u);"
        args = []
        uses = rc.callee(a, self.f)[0]
        for r, k in h.sig:
            if r in h.fparams:
                args.append(f"RC_FLOAT({self.u(r)})")
            elif r < 32:                # a position that the callee does not read gets any value
                args.append("0" if not uses >> r & 1 else self.g(r) if k == "L" else self.u(r))
            else:
                args.append(self.fp(i, r, k) if i.web and r in i.web else "0.0f")
        for key, x in (i.web or {}).items():
            r, k = (key[0], h.ret.get(key[0])) if type(key) is tuple else (key, dict(h.sig).get(key))
            n = self.w.var(r, x)[1]
            if k and (n in "DL") != (k in "DL"):
                self.notes.append(f"NARROW: {GPR[r] if r < 32 else f'f{r - 32}'} at the call of {h.name} is {CTYPE[n]} here and {CTYPE[k]} there")
        return self.result(i, f"N_{h.name}({', '.join(args)})", h.ret)

    def hle(self, i, a):
        rc = self.rc
        sig = rc.hle[a]
        name = rc.names[a]
        if sig is None:
            return f"{self.g(V0)} = 0;" if i.out >> V0 & 1 else ""
        ret, args = sig
        out, words, ints, fl = [], 0, False, 0
        for c in args:
            if c == "v":
                break
            n = 2 if c in "ld" else 1
            if n == 2:
                words += words & 1
            if c in "fd" and not ints and words < 4:
                out.append(self.fp(i, F12 if not fl else F14, "F" if c == "f" else "D"))
                fl += 1
            else:
                ints = True
                if words < 4:
                    v = [self.u(A0 + words + q) for q in range(n)]
                    e = v[0] if n == 1 else f"RC_PAIR({v[0]}, {v[1]})"
                else:
                    e = f"{'LW' if n == 1 else 'LD'}(SP, {4 * words})"
                out.append(f"RC_FLOAT({e})" if c == "f" else f"RC_DOUBLE({e})" if c == "d" else e)
            words += n
        kinds = {"v": {}, "i": {V0: "W"}, "f": {F0: "F"}, "d": {F0: "D"}, "l": {V0: "W", V1: "W"}}[ret]
        return self.result(i, f"hle_{name}({', '.join(out)})", kinds)

    def icall(self, i):
        ints = [r for r in ARGS if i.uses >> r & 1 and r != i.s]
        n = max((r - A0 + 1 for r in ARGS if i.uses & ~bit(i.s) >> 0 & 1 << r), default=0)
        fl = 2 if i.uses >> F14 & 1 else 1 if i.uses >> F12 & 1 else 0
        args = [self.u(A0 + k) for k in range(n)]
        for k in range(fl):
            r = (F12, F14)[k]
            args.append(self.fp(i, r, "F") if r in i.web else "0.0f")
        types = ", ".join(["u32"] * n + ["f32"] * fl) or "void"
        ret = {}
        if i.out >> F0 & 1 and i.tab:
            ret, rt = {F0: "F"}, "f32"
        elif i.out >> V1 & 1 and i.out >> V0 & 1:
            ret, rt = {V0: "W", V1: "W"}, "u64"
        elif i.out >> V0 & 1:
            ret, rt = {V0: "W"}, "u32"
        else:
            rt = "void"
        return self.result(i, f"(({rt} (*)({types}))rc_lookup({self.u(i.s)}))({', '.join(args)})", ret)

    # -- function
    def signature(self):
        f = self.f
        ps = []
        for r, k in f.sig:
            if r in f.fparams:
                ps.append(f"f32 p_{GPR[r]}")
            elif r < 32:
                ps.append(f"{'s64' if k == 'L' else 'u32'} {'p_' if self.wide else ''}{GPR[r]}")
            else:
                ps.append(f"{CTYPE[k]} p_f{r - 32}")
        return f"{f.rtype} N_{f.name}({', '.join(ps) or 'void'})"

    def ret(self, b, i=None):
        f = self.f
        out = []
        regs = list(f.ret)
        webs = next((w for x, w in self.w.rets if x is b), {})

        def value(r):
            if r < 32:
                return f"(u64){self.g(r)}" if f.ret[r] == "L" else self.u(r)
            n, k = self.w.var(r, webs[r])
            self.vars[n] = k
            return conv(n, k, f.ret[r])

        if not regs:
            return "return;"
        if is_pair(f.ret):
            e, rest = f"RC_PAIR({value(V0)}, {value(V1)})", regs[2:]
        else:
            e, rest = value(regs[0]), regs[1:]
        for r in rest:
            out.append(f"rc_x[{r}].{X_FIELD[f.ret[r]]} = {value(r)};")
        return " ".join(out + [f"return {e};"])

    def balance(self):
        """Every path to a return must leave the stack pointer as it was."""
        f = self.f
        depth, work = {f.addr: 0}, [f.addr]
        while work:
            k = work.pop()
            b, d = f.blocks[k], depth[k]
            for i in b.ins:
                if i.d == SP and i.op != "lw" and d is not None:
                    d = d + i.imm if i.op == "addiu" else None
            if b.term[0] == "ret" and d != 0:
                self.notes.append(f"STACK: moved by {d} at the return in block {k:08X}")
            for x in b.succ:
                if x not in depth:
                    depth[x] = d
                    work.append(x)
                elif depth[x] != d and f.blocks[x].term[0] != "trap":
                    self.notes.append(f"STACK: differs between the ways into block {x:08X}: {depth[x]}, {d}")

    def text(self):
        f = self.f
        blocks = f.blocks
        self.vars = {}
        self.flat = 0
        uses_sp = calls = False
        self.leaf = False
        known = True
        for b in blocks.values():
            for i in b.ins:
                if i.op in ("call", "icall"):
                    calls = True
                    if i.op == "call" and self.rc.callee(i.imm)[2]:
                        uses_sp = True
                    if self.rc.special(f.addr) and (i.op == "icall" or not self.rc.special(i.imm)):
                        uses_sp = True
                elif i.d != SP and (i.uses >> SP & 1 or i.op in SIZE and (i.s == SP or i.so is not None)):
                    uses_sp = True
                    if i.spo is None:
                        known = False
                elif i.d == SP and i.spo is None:
                    known = False
        # Compiled code always leaves its callees 16 bytes for their arguments, so a frame that only holds saved registers
        # can go. Assembly code does not: there the frame of the first compiled function has to stay.
        if calls and (f.taken or f.addr in self.rc.from_asm):
            uses_sp = True
        self.leaf = not uses_sp or not calls and known
        if not self.leaf:
            self.balance()
        order = sorted(blocks)
        body = []
        labels = set()

        def goto(t, nxt):
            if t == nxt:
                return ""
            labels.add(t)
            return f"goto L_{t:08X};"

        seq = [k for k in order if not k & 1]
        if seq[0] != f.addr:
            seq.remove(f.addr)
            seq.insert(0, f.addr)
        inline = {}

        def tail(k):
            """Text of a small block that a branch enters: its operations and what follows."""
            b = blocks[k]
            t = [self.ins(i) for i in b.ins]
            if b.term[0] == "goto":
                t.append(goto(b.term[1], None))
            else:
                t.append(self.ret(b))
            return " ".join(x for x in t if x)

        for n, k in enumerate(seq):
            b = blocks[k]
            nxt = seq[n + 1] if n + 1 < len(seq) else None
            body.append((k, None))
            for i in b.ins:
                x = self.ins(i)
                if x:
                    body.append((None, x))
            t = b.term
            if t[0] == "goto":
                x = goto(t[1], nxt)
            elif t[0] == "br":
                _, (c, s, q), yes, no = t
                if yes & 1:
                    x = f"if ({self.cond(c, s, q)}) {{ {tail(yes)} }} {goto(no, nxt)}"
                elif yes == nxt:
                    x = f"if ({self.cond(NOT[c], s, q)}) {goto(no, None)}"
                else:
                    x = f"if ({self.cond(c, s, q)}) {goto(yes, None)} {goto(no, nxt)}"
            elif t[0] == "ret":
                x = self.ret(b)
            elif t[0] == "switch":
                x = f"switch ({self.u(t[1])} >> 2) {{ " + " ".join(
                    f"case {q}: {goto(v, None) if v else 'break;'}" for q, v in enumerate(t[2])) + f" }} rc_badjump({t[3]:#x}u, {self.u(t[1])});"
            elif t[0] == "cjump":
                x = f"switch ({self.u(t[1])}) {{ " + " ".join(
                    f"case {v:#x}u: {goto(v, None)}" for v in dict.fromkeys(t[2]) if v) + f" }} rc_badjump({t[3]:#x}u, {self.u(t[1])});"
            else:
                x = f"rc_trap({k:#x}u);"
            if x.strip():
                body.append((None, x.strip()))
        lines = [self.signature(), "{"]
        params = {r for r, _ in f.sig if r < 32 and r not in f.fparams}
        regs = sorted(r for r in self.used if type(r) is int and r not in params and r != SP)
        if self.wide:
            regs = sorted(r for r in self.used if type(r) is int and r != SP)
            for r in regs:
                init = f" = p_{GPR[r]}" if r in params and f.wide_in >> r & 1 else f" = RC_W(p_{GPR[r]})" if r in params else f" = {ENTRY_FCSR:#x}" if r == FCSR else ""
                lines.append(f"    s64 {self.g(r)}{init};")
        elif regs:
            lines.append("    u32 " + ", ".join(self.g(r) + (f" = {ENTRY_FCSR:#x}u" if r == FCSR else "") for r in regs) + ";")
        lines_at = len(lines)
        for r, k in f.sig:
            if r >= 32 and r in self.w.entry:
                n, kind = self.w.var(r, self.w.entry[r])
                self.vars.pop(n, None)
                lines.append(f"    {CTYPE[kind]} {n} = {conv(f'p_f{r - 32}', k, kind)};")
        by = defaultdict(list)
        for n, k in self.vars.items():
            by[k].append(n)
        lines += [f"    {CTYPE[k]} {', '.join(v)};" for k, v in by.items()]
        if self.rc.capture:
            n, mask, v = sorted(self.rc.fns).index(f.addr), 0, []
            for r, k in f.sig:
                mask |= 1 << r
                p = f"p_{GPR[r]}" if r in f.fparams or r < 32 and self.wide else GPR[r] if r < 32 else f"p_f{r - 32}"
                v.append(f"RC_BITS({p})" if r in f.fparams else p if r < 32 else conv(p, k, "L"))
            lines.append(f"    if (!--rc_left[{n}]) rc_enter({n}, {f.addr:#x}u, {mask:#x}ull, (const u64[]){{ {', '.join(v) or '0'} }});")
        for k, x in body:
            if k is not None:
                if k in labels:
                    lines.append(f"L_{k:08X}: ;")
            else:
                lines.append("    " + x)
        lines += ["}", ""]
        return "\n".join(lines)


# -- output ---------------------------------------------------------------------------------------------------------
CHUNK = 0x9000                  # bytes of N64 code per C file

TASK_C = """
/* task_exit leaves task_run from any depth of calls: the N64 code restores task_run's stack pointer. */
struct RcTask { void *jump[5]; u32 sp; struct RcTask *old; };
static struct RcTask *rc_task;
%(sig)s
{
    struct RcTask t;
    t.sp = SP;
    t.old = rc_task;
    rc_task = &t;
    if (!__builtin_setjmp(t.jump)) {
        N_task_run_body(%(args)s);      /* no caller uses a result */
        rc_task = t.old;
        return;
    }
    SP = rc_task->sp;
    rc_task = rc_task->old;
}
void N_task_exit(void)
{
    SW(0x800D3858u, 0, 0);
    if (!rc_task)
        rc_trap(0x%(exit)Xu);
    __builtin_longjmp(rc_task->jump, 1);
}
"""

TABLES_C = """/* Generated by cbfd/recomp.py. Translated from the ROM: do not commit. */
#define RC_GENERATED
#include "rc.h"
#include "rc_decl.h"
RcReg rc_x[64];
%(thunks)s
const u16 rc_hash1[] = { %(hash1)s };
const RcFn rc_hash2[] = { %(hash2)s };

void *rc_find(u32 a)
{
    u32 k = a & 0x01FFFFFFu, h = k >> 2;
    const RcFn *e = &rc_hash2[(h + rc_hash1[(h * RC_HASH_MUL) >> RC_HASH_SHIFT]) & RC_HASH_MASK];
    if (e->key != k)
        plat_fatal("No function at N64 address %%08X (in %%s)", a, rc_name(a));
    return e->fn;
}
u32 rc_call(u32 fn, u32 sp, u32 a0, u32 a1, u32 a2, u32 a3)
{
    u32 r, old = SP;
    SP = sp;
    r = ((u32 (*)(u32, u32, u32, u32, f32, f32))rc_find(fn))(a0, a1, a2, a3, 0.0f, 0.0f);
    SP = old;
    return r;
}
void rc_trap(u32 a) { plat_fatal("N64 code stopped at %%08X (%%s)", a, rc_name(a)); }
void rc_badjump(u32 a, u32 v) { plat_fatal("Bad jump at N64 address %%08X (%%s), value %%08X", a, rc_name(a), v); }
#ifdef PORT_STRICT
u32 rc_island_start = %(is)#xu, rc_island_end = %(ie)#xu;
void rc_bad_access(u32 a, u32 n, const char *f) { plat_fatal("Bad access of %%u bytes at %%08X in %%s", n, a, f); }
void rc_bad_value(f64 v, const char *f) { plat_fatal("Float %%f does not fit an integer in %%s", v, f + 2); }
#endif

/* Names, for messages and the crash screen */
static const u32 name_addr[] = { %(name_addr)s };
static void *const name_fn[] = { %(name_fn)s };
static const u32 name_at[] = { %(name_at)s };
static const char name_text[] =
%(name_text)s;
#define NAMES (sizeof name_addr / sizeof name_addr[0])
const char *rc_name(u32 a)
{
    u32 lo = 0, hi = NAMES;
    if (a >> 24 == 0x10)
        a += 0x70000000u;
    while (lo < hi) {
        u32 mid = (lo + hi) / 2;
        if (name_addr[mid] <= a)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo ? name_text + name_at[lo - 1] : "?";
}
const char *rc_name_of_pc(u32 pc, u32 *n64)
{
    u32 i, best = 0, found = NAMES;
    for (i = 0; i < NAMES; i++)
        if ((u32)name_fn[i] <= pc && (u32)name_fn[i] > best) {
            best = (u32)name_fn[i];
            found = i;
        }
    if (found == NAMES || pc - best > 0x20000)
        return 0;
    if (n64)
        *n64 = name_addr[found];
    return name_text + name_at[found];
}

/* Data inside the game's code: %(islands_doc)s */
const u8 rc_island_data[] __attribute__((aligned(4096))) = { %(island)s };
const u32 rc_island_length = sizeof rc_island_data;
"""


def perfect_hash(keys):
    """(first table, second table of keys, multiplier, shift, mask) so that slot (h + first[(h * mul) >> shift]) & mask holds h."""
    import random
    rnd = random.Random(1)
    size = 1
    while size < len(keys) * 1.3:
        size *= 2
    b = 1
    while 4 << b < len(keys):
        b += 1
    while True:
        mul = rnd.getrandbits(32) | 1
        buckets = defaultdict(list)
        for k in keys:
            buckets[(k * mul & 0xFFFFFFFF) >> 32 - b].append(k)
        slots, first = [None] * size, [0] * (1 << b)
        for q, ks in sorted(buckets.items(), key=lambda x: -len(x[1])):
            if len({k & size - 1 for k in ks}) != len(ks):
                break
            for d in range(size):
                if all(slots[k + d & size - 1] is None for k in ks):
                    first[q] = d
                    for k in ks:
                        slots[k + d & size - 1] = k
                    break
            else:
                break
        else:
            return first, slots, mul, 32 - b, size - 1


_rc = None


def _emit(addrs):
    out, notes, size = [], [], 0
    for a in addrs:
        f = _rc.fns[a]
        if a == TASK_EXIT:
            continue
        e = Emit(_rc, f)
        t = e.text()
        if a == TASK_RUN:
            sig = e.signature()
            t = "static " + t.replace("N_task_run(", "N_task_run_body(", 1)
            args = ", ".join(("p_" if r >= 32 else "") + (GPR[r] if r < 32 else f"f{r - 32}") for r, _ in f.sig)
            t += TASK_C % dict(sig=sig, args=args, exit=TASK_EXIT)
        out.append(f"/* {a:08X} */\n{t}")
        notes += [f"{f.name}: {n}" for n in e.notes]
    return "\n".join(out), notes


def generate(rc, out, jobs):
    global _rc
    _rc = rc
    out.mkdir(parents=True, exist_ok=True)
    order = sorted(rc.fns)
    files, cur, begin = [], [], None
    for a in order:
        if cur and (a - begin >= CHUNK or a >> 24 != begin >> 24):
            files.append(cur)
            cur = []
        if not cur:
            begin = a
        cur.append(a)
    files.append(cur)
    with get_context("fork").Pool(jobs) as pool:
        texts = pool.map(_emit, files, 1)
    head = "/* Generated by cbfd/recomp.py. Translated from the ROM: do not commit. */\n#define RC_GENERATED\n" \
           '#include "rc.h"\n#include "rc_decl.h"\n\n'
    names = []
    notes = [f"{rc.fns[a].name}: {n}" for a in order for n in rc.fns[a].notes]
    notes += [f"HAND: {x}" for x in rc.hand_written()]
    for f in rc.fns.values():
        home = [pc for o, pc in f.dropped if o >= 0]
        if home:
            notes.append(f"HOME: {f.name} does not store its register arguments to 0-0xF(sp): " + " ".join(f"{x:08X}" for x in home))
        for o, pc in f.dropped:         # it can be a stack argument: the first call after it, and what that one reads
            i = next((i for b in f.blocks.values() for i in b.ins if i.pc >= pc and i.op == "call" and
                      i.pc < pc + 256 and i.so is not None and 16 <= o - i.so < 128), None)
            if i and o < 0:
                n = rc.callee(i.imm)[2]
                notes.append(f"DROPPED: {f.name} {pc:08X}: argument sp+{o - i.so:#x} of {rc.names.get(i.imm)}, which reads " +
                             (f"below +{n:#x}" if n else "no stack arguments"))

    def write(name, text):
        p = out / name
        if not p.exists() or p.read_text() != text:     # keep the time stamp, and with it the object file
            p.write_text(text)

    for fs, (t, n) in zip(files, texts):
        name = f"code_{fs[0]:08X}.c"
        names.append(name)
        notes += n
        write(name, head + t)
    decl = ["/* Generated by cbfd/recomp.py. */"]
    for a in order:
        decl.append(Emit(rc, rc.fns[a]).signature() + ";")
    C = {"v": "void", "i": "u32", "f": "f32", "d": "f64", "l": "u64"}
    for a, sig in sorted(rc.hle.items()):
        if sig:
            decl.append(f"{C[sig[0]]} hle_{rc.names[a]}({', '.join(C[c] for c in sig[1])});")
    for a in sorted(rc.hooks):
        decl.append(f"void hook_{rc.names[a]}(u32, u32, u32, u32);")
    write("rc_decl.h", "\n".join(decl) + "\n")

    table, thunks = {}, []
    for a, f in rc.fns.items():
        if f.taken:
            table[a] = f"N_{f.name}"
    for a, sig in sorted(rc.hle.items()):
        name = rc.names[a]
        table[a] = f"T_{name}"
        params = "u32 a0, u32 a1, u32 a2, u32 a3, f32 f12, f32 f14"
        if sig is None:
            table[a] = "T_drop"
            continue
        args, words, ints, fl = [], 0, False, 0
        for c in sig[1]:
            if c == "v":
                break
            n = 2 if c in "ld" else 1
            if n == 2:
                words += words & 1
            if c == "f" and not ints and words < 4:
                args.append(("f12", "f14")[fl])
                fl += 1
            else:
                ints = True
                w = lambda k: f"a{k}" if k < 4 else f"LW(SP, {4 * k})"
                e = w(words) if n == 1 else f"RC_PAIR({w(words)}, {w(words + 1)})"
                args.append(f"RC_FLOAT({e})" if c == "f" else f"RC_DOUBLE({e})" if c == "d" else e)
            words += n
        thunks.append(f"static {C[sig[0]]} T_{name}({params}) {{ {'return ' if sig[0] != 'v' else ''}hle_{name}({', '.join(args)}); }}")
    thunks.append("static u32 T_drop(void) { return 0; }")
    keys = {(a & 0x01FFFFFF) >> 2: v for a, v in table.items()}
    first, slots, mul, shift, mask = perfect_hash(list(keys))
    write("rc_hash.h", f"#define RC_HASH_MUL {mul:#x}u\n#define RC_HASH_SHIFT {shift}\n#define RC_HASH_MASK {mask:#x}u\n")
    islands = [i for s in rc.segs for i in s.islands]
    lo, hi = min(a for a, _ in islands), max(b for _, b in islands)
    lo, hi = lo & ~0xFFF, (hi + 0xFFF) & ~0xFFF
    data = bytearray(hi - lo)
    for a, b in islands:
        for s in rc.segs:
            if s.va <= a < s.end:
                data[a - lo:b - lo] = s.data[a - s.va:b - s.va]
    text, at = [], []
    pos = 0
    for a in order:
        at.append(pos)
        text.append(rc.fns[a].name)
        pos += len(rc.fns[a].name) + 1
    q = lambda v: ",".join(v)
    write("rc_tables.c", TABLES_C % dict(
        thunks="\n".join(thunks), hash1=q(map(str, first)),
        hash2=q("{1,0}" if k is None else f"{{{k << 2:#x},(void*){keys[k]}}}" for k in slots),
        name_addr=q(f"{a:#x}u" for a in order), name_fn=q(f"(void*)N_{rc.fns[a].name}" for a in order),
        name_at=q(map(str, at)), name_text="\n".join(f'"{n}\\0"' for n in text),
        island=q(map(str, data)), islands_doc=f"pages {lo:08X}-{hi:08X}, for plat_map({lo:#x}, copy, {hi - lo:#x})"
        .replace("%", "%%"), **{"is": lo, "ie": hi}))
    names.append("rc_tables.c")
    write("abi.json", json.dumps({       # for port/tests/recomp
        "functions": [[a, f.name, f.sig, sorted(f.fparams), list(f.ret.items()), f.rtype, int(f.weak)] for a, f in sorted(rc.fns.items())],
        "hle": [[a, rc.names[a], sig] for a, sig in sorted(rc.hle.items())], "hooks": sorted(rc.hooks),
        "islands": islands, "patches": sorted(rc.patched.items())}))
    write("files.mk", "GEN_C := " + " ".join(names) + "\n")
    for p in out.glob("code_*.c"):
        if p.name not in names:
            p.unlink()
    write("report.txt", "\n".join(notes + sorted(f"odd: {k}" for k in rc.odd)) + "\n")
    return notes


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("rom", nargs="?", default=str(ROOT / "roms" / "us.z64"))
    ap.add_argument("-o", "--out", default=str(ROOT / "build" / "gc" / "gen"))
    ap.add_argument("--hle", default=str(ROOT / "port" / "runtime" / "hle.def"))
    ap.add_argument("--patch", default=str(ROOT / "port" / "runtime" / "patch.def"))
    ap.add_argument("-j", "--jobs", type=int, default=2)
    ap.add_argument("--plain", action="store_true", help="do not optimise stack accesses (for tests)")
    ap.add_argument("--capture", action="store_true", help="count the calls and allow saving the state (port/tests/recomp/capture.c)")
    o = ap.parse_args(argv)
    t = time.time()
    rom = Rom(o.rom)
    if rom.build != "us":
        sys.exit("the port needs the US ROM")
    patches = {int(k, 16): int(v, 16) for k, v in parse_defs(o.patch).items()}
    rc = Recompiler(rom, parse_defs(o.hle), patches)
    rc.plain, rc.capture = o.plain, o.capture
    rc.run()
    rc.registers()
    rc.signatures()
    notes = generate(rc, Path(o.out), o.jobs)
    for m in rc.log:
        print("warning:", m)
    print(f"{len(rc.fns)} functions in {time.time() - t:.0f} s -> {o.out} ({len(notes)} notes in report.txt)")


def parse_defs(path):
    out = {}
    for line in Path(path).read_text().splitlines():
        line = line.split("#")[0].split()
        if len(line) >= 2:
            out[line[0]] = line[1]
    return out


if __name__ == "__main__":
    main()
