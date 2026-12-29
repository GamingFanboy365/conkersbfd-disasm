#!/usr/bin/env python3
"""What the captured calls prove: coverage.py <abi.json> <counts of capture.c>=<output of difftest -v>...

A function counts as proved when at least one captured call gave the same result and none a different one. The share is of
all calls that the running game made."""
import json
import re
import struct
import sys

fns = json.load(open(sys.argv[1]))["functions"]
same, bad, calls = set(), {}, {}
for arg in sys.argv[2:]:
    counts, out = arg.split("=")
    d = open(counts, "rb").read()
    n = len(d) // 8
    left, due = struct.unpack(f">{n}I", d[:4 * n]), struct.unpack(f">{n}I", d[4 * n:])
    for k, f in enumerate(fns):
        calls[f[1]] = calls.get(f[1], 0) + due[k] - left[k]
    for m in re.finditer(r"^(\S+) (?:call|seed) \d+: (.*?),", open(out).read(), re.M):
        if m[2] == "same":
            same.add(m[1])
        elif m[2] == "DIFFERENT":
            bad[m[1]] = bad.get(m[1], 0) + 1
total = sum(calls.values())
ran = [f for f in calls if calls[f]]
proved = [f for f in ran if f in same and f not in bad]
print(f"{len(ran)} functions ran, {total} calls; proved: {len(proved)} functions, {100 * sum(calls[f] for f in proved) / total:.2f} % of the calls")
rest = sorted((f for f in ran if f not in proved), key=lambda f: -calls[f])
for f in rest[:60]:
    print(f"  {calls[f]:9} {f}{' DIFFERENT' if f in bad else ''}")
