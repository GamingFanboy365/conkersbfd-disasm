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
n=0
while :; do                     # the emulator's video plugin sometimes fails to start
    FRAMES=$out/frames.txt DUMP=$list DUMP_DIR=$out python3 "$here/emu/run.py" "$rom" "$out" "$frames" && break
    [ -s "$out/frames.txt" ] || [ $((n += 1)) -gt 3 ] && break
done
awk '{print $2}' "$out/frames.txt" > "$out/dt.txt"
run() {
    ROM=$rom N64_HEAP=1 INPUT_FRAMES=1 DT=$out/dt.txt DUMP=$list DUMP_DIR=$1 STATUS=600 \
        VBLANKS=$(awk '{n += $1} END {print n + 600}' "$out/dt.txt") ${RUN:-qemu-ppc-static} "$2" > "$1/host.log" || echo "host: see $1/host.log"
}
mkdir -p "$out/fill" "$out/fill2"; rm -f "$out"/fill/task_*.bin "$out"/fill2/task_*.bin
run "$out" "$game"
if [ -z "$NOFILL" ]; then     # finds memory that the game never initialises, see compare.py and README.md (FILLGAME)
    FILL=165 run "$out/fill" "${FILLGAME:-$game}"
    FILL=90 run "$out/fill2" "${FILLGAME2:-${FILLGAME:-$game}}"
fi
python3 "$here/compare.py" $VERBOSE "$out"
