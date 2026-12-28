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
| `STATUS` | print the state every so many vertical blanks |
| `QUIET` | fewer messages |
