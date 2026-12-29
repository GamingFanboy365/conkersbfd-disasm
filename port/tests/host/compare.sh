#!/bin/bash
# compare.sh <directory> <frames to run> <frames to compare, e.g. 60,200,400> [input script] [poke script]
# The original game in mupen64plus against the test host, frame by frame. Needs DISPLAY, gcc, the mupen64plus headers and plugins.
set -e
here=$(cd "$(dirname "$0")" && pwd); root=$here/../../..
out=$(mkdir -p "$1" && cd "$1" && pwd); frames=$2 list=$3
rom=$(realpath "${ROM:-$root/roms/us.z64}"); game=${GAME:-$root/build/host/game}
export INPUT=${4:-/dev/null}; [ -n "$5" ] && export POKE=$5
rm -f "$out"/ref_*.bin "$out"/task_*.bin
for p in rsp input; do gcc -shared -fPIC -O2 -o "$out/$p.so" "$here/emu/$p.c" -ldl; done
for try in 1 2 3; do            # the emulator's video plugin sometimes fails to start
    FRAMES=$out/frames.txt DUMP=$list DUMP_DIR=$out python3 "$here/emu/run.py" "$rom" "$out" "$frames" && break
done
awk '{print $2}' "$out/frames.txt" > "$out/dt.txt"
ROM=$rom N64_HEAP=1 INPUT_FRAMES=1 DT=$out/dt.txt DUMP=$list DUMP_DIR=$out STATUS=600 \
    VBLANKS=$(awk '{n += $1} END {print n + 600}' "$out/dt.txt") ${RUN:-qemu-ppc-static} "$game" > "$out/host.log" || echo "host: see $out/host.log"
python3 "$here/compare.py" $VERBOSE "$out"
