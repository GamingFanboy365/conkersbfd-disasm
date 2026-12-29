# Test host

Runs the recompiled game without a console: a Linux program for 32-bit PowerPC, started with `qemu-ppc-static`. There is no picture and no sound; graphics and audio
tasks are counted and can be written to files. Time is counted, not measured: it moves while no N64 thread can run, so a run gives the same result each time.

    make                    build/host/game, needs the C files of cbfd/recomp.py in build/gc/gen
    make STRICT=1           with checks: memory filled with a pattern, thread stacks looked at in every system call
    make test               tests of threads, messages, timers and inflate; needs only the ROM

Settings are environment variables:

| Name | Meaning |
| --- | --- |
| `ROM` | the US ROM |
| `VBLANKS` | stop after this many vertical blanks |
| `INPUT` | file with controller input: `<first vblank> <last vblank> <buttons joined with + or -> <stick x> <stick y> [pad]` |
| `INPUT_FRAMES` | the numbers in `INPUT` are game frames instead of vertical blanks |
| `DT` | file with the length of every game frame in vertical blanks, logged from an N64 or emulator; makes runs comparable frame by frame |
| `N64_HEAP` | 1: allocate the block the N64 uses for code pages, so that heap addresses are the same; at the end it says whether anything wrote there |
| `NOTE` | file for the table that `rom_note_write` stores; without it `rom_note_read` returns 0 |
| `EEPROM` | file for the 2 KB save memory |
| `ROM_TRACE` | file for one line per ROM read: game frame, vblank, offset, length, N64 thread, return addresses (innermost first); `hint` lines are `rom_hint` calls |
| `ROM_DELAY` | each read takes up to this many milliseconds (random) |
| `SEED` | start value of the random delays |
| `DUMP`, `DUMP_DIR` | write the graphics tasks of these frames |
| `POKE` | file with lines `<game frame> <address> <hex bytes>` written to N64 memory at that frame, for example to jump to a level |
| `FILL` | byte value written into every new block of the game's heap, see below |
| `CLOCK` | start the CPU clock this many microseconds later; effects that take random values from the clock then differ |
| `WATCH`, `WATCH_FRAME` | address of a word in N64 memory: log which functions change it, from this frame on; needs the instrumented library described below |
| `STATUS` | print the state every so many vertical blanks |
| `QUIET` | fewer messages |

## Comparing with the original game

    DISPLAY=:1 ./compare.sh <directory> <frames to run> <frames to compare, 60,200,400> [input script] [poke script]

runs the original in mupen64plus and the port with the same input, takes the 4 MB of memory at the start of the same graphics tasks from both, and
compares them with `compare.py`: display lists command by command with their matrices, vertices, lights and textures, both random seeds, and the
records of characters, objects, cameras, props, effects and lights. `VERBOSE=-v` lists the single places. It needs gcc, mupen64plus with its headers
and plugins and the ROM. Nothing of the game is in these files; the output is, so it belongs in a directory that git ignores.

- `emu/rsp.c` takes the place of the emulator's RSP plugin: logs the length of each game frame, writes memory, applies the poke script.
- `emu/input.c` reads the same controller script as the test host. `emu/run.py` starts and stops the emulator (`LIMIT` in seconds).
- Use `CPU=0`, the emulator's plain interpreter. The default, `CPU=2`, is faster but gives other results for a division by 0 and stops at 0x80000000 / -1.
- `NOPICTURE=1` keeps the display lists from the video plugin: faster, and the Rice plugin crashes on some of them (level 53).
- The host then runs with `DT` (the logged frame lengths) and `N64_HEAP=1`. In this mode it also clears the last 8 KB of memory after each inflate,
  as the original does by using them as work memory; that costs the original its shadows in some frames.
- Two more runs with `FILL` find memory that the game never initialises. Bytes that differ between them are garbage in the original too and count as
  equal; `never set by the game` names what of it reaches the display lists.

The heap pattern alone does not cover values that a function leaves unset on the N64 stack. For these, compile the game a second time and pass the
program as `FILLGAME`:

    make -f port/gen.mk HOST=ppc-linux OBJ=<dir> OPT="-O1 -finstrument-functions -finstrument-functions-exclude-file-list=rc.h,port.h" <dir>/librecomp.a
    make -C port/tests/host OUT=<other dir> LIB=<dir>/librecomp.a

`FILL` then also goes below the game thread's N64 stack pointer at every function start. A store that the recompiler left out by mistake shows up the
same way: the value depends on the pattern. `NOFILL=1` leaves these two runs out. `FILLGAME2` is the program of the second run, `FILLGAME` if not set.
Values that the recompiler keeps in C variables are not covered: what an unset one holds depends on the compiler and on `OPT`, so a test at `-O1` says
nothing about the `-O2` build.

Differences that are no fault of the port, seen in walking and multiplayer runs:

- Emulator runs differ in the length of single frames, so scene changes move by some frames from run to run.
- Many effects start from the CPU clock. Two runs of the port with different `CLOCK` differ in the same places.
- A sound that is asked for while it still plays makes no random call. The random seeds then part when a sound ends at another moment inside a frame:
  the N64 needs several vertical blanks for a frame, the test host none. Two runs of the port with a different `ROM_DELAY` part in the same way.
- The shadow in the first frame after loading, see the 8 KB above: the imitation is not exact.
