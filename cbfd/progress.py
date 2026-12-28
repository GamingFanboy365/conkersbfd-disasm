"""Match functions between builds, carry names across, and report progress.

    python3 -m cbfd.progress            refresh README.md (from ROMs if present, else cache)
    python3 -m cbfd.progress propagate  copy hand-made names to the builds where they match
    python3 -m cbfd.progress matches    print how many functions match between builds
"""
import json
import re
import sys
from collections import Counter, defaultdict
from difflib import SequenceMatcher
from itertools import combinations

from .disasm import JR_RA, Program, load_symbols
from .rom import BUILDS, ROOT, Rom
from .verify import CACHE, store

README = ROOT / "README.md"
COPIED = re.compile(r"same function as (\w+) 0x([0-9A-F]{8})")
TENTATIVE = re.compile(r"tentative\b|same function as .*\btentative$")
SEGMENTS = ("boot", "game", "debugger")


# -- matching ---------------------------------------------------------------
class Shapes:
    """Three views of each function's code, from strict to loose.

    0: every bit except call targets and paired %hi/%lo immediates
    1: also without immediates;  2: only the operations, in order"""

    def __init__(self, p):
        self.p, self.order = p, p.starts
        self.index = {a: i for i, a in enumerate(self.order)}
        self.forms, self.calls = ({}, {}, {}), {}
        for a in self.order:
            s = p.segment(a)
            strict, regs, ops, calls = [], [], [], []
            for x in range(a, p.ends[a], 4):
                w = s.words[x - s.va >> 2]
                op = w >> 26
                f = op << 8 | (w & 63 if op == 0 else w >> 16 & 31 if op == 1 else
                               w >> 21 & 31 if op in (16, 17) else 0)
                if op in (2, 3):
                    strict.append(op << 26)
                    calls.append(p.jump_target(w, x))
                elif x in p.refs:
                    strict.append(w & 0xFFFF0000)
                    if p.refs[x][0] == "lo":
                        calls.append(p.canon(p.refs[x][1]))
                else:
                    strict.append(w)
                regs.append(w if op in (0, 17) else w & 0xFFFF0000 if op not in (2, 3) else op)
                ops.append(f)
            for form, v in zip(self.forms, (strict, regs, ops)):
                form[a] = tuple(v)
            self.calls[a] = calls

    def trivial(self, a):
        return len(self.forms[0][a]) < 4 or self.forms[0][a][0] == JR_RA


def match(x, y):
    """{address in x: (address in y, how)}.

    how: "unique" = shape found once in each build, "caller" = called from the same place
    in matching callers, "neighbour" = next to a match and alike."""
    fwd, back = {}, {}

    def pair(a, b, how):
        if a in fwd or b in back:
            return False
        fwd[a], back[b] = (b, how), a
        return True

    def likeness(a, b):
        f, g = x.forms[2][a], y.forms[2][b]
        return 1 if f == g else SequenceMatcher(None, f, g, autojunk=False).ratio()

    def unique(level, size, split=True):
        # split: count boot, game and debugger copies apart (libraries are linked twice)
        here, there = defaultdict(list), defaultdict(list)
        for s, d, done in ((x, here, fwd), (y, there, back)):
            for a in s.order:
                if a not in done and len(s.forms[level][a]) >= size:
                    d[split and a >> 24, s.forms[level][a]].append(a)
        return sum(pair(v[0], there[k][0], "unique") for k, v in here.items()
                   if len(v) == 1 and len(there.get(k, ())) == 1)

    def callers():
        votes = defaultdict(Counter)
        for a, (b, _) in fwd.items():
            if x.forms[2][a] == y.forms[2][b] and len(x.calls[a]) == len(y.calls[b]):
                for t, u in zip(x.calls[a], y.calls[b]):
                    if t in x.index and u in y.index:
                        votes[t][u] += 1
        reverse = defaultdict(set)
        for t, c in votes.items():
            for u in c:
                reverse[u].add(t)
        n = 0
        for t, c in votes.items():
            u = next(iter(c))
            if len(c) == len(reverse[u]) == 1 and t not in fwd and u not in back:
                # the call may have been changed to another function: ask for some likeness
                n += likeness(t, u) >= 0.6 and pair(t, u, "caller")
        return n

    def neighbours(near):
        n = 0
        for step in (1, -1):
            todo = list(fwd.items())
            while todo:
                a, (b, _) = todo.pop()
                i, j = x.index[a] + step, y.index[b] + step
                if not (0 <= i < len(x.order) and 0 <= j < len(y.order)):
                    continue
                a, b = x.order[i], y.order[j]
                if a in fwd or b in back:
                    continue
                f, g = x.forms[2][a], y.forms[2][b]
                alike = f == g
                if near and not alike and min(len(f), len(g)) >= 12:
                    alike = likeness(a, b) >= 0.8
                if alike and pair(a, b, "neighbour"):
                    n += 1
                    todo.append((a, fwd[a]))
        return n

    unique(0, 6)
    unique(1, 8)
    while callers() + neighbours(False) + unique(2, 16):
        pass
    while unique(0, 6, False) + unique(2, 16, False) + callers() + neighbours(False):
        pass
    while neighbours(True) + callers() + unique(2, 16):
        pass
    return fwd


def analyse():
    """{build: Program} for every ROM in roms/ (whatever the files are called)."""
    out = {}
    for path in sorted((ROOT / "roms").glob("*")):
        try:
            rom = Rom(path)
        except (ValueError, OSError):
            continue
        out[rom.build] = Program(rom)
    return {b: out[b] for b in BUILDS if b in out}


def matches(programs):
    """Match every pair of builds; store counts in the cache."""
    shapes = {b: Shapes(p) for b, p in programs.items()}
    found = {}
    for a, b in combinations(shapes, 2):
        m = found[a, b] = match(shapes[a], shapes[b])
        x, y = shapes[a], shapes[b]
        same = sum(x.forms[0][f] == y.forms[0][g] for f, (g, _) in m.items())
        shape = sum(x.forms[2][f] == y.forms[2][g] for f, (g, _) in m.items())
        store(a, f"match_{b}", dict(
            functions=[len(x.order), len(y.order)], matched=len(m), identical=same,
            same_operations=shape - same, changed=len(m) - shape,
            how=dict(Counter(h for _, h in m.values()))))
    return shapes, found


# -- names ------------------------------------------------------------------
def propagate(programs):
    """Rewrite the propagated part of config/symbols/*.txt from the hand-made part."""
    shapes, found = matches(programs)
    link = defaultdict(dict)
    for (a, b), m in found.items():
        for f, (g, how) in m.items():
            link[a, f][b] = (g, how)
            link[b, g][a] = (f, how)
    manual = {b: {a: v for a, v in load_symbols(b).items() if not COPIED.match(v[1])}
              for b in programs}
    result = {b: dict(v) for b, v in manual.items()}
    skipped = []
    for source in programs:
        for address, (name, reason) in sorted(manual[source].items()):
            for target, (g, how) in link[source, address].items():
                have = result[target].get(g)
                if have:
                    if have[0] != name:
                        skipped.append(f"{target} 0x{g:08X}: {have[0]} / {name}")
                elif name in {n for n, _ in result[target].values()}:
                    skipped.append(f"{target}: {name} already used")
                else:
                    f0 = shapes[source].forms[0][address] == shapes[target].forms[0][g]
                    result[target][g] = (name, f"same function as {source} 0x{address:08X} "
                                               f"({'identical' if f0 else 'similar'} code, {how})"
                                               + ("; tentative" if TENTATIVE.match(reason) else ""))
    for b, table in result.items():
        lines = [f"{n} = 0x{a:08X}; // {why}" for a, (n, why) in sorted(table.items())]
        (ROOT / "config" / "symbols" / f"{b}.txt").write_text("\n".join(lines) + "\n")
        print(f"{b}: {len(manual[b])} named by hand, {len(table) - len(manual[b])} carried over")
    for s in skipped:
        print("conflict:", s)


# -- metrics ----------------------------------------------------------------
def measure(programs):
    for build, p in programs.items():
        names = load_symbols(build)
        starts = set(p.starts)
        per = {}
        for s in p.segments:
            if s.name in SEGMENTS:
                f = [a for a, _ in s.funcs]
                per[s.name] = dict(functions=len(f), named=sum(a in names for a in f),
                                   bytes=sum(b - a for a, b in s.funcs),
                                   named_bytes=sum(b - a for a, b in s.funcs if a in names))
        stray = [f"0x{a:08X}" for a in names if a not in starts]
        if stray:
            print(f"{build}: names not at a function start: {', '.join(stray)}")
        store(build, "functions", per)
        by_hand = sum(not COPIED.match(names[a][1]) for a in names if a in starts)
        store(build, "named_by_hand", by_hand)
        store(build, "tentative", sum(bool(TENTATIVE.match(names[a][1])) for a in names if a in starts))


def table(cache):
    """Markdown for the README. A segment counts as verified only if all of it matched."""
    out = ["| Build | Functions named | Of these, tentative | Functions found | Code bytes disassembled | Verified against ROM |",
           "| --- | --- | --- | --- | --- | --- |"]
    for build in BUILDS:
        c = cache.get(build, {})
        if "functions" not in c:
            continue
        f = c["functions"].values()
        named, total = sum(s["named"] for s in f), sum(s["functions"] for s in f)
        v = [c["verify"][s] for s in SEGMENTS] if "verify" in c else []
        code = sum(s["text"] for s in v)
        done = sum(s["text"] for s in v if s["identical"])
        word = sum(s["word"] for s in v)
        out.append(f"| {BUILDS[build]['title']} | **{named}** ({100 * named / total:.1f}%) | {c.get('tentative', 0)} | {total} | "
                   + (f"{code:,}" + (f" (+{word:,} undecoded)" if word else "")
                      + f" | {done:,} ({100 * done / code:.0f}%) |" if code else "not measured | - |"))
    return "\n".join(out)


def update_readme(cache, path=README):
    text = path.read_text()
    new, n = re.subn(r"(<!-- progress:start -->).*?(<!-- progress:end -->)",
                     lambda m: f"{m[1]}\n{table(cache)}\n{m[2]}", text, flags=re.S)
    if n != 1:
        raise SystemExit(f"{path} needs exactly one progress:start/progress:end block, found {n}")
    if new != text:
        path.write_text(new)


def main(argv=None):
    args = argv if argv is not None else sys.argv[1:]
    programs = analyse()
    if args and args[0] in ("propagate", "matches"):
        if len(programs) < 2:
            raise SystemExit("matching needs at least two ROMs in roms/")
        if args[0] == "propagate":
            propagate(programs)
        else:
            matches(programs)
        cache = json.loads(CACHE.read_text())
        for a in cache:
            for key, m in cache[a].items():
                if key.startswith("match_"):
                    print(f"{a}/{key[6:]}: {m}")
    if programs:
        measure(programs)
    if not CACHE.exists():
        raise SystemExit("no ROMs and no cached numbers in config/progress.json")
    cache = json.loads(CACHE.read_text())
    print(table(cache))
    if README.exists():
        update_readme(cache)


if __name__ == "__main__":
    main()
