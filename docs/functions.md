# Functions

Every number here was computed from the four supported ROMs by the tools below. Addresses are for the retail USA build unless another build is named.

```sh
python3 -m cbfd.disasm              # roms/*.z64 -> asm/<build>/ (git-ignored, about 130 MB)
python3 -m cbfd.verify              # assemble, link, compare with the ROM
python3 -m cbfd.progress propagate  # carry names to the other builds
python3 -m cbfd.progress            # recount, refresh the README table
```

`cbfd.progress` also works without ROMs, from the numbers saved in `config/progress.json`.

## Where the code runs

| Segment | Address | Contents |
| --- | --- | --- |
| boot | `0x80001000`, run at `0x10001000` | startup, exceptions, pager, inflate, libultra, audio library, RSP microcode |
| game | `0x15000000` | game code, paged in 4 KB at a time by the TLB miss handler |
| debugger | `0x16000000` | crash screens, loaded by `debugger_load` after an exception |

- `tlb_map_boot_alias` maps physical memory at `0x10000000`, and `boot_main` is entered through that mapping. Every `jal` to boot code therefore targets `0x1000xxxx`. Symbols keep their `0x8000xxxx` address.
- The game segment is code to its end. The exceptions are two data islands inside hand-written assembly, `0x150A9C3C` (`0x834` bytes) and `0x150AA98C` (`0x14` bytes). The other builds have the same two. Constants, strings and jump tables are in the game data segment.
- CPU code in boot ends at `0x800290D0`, where the RSP boot code starts. RSP code is written as data, not disassembled. In the two prototypes most of libultra and the audio library is in the game segment, so their boot segment is much smaller.
- Several libultra files are linked twice, in boot and in game, and the debugger has its own copies of some.

## Disassembly and check

Output is split into functions, with labels, jump tables and `%hi`/`%lo` pairs where a pair could be followed. A pair that could not be followed keeps its plain number. A word that is not a valid instruction would be written as `.word` and counted apart; there are none in the code of any build.

`cbfd.verify` assembles the files in `asm/` with GNU `as`, links them, and compares each segment with the ROM. All segments of all four builds are identical. Changing one immediate, replacing one instruction or removing one line in a copy makes the check fail.

A byte match shows that the text is a faithful listing. It does not show that every function boundary is right. In the hand-written assembly near `0x150A3000`-`0x150AF000`, functions share code and have several entry points, so boundaries there are the least certain.

## Names

`config/symbols/<build>.txt` holds `name = 0xADDRESS; // evidence`. Only names in these files count as named. Labels such as `F80003C40` are made by the tool and do not count.

- Names of library functions are the libultra and audio library names, given where registers, constants, structure and callers agree.
- Names taken from the game's own strings are used as they stand, for example `effects_impact_lava`.
- Other names are ours, in lower case, and describe what the code does.
- `_game`, `_debugger` and `_static` mark a second copy of a named function. The USA build has 50 of these among its 388 names, which leaves 338 different functions.
- A name carried over from another build says so in its comment, with the address it came from. Edit the original line, then run `propagate` again.

Most of the named functions are library, startup and debugger code. Little of the game's own code is named yet.

## Matching between builds

Functions are compared with jump targets and address halves removed. A match needs one of:

1. a shape found exactly once in each build;
2. a call from the same place in two matching functions, with at least 60% similar instructions;
3. a position next to a match, with the same or at least 80% similar instructions.

| Builds | Matched | Identical | Same instructions, other constants or registers | Changed |
| --- | --- | --- | --- | --- |
| USA / Europe | 5949 | 5784 | 105 | 60 |
| USA / debug | 5650 | 3473 | 1181 | 996 |
| USA / ECTS | 4803 | 2429 | 1198 | 1176 |
| Europe / debug | 5643 | 3445 | 1186 | 1012 |
| Europe / ECTS | 4795 | 2419 | 1194 | 1182 |
| debug / ECTS | 5070 | 2808 | 1328 | 934 |

"Identical" ignores jump targets and address halves.

Going from one build to another directly or through a third gives the same answer, except for up to 7 functions on the routes that use the debug-ECTS match. Functions that differ only in a constant can be confused this way, so the constants of all carried names were compared. One was wrong (`alSynSetFXMix` in the debug build) and is now set by hand.

## Only in the prototypes

These have no match in either retail build. That means "not matched", not "proved absent": a function that was rewritten also lands here.

| Build | No retail match | No match in any other build |
| --- | --- | --- |
| debug | 261 | 76 |
| ECTS | 774 | 494 |

The clear cases, by their strings (debug addresses):

| Function | Address | What it shows |
| --- | --- | --- |
| `debugger_draw_virtual_memory` | `0x160004C4` | page faults, TLB, interrupt history |
| `debugger_draw_memory` | `0x16000DB0` | memory view that knows about unloaded pages |
| `debugger_draw_movement_obj` and five more | `0x16001510`-`0x16001F68` | characters, tunes, sounds, zones, objects, cameras |
| `debugger_draw_soak_test`, `debugger_draw_task_working_set` | `0x16002554`, `0x160025F0` | soak test and loaded tasks |
| `debugger_fields_*` | `0x16003704`-`0x16007E04` | field names and offsets of those structures |
| `debugger_draw_heap` | `0x16008210` | heap map |
| `draw_memory_usage` | `0x1503FA64` | free memory and frame rate |
| `soak_test_draw` | `0x150413E8` | automatic test of levels and chapters |
| `legal_screen_draw` | `0x151ED678` | legal text |

ECTS has the character, tune, sound and zone pages and the heap map, but no match for the object, camera, soak test and working set pages.

`tweak_int` takes a variable name, a range, a default, a source file and a line number. It only returns the default, in all four builds, but the names and paths passed to it are still in the ROM.

## Not known

- Most game functions have no name.
- For 161 USA functions no call and no pointer was found. They may be unused.
- Jumps through a register that are neither returns nor recognised jump tables are left as they are: 29 in the USA, Europe and debug builds, 41 in ECTS. Nearly all are in hand-written assembly.
