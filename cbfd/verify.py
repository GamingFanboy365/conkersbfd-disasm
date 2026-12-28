"""Assemble asm/<build>/, link it, and compare the result with the ROM.

    python3 -m cbfd.verify roms/us.z64 [more ROMs]

Only the emitted .s files and link.ld feed the comparison. Needs mips-linux-gnu binutils.
"""
import json
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from .rom import ROOT, Rom

CACHE = ROOT / "config" / "progress.json"
AS = ["mips-linux-gnu-as", "-EB", "-mips3", "-mabi=32", "-mno-shared", "-no-pad-sections", "-W", "-o"]
LINE = re.compile(r"^\s+/\* [0-9A-F]{8} [0-9A-F]{8} \*/  (\S+)(.*)", re.M)


def run(cmd):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        raise RuntimeError(f"{cmd[0]} failed:\n" + (r.stderr or r.stdout)[:3000])


def verify(rom, asm=None):
    """{segment: byte counts}; `text` = instruction bytes, `word` = undecoded .word in text."""
    asm = asm or ROOT / "asm" / rom.build
    want = {"boot": rom.boot(), "game": rom.code, "game_data": rom.gdata, "debugger": rom.debugger()}
    files = sorted(asm.glob("*/*.s"))
    if not files:
        raise FileNotFoundError(f"{asm} is empty; run python3 -m cbfd.disasm first")
    out = {}
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        objs = [tmp / f"{f.parent.name}_{f.stem}.o" for f in files]
        with ThreadPoolExecutor() as pool:
            list(pool.map(lambda j: run(AS + [str(j[1]), str(j[0])]), zip(files, objs)))
        elf = tmp / "out.elf"
        run(["mips-linux-gnu-ld", "-EB", "-m", "elf32btsmip", "-e", "0", "-T", str(asm / "link.ld"),
             "-o", str(elf), *map(str, objs)])
        for seg, ref in want.items():
            got = b""
            for part in (seg, "boot_data") if seg == "boot" else (seg,):
                path = tmp / f"{part}.bin"
                run(["mips-linux-gnu-objcopy", "-O", "binary", "-j", f".{part}", str(elf), str(path)])
                got += path.read_bytes()
            same = sum(a == b for a, b in zip(got, ref)) if got != ref else len(ref)
            bad = next((i for i, (a, b) in enumerate(zip(got, ref)) if a != b), None)
            text = word = 0
            for f in asm.glob(f"{seg}/*.text.s"):
                for op, rest in LINE.findall(f.read_text()):
                    if op == ".word":
                        word += 4
                    elif "# padding" not in rest:
                        text += 4
            out[seg] = dict(size=len(ref), built=len(got), matched=same, text=text, word=word,
                            data=len(ref) - text - word, identical=got == ref, first_difference=bad)
    return out


def store(build, key, value):
    cache = json.loads(CACHE.read_text()) if CACHE.exists() else {}
    cache.setdefault(build, {})[key] = value
    CACHE.write_text(json.dumps(cache, indent=1, sort_keys=True) + "\n")


def main(argv=None):
    ok = True
    for path in (argv if argv is not None else sys.argv[1:]) or sorted((ROOT / "roms").glob("*.z64")):
        rom = Rom(path)
        result = verify(rom)
        store(rom.build, "verify", result)
        for seg, r in result.items():
            ok &= r["identical"]
            where = "" if r["identical"] else f"  FIRST DIFFERENCE at +{r['first_difference'] or r['built']:#x}"
            print(f"{rom.build:5} {seg:9} {r['matched']}/{r['size']} bytes match "
                  f"({r['text']} instruction bytes, {r['word']} undecoded, {r['data']} data/padding){where}")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
