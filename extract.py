#!/usr/bin/env python3
"""Extract assets from your own Conker's Bad Fur Day ROM into /assets (git-ignored)."""
import argparse
import importlib
import json
import sys
import time
from pathlib import Path

from cbfd.rom import ROOT, Rom

MODULES = {"textures": "textures", "sprites": "sprites", "models": "models",
           "previews": "render", "audio": "audio", "text": "text"}
KINDS = list(MODULES)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("rom", nargs="+", help=".z64, .v64 or .n64 image of a supported build")
    ap.add_argument("--only", nargs="+", choices=KINDS, default=KINDS, metavar="KIND",
                    help="any of: " + ", ".join(KINDS))
    ap.add_argument("--out", type=Path, default=ROOT / "assets")
    args = ap.parse_args()
    failed = 0
    for path in args.rom:
        try:
            rom = Rom(path)
        except (OSError, ValueError) as e:
            sys.exit(f"{path}: {e}")
        out = args.out / rom.build
        out.mkdir(parents=True, exist_ok=True)
        print(f"{path}: {rom.info['title']} ({rom.build})")
        for kind in args.only:
            start = time.time()
            counts = importlib.import_module(f"cbfd.{MODULES[kind]}").extract(rom, out)
            failed += counts.get("failed", 0)
            print(f"  {kind} ({time.time() - start:.0f}s): {json.dumps(counts)}", flush=True)
    if failed:
        sys.exit(f"{failed} item(s) could not be extracted")


if __name__ == "__main__":
    main()
