#!/usr/bin/env python3
"""Function names for the crash screen: names.py nm-output.txt names.c   (input: nm of the first link)"""
import re
import sys


def main(src, dst):
    seen = {}
    for line in open(src):
        m = re.match(r"([0-9a-f]{8}) [Tt] (\S+)$", line)
        if m and not m[2].startswith((".L", "_restgpr", "_savegpr", "_restfpr", "_savefpr")):
            seen.setdefault(int(m[1], 16), m[2])
    items = sorted(seen.items())
    with open(dst, "w") as f:
        f.write("typedef struct { unsigned address; const char *name; } Name;\n")
        f.write(f"const unsigned crash_name_count = {len(items)};\nconst Name crash_names[] = {{\n")
        f.writelines(f'{{0x{a:08X},"{re.sub(r"[^A-Za-z0-9_.]", "_", n)[:28]}"}},\n' for a, n in items)
        f.write("};\n")


if __name__ == "__main__":
    main(*sys.argv[1:])
