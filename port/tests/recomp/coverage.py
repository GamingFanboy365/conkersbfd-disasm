#!/usr/bin/env python3
"""What the captured calls prove: coverage.py <abi.json> <counts of capture.c>=<output of difftest -r -v -k>...
                                            [<output of difftest -v with random states>...]

A function is proved when captured calls of it gave the same result and none a different one. It is covered through a caller
when it has no own passed call, but a passed call of another function executed it (difftest -k names the first such call).
All other functions that ran are listed: nothing says that they are right. Then the functions that never ran in the game; for
them there are only tests with random states, which often end early."""
import json
import re
import struct
import sys

fns = json.load(open(sys.argv[1]))["functions"]
same, bad, calls, why, reach, rand = {}, {}, {}, {}, {}, {}
for arg in sys.argv[2:]:
    if "=" not in arg:
        for m in re.finditer(r"^(\S+) seed (\d+): (.*?), (\d+) steps", open(arg).read(), re.M):
            r = rand.setdefault(m[1], [0, 0, 0])
            r[0 if m[3] == "same" else 1 if m[3] == "DIFFERENT" else 2] += 1
        continue
    counts, out = arg.split("=")
    d = open(counts, "rb").read()
    n = len(d) // 8
    left, due = struct.unpack(f">{n}I", d[:4 * n]), struct.unpack(f">{n}I", d[4 * n:])
    for k, f in enumerate(fns):
        calls[f[1]] = calls.get(f[1], 0) + due[k] - left[k]
    text = open(out).read()
    for m in re.finditer(r"^(\S+) call (\d+): (.*?), \d+ steps", text, re.M):
        if m[3].startswith("same"):
            same[m[1]] = same.get(m[1], 0) + 1
        elif m[3] == "DIFFERENT":
            bad[m[1]] = bad.get(m[1], 0) + 1
        else:
            why[m[1]] = m[3]
    for m in re.finditer(r"^REACH (\S+) through (\S+) call (\d+)", text, re.M):
        reach.setdefault(m[1], (m[2], m[3], out))
total = sum(calls.values())
ran = sorted((f for f in calls if calls[f]), key=lambda f: -calls[f])
share = lambda v: f"{len(v)} functions, {100 * sum(calls[f] for f in v) / total:.3f} % of the calls"
proved = [f for f in ran if f in same and f not in bad]
through = [f for f in ran if f not in same and f not in bad and f in reach]
rest = [f for f in ran if f not in same and f not in bad and f not in reach]
print(f"ran: {len(ran)} functions, {total} calls")
print("same in all sampled calls:", share(proved))
print("different in a sampled call:", share([f for f in ran if f in bad]))
for f in ran:
    if f in bad:
        print(f"  {calls[f]:9} {f}: {bad[f]} different, {same.get(f, 0)} the same")
print("not testable alone, covered through a caller:", share(through))
for f in through:
    print(f"  {calls[f]:9} {f}: {why.get(f, 'no captured call')}; through {reach[f][0]} call {reach[f][1]} ({reach[f][2].split('/')[-1]})")
print("ran, but nothing covers them:", share(rest))
for f in rest:
    print(f"  {calls[f]:9} {f}: {why.get(f, 'no captured call')}")
never = [f[1] for f in fns if not calls.get(f[1])]
good = [f for f in never if rand.get(f, [0, 0, 0])[0] and not rand[f][1]]
odd = [f for f in never if rand.get(f, [0, 0, 0])[1]]
print(f"never ran: {len(never)} functions; {len(good)} of them the same with random states")
for title, v in (("never ran, different with random states", odd),
                 ("never ran, no random state got to the end", [f for f in never if f not in good and f not in odd]),
                 ("never ran, the same with random states", good)):
    print(f"{title}: {len(v)} functions")
    print("".join(f"  {f}\n" for f in v), end="")
