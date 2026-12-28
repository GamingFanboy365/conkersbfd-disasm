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
- An evidence comment that starts with `tentative:` marks a name that is only the best reading of the code. These are counted apart. Names were given by reading the code, tables, strings and textures; hardly any were checked in the running game.
- `_game`, `_debugger` and `_static` mark a second copy of a named function. In `save_*_game`, `task_*_game` and the `front_end_*` names, "game" has its normal meaning.
- A name carried over from another build says so in its comment, with the address it came from. Edit the original line, then run `propagate` again.

The counts per build are in the [README](../README.md). All functions of all four builds are named. The USA build was named by hand, and the tool carried most names over to the others. What it could not match was named by hand: 5 functions in Europe, about 230 in debug and about 600 in ECTS. A comment that says "earlier version of us" marks a prototype function that does the same job with different code.

The Europe build has 2 functions that the USA build lacks, debug has 96 and ECTS has 169 (60 of them shared by both prototypes). Those are features that were removed or rewritten; the interesting ones are in [Unused and cut content](unused-content.md#systems-removed-before-retail).

Names that say what an effect looks like (`liquid_*`, `puff_*`, `streak_*`, `context_icon_*`, `lightning_*`, `splash_watch_*`) come from its textures, colours and movement in the code. They were not compared with the running game and are the least certain.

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

Structure fields cause the same mistake: later fields of a character are 4 or 8 bytes lower in the prototypes, so a one-line setter can look identical to the setter of a different field. Function tables give a separate check, since the same entry should hold the same function in every build. USA and Europe agree in all 438 entries compared. In the prototypes this check and a check of the address order found names on the wrong function. Those were corrected by hand. The small carried functions were also compared by a script that allows for the shifted fields. Functions that do nothing look the same everywhere, so only their caller or table entry tells them apart.

## Game systems

Worked out from the code. Field names in quotes are printed by the debug build's own debugger. Addresses and offsets are for the USA build.

### Main structures

| What | Where | Size | Some fields |
| --- | --- | --- | --- |
| characters | `0x800CC2D0`, 25 | `0x32C` | +0 "type", +4 "character_type", +0x14 position, +0x20 "yspd", +0x3B "unique_id", +0x3C "speed", +0x124 "owner", +0x125 "imune", +0x1CA "energy", +0x1D4 bone matrices, +0x218 script, +0x2D0 animation state, +0x318 "CameraPtr", +0x31C "mv", the player data |
| objects | pointer `0x800DBEF4`, count `0x800DBEF0` | `0xA0` | +0 angles, +0x10 position, +0x2C scale, +0x38 frame function, +0x72 "unique_id", +0x78 touch function |
| cameras | pointer `0x800DBFF0` | `0x9A0` | +0x2C "Mode", +0x2F8 eye, +0x35C floor height, +0x380 angle, +0x3D0 character |
| viewports | pointer `0x800BE628` | `0x180` | +0xC to +0x10 scale, +0x24 to +0x30 edges |
| zones | `0x800D20FC` | `0x30` | spawn state `0x800D210C`, timers `0x800D2110` |
| markers | `0x800D3098`, count `0x800D3094` | `0x34` | +6 radius, +8 height, +0x14 off, +0x15 type (high six bits) and shape (low two: cylinder, sphere, box, plane) |
| racers | `0x800872A0` | `0x84` | waypoints at `0x800D2350` |
| lights | list `0x800DCD78` | `0x34` | base light `0x800DCD20` |
| positioned sounds | `0x80041FE0`, 32 | `0x30` | sound, position, reach, owner; listeners at `0x80041F68` |

In the prototypes a character is `0x328` (debug) or `0x324` (ECTS) bytes.

### Function tables

| Table | Entries | Index |
| --- | --- | --- |
| `0x80086014` | | character movement by type |
| `0x80086730` | `0xD5` | character script commands, 5 bytes each |
| `0x800863FC` | `0xA5` | animation events; event `0x5A` uses the table at `0x80086150` |
| `0x8008630C` | 60 | routines run during or at the end of an animation |
| `0x80086694` | 37 | reaction to a hit, by hit type |
| `0x800841C0` | | props attached to a character |
| `0x80088420`, `0x8008845C`, `0x80088498`, `0x800884D4` | 15 each | tasks: create, remove, query, command, by kind - 1 |
| `0x8008B090` | | hazard of a marker, by its value |
| `0x8008B4A8` | `0x69` | effect types, `0x34` bytes each: two updates, draw, message, two delete functions |
| `0x8008FDEC`, `0x8008FFC0`, `0x8008FFF4` | 12 each | front end state: update, draw, overlay |

### Tasks

`task_run` (`0x150ADAF0`) interprets a stack language of 16-bit words with `0x26` operators. Its built-in functions are at `0x800886A4`. A handle holds a kind in its top four bits and a number in the other twelve:

| Kind | Meaning | Kind | Meaning |
| --- | --- | --- | --- |
| 1 | cutscene | 8 | swarm |
| 2 | character | 9 | camera |
| 3 | object | `0xA` | music |
| 4 | marker | `0xB` | timer |
| 5 | tasks and general | `0xE` | effect |
| 6 | speech | `0xF` | race, bots, HUD, score |
| 7 | sound | | |

The task table is at `0x80087430` (`0xCC` entries of `0x14` bytes, +0xC tasks required, +0x10 tasks linked). Finished tasks are bits at `0x800D2E4C`.

### Cutscenes

There are two slots. Each has a state (`0x800C35EA`), a time (`0x800C35B0`), tracks (`0x800C35F0`) and `0x44` bytes of current values per track (`0x800C3958`). Track type 1 is the camera, 2 a character, 3 an object. A key can also carry a command, run by `cutscene_command_play`, `cutscene_command_track` or `cutscene_command_common`.

### Effects

`effect_alloc` (`0x15167A68`) puts an effect of type 1 to `0x68` in one of the lists at `0x800DCE50`. Effects also receive messages: 0 says that the owner is gone, `0x2D` that two character slots were swapped.

### Front end

The state is the byte `0x800E0B94`: 0 game, 1 title, 3 main menu, 5 scene before a multiplayer match, 6 results, 8 credits, 11 logos. State 4 is the GAME OVER screen, which returns to the main menu on a button or after 1,200 frames. Cheats are bits at `0x800E9D00`, found by comparing the typed words with 32 phrases.

### Checks against copying

The USA build has eleven. Five compare words of the cartridge's boot code (`0x40` to `0xFFF` in the ROM) with fixed values. Six run a checksum over
other code of the game, and those cover four of the five functions with a cartridge test and two of the checksum functions themselves. A changed
game does not stop. Something small breaks instead, often far from the test.

| Function | What it tests | Expected | When it fails |
| --- | --- | --- | --- |
| `level_collision_tree_alloc` | cartridge word `0xD24` | `0x98CCE31A` | asks for twice the memory |
| `level_load_header` | cartridge word `0xA5C`, exclusive or `0xF0F0F0F0` | `0xE7B00F09` | halves the number of tasks the level starts (header byte `0x12`), so half of its scripts are missing |
| `player_update_markers` | cartridge word `0x454`, plus `0x400` | `0x01090C2B` | markers that lead to another level do nothing |
| `front_end_state_game` | cartridge words `0xF80` and `0xF84`, each minus `0x3E0EF0F0` | `0x3050A14A`, `0xBCFCF506` | copies 256 bytes from a random place in the ROM to a random place in memory |
| `projectile_explosion_effect` | cartridge word `0x340` | `0x0330C820` | replaces the start of `heap_free` with a return, so memory is never given back |
| `code_checksum_check` | `front_end_state_game`: sum | `0xBFC924E3` | clears the first instruction of `osSpTaskLoad` |
| `character_hit_spray` | `player_update_markers`: exclusive or | `0xA3C35D52` | writes a changing number to one of 256 addresses from `0x80043B40` |
| `beating_piece_create` | `level_load_header`: sum, doubled after every word | `0x80D2D760` | sets the save file number `0x8008FDA8` to -1. `save_request_store` ignores negative numbers, so the game stops saving |
| `character_bone_bursts_start` | `level_collision_tree_alloc`: exclusive or, doubled after every word | `0xB4E42D60` | empties two of the lists of effects |
| `franky_wall_splat` | `code_checksum_check`: sum of the inverted words | `0x3843095E` | sets the first entry of the controller table `0x80084060` to `0xFF`, the value for no controller |
| `ground_slam_effect` | `character_hit_spray`: exclusive or of the inverted words | `0x79844C6B` | clears `0x800C3E7C`, the size of the pool that holds the bone matrices of the characters |

All eleven were recomputed from the USA ROM and give exactly the expected values, and no other code reads single cartridge words. What follows a failure is read from the code and was not tried.
The Europe build has the same eleven, with its own checksum values. The prototypes have none of the constants.

## Unused in the USA build

Nothing calls these and no pointer to them was found:

| Function | Address | What it is |
| --- | --- | --- |
| `debug_menu` | `0x1503FB40` | menu with "RESETTING ALL TASKS" and "RESET TO PLAY !", with its own stick reader |
| `display_list_check`, `display_list_check_range` | `0x15040350`, `0x15040A78` | walk a display list and call one handler per command (table `0x800844B0`); most handlers are empty |
| `debug_draw_block`, `debug_draw_block_right` | `0x15040D9C`, `0x15040FCC` | draw straight into the frame buffer |
| `debug_wait` | `0x1504129C` | a counting loop |
| `camera_fly_by_pad` | `0x15129C30` | `0x730` bytes that move a camera with the pad |
| `osContInit_game`, `osPfsChecker_game` and others | `0x151EF090`-`0x151F2A00` | second copy of most of the controller and pak library; the game calls the copy in boot, and the prototypes call this one |

Several script commands and animation events are empty functions, for example `0x1507735C`, `0x15076600` and `0x1506D950`.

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

- Names marked `tentative:` may be wrong, and any other name can be. They describe what we read in the code, and Rare's own names are mostly unknown.
- For 161 USA functions no call and no pointer was found. They may be unused.
- Jumps through a register that are neither returns nor recognised jump tables are left as they are: 29 in the USA, Europe and debug builds, 41 in ECTS. Nearly all are in hand-written assembly.
