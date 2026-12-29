# Game systems

Tables and structures that were worked out while naming the functions, for anyone reading the disassembly. The basics (characters, objects, cameras, tasks,
cutscenes, front end) are in [Functions](functions.md#game-systems). Addresses and offsets are for the USA build. Characters are `0x32C` bytes there and a little
smaller in the prototypes, so later offsets differ.

This comes from reading code, not from running the game. Entries say what the code does; what a player sees is only given where a texture, model or level confirms it.

## Level header

`0x800B0DF0` holds the header of the current level, copied from archive section `0x15`. Many bytes select a function from a table.

| Offset | Meaning | Table |
| --- | --- | --- |
| +5 to +7 | sky colour | |
| +8 | sky mode | `0x800891D8` |
| +9 | sky number | |
| +0xA | effects started with the level | `0x80082D90` |
| +0xB | routine run every frame | `0x8008CD04` |
| +0xC, +0xD | extra drawing; 0 in every level, so never used | `0x8008CD74`, `0x8008CD7C` |
| +0xE | camera setup | `0x80082B40` |
| +0xF | camera routine | `0x80089670` |
| +0x12 | number of tasks | |
| +0x18 | number of plants | |
| +0x2B | graphics microcode | `0x80084078` |

Which level uses which entry (levels 17 and 62 were removed before retail and have no header):

- **Camera routine**, as entry = level: 1 = 11, 2 = 6, 3 = 7, 4 = 14, 5 = 12, 6 = 20, 7 = 1, 8 = 26, 9 = 19, `0xA` = 23, `0xB` = 36, `0xC` = 27, 30 and 47, `0xD` = 18,
  `0xE` = 28, `0xF` = 43, 45, 48 and 52, `0x10` = 44, `0x11` = 35, `0x12` = 0, `0x13` = 42, `0x14` = 50 and 51, `0x15` = 16, `0x16` = 41, `0x17` = 54, `0x18` = 65, `0x19` = 63,
  `0x1A` = 60, `0x1B` = 2, `0x1C` = 64, `0x1D` = 59, `0x1E` = 55, `0x1F` = 49, `0x20` = 40, `0x21` = 38, `0x22` = 57, `0x23` = 4.
- **Routine run every frame**: 1 = 10, 2 = 2, 3 = 4, 5 = 1 and 16, 6 = 18, 7 = 19, 8 = 11, 9 = 20, `0xA` = 26, `0xD` = 29, `0xE` = 41, `0xF` = 45, `0x11` = 43 and 48,
  `0x12` = 24, `0x13` = 55, `0x14` = 53, `0x15` = 57, `0x16` = 60, `0x17` = 6 and 59, `0x18` = 51, `0x19` = 35, `0x1A` = 65. Entries 4, `0xB`, `0xC` and `0x10` are used by no level.

## Characters

| Offset | Meaning |
| --- | --- |
| +0x8C, +0x8E | looping sound, voice |
| +0x94, +0x9C | hidden model parts, hidden bones |
| +0x10E | reaction to dying |
| +0x1EA | limit for turning |
| +0x229, +0x23D | height and radius of sight, divided by 8 |
| +0x276 to +0x282 | eyes: mode, two angles for each eye, timer |
| +0x2F8 | what the character looks at |
| +0x2FB | switches for head and tail movement |

Each character type has a record at `0x800D1C90`, with the head bone at +0x26 and the limits of the eyes at +0x2C. Player data adds, among others, the tail (a chain of four points that moves
bones `0x18` to `0x1B`) at +0x11C, the breath left under water at +0xB2 and shots waiting to be fired at +0x1B4. In multiplayer, a player whose model is not being drawn is updated only
every second frame.

| Table | What it selects |
| --- | --- |
| `0x80088584` | routine that adjusts bones after the animation (head, position, body size) |
| `0x8008AA70` | effects that start with a character, by model group |
| `0x8008443C`, `0x80084448` | bursting into parts: start and step |
| `0x80086CC4` | sets of props to attach |
| `0x80098068` | limits for turning the head, `0x18` bytes each |
| `0x800A3FD8` | head data, `0x10` bytes per type |

## Objects, markers and floors

Object types are at `0x80088C90`, `0xC` bytes each for types 0 to `0x58`: a movement routine, a touch routine and a flag. Their sounds are at `0x80089260`.

Markers are the invisible volumes of a level. Byte +0x15 holds the type and shape, +0x17 a value, +0x1B a second value, and +0x18, +0x1C and +0x20 are parameters. The routines that start with
a level are at `0x80082E30`.

Floor types have three bytes each at `0x80099140`. A floor test returns where the floor came from at +0x1D: 1 for the level, 2 and 3 for objects, 4 for a character. Footsteps are grouped by
`0x8008A084`, and `0x8008A0B4` gives each group its marks and particles, such as brown dust, stone chips, sand, water or blood.

## Effects

The effect type table at `0x8008B4A8` has `0x65` types of `0x34` bytes:

| Offset | Routine | Offset | Routine |
| --- | --- | --- | --- |
| +0, +4 | update, second update | +0x1C | message |
| +8 | draw | +0x20 | end of drawing the type |
| +0xC | update while drawing | +0x28 | delete |
| +0x14 | set up drawing | +0x2C | final delete |
| +0x18 | once per frame for the type | +0x30 | flags |

Many types are families with tables of their own, and one effect picks an entry from each:

| Family | Types | Tables |
| --- | --- | --- |
| Quads | `0x1C`, `0x49`, `0x56` | move `0x80089CB4`, fade `0x80089D64`, corners `0x80089E2C`, delete `0x80089EF0` |
| Shapes from a list of points | `0x22`, `0x4D` | update `0x8008A200`, draw `0x8008A2A4`, retire `0x8008A2F0`, free `0x8008A340`, message `0x8008A390` |
| Particles | `0x2B`, `0x47`, `0x52` | update `0x80089760`, end `0x80089800` |
| Debris | `0x19`, `0x48` | move `0x800898B4`, floor `0x80089934`, matrix `0x8008998C`, delete `0x800899B0`, message `0x80089A08` |
| Effects run by messages | `0x23`, `0x5F` | end `0x8008A4C0`, update `0x8008A4E8`, delete `0x8008A688`, message `0x8008A8D8` |
| Lights | `0x35` | update `0x8008B0F0`, message `0x8008B150` |
| Pictures on the screen | `0x57`, `0x5D` | update `0x8008ACC8`, message `0x8008AD04` |

Other types that could be identified: 6 spikes in a burst, 9 leaves, `0xA` birds, 4 shock waves, `0xE` rain, `0xF` and `0x43` marks on the ground, `0x13` crows, `0x14` dragonflies, `0x15` to `0x18` butterflies (`0x18` are
burnt ones), `0x1A` dripping areas, `0x26` a cutscene link, `0x28` trails of a bone, `0x39` camera shake, `0x3A` and `0x3B` swarms, `0x3E` burning characters, `0x44` and `0x45` fish.

Settings for fire: `0x800A74D8` (`0x50` bytes, burning characters) and `0x800A87A0` (`0x60` bytes, sprays). Liquids have 13 kinds, among them 0 blood, 2 poo and 5 water, with drops at `0x8008FCD0`, marks at
`0x8008FD04` and colours at `0x8008FD38`.

| Scenery | Where |
| --- | --- |
| plants | `0x800DDD18`, `0xE` bytes each |
| lens flares | `0x800DDD64`, `0x34` bytes each |
| sagging bridges | `0x800DDE60`, settings at `0x8008D050` |
| fog | `0x8008CC70`, `0x10` bytes each |
| motion blur | `0x800BE574` |

## Shots

A bullet is a quad effect with extra data: +4 speed, +0x10 and +0x1C the current and wanted position, +0x60 direction, +0x8C lifetime, +0x90 who fired it, +0x9C which impact effect to make (table `0x8008FBD0`).
What a shot hits is returned in `0x64` bytes: +4 distance, +8 point, +0x2C start, +0x38 direction, +0x44 triangle, +0x59 what was hit. Filters at `0x80086C90` decide which characters can be hit.

## A glitch: one picture without shadows

Two parts of the USA game use the same 8 KB of memory, `0x803FE000` to `0x803FFFFF` (pointer at `0x8003809C`):

- unpacking, as work memory: `texture_load`, `archive_load_entry` and others
- the list of level triangles that are drawn (pointer at `0x800D3668`, set at `0x15003864`), which `shadow_world_triangles` uses to lay shadows on the ground

When a texture is unpacked after the list is made and before the shadows are drawn, the list is lost and that picture has no shadows. The ambient colour of a character is
also worked out from it, so it can fade from another start value for a moment. This happens in the first picture after a level load, for example. It was found by comparing the
[GameCube port](../port/README.md), where unpacking has its own memory, with the game in an emulator.

## Sound and music

| Table | What |
| --- | --- |
| `0x8002B074` | tunes, `0x10` bytes each: volume, flags, routine, bar to report |
| `0x800419A8` | 12 music players, `0x64` bytes each |
| `0x80041FE0` | 32 sounds with a position, `0x30` bytes each |
| `0x8002BA50` | routines for MIDI controllers |
| `0x800406A0` | cache of instruments |

Music uses MIDI controllers of its own: `0x1A` and `0x1B` start speech, `0x1E` tells a marker, `0x21` and `0x22` set a filter, `0x23` overdrive, `0x41` surround, `0xFC` to `0xFF` fade the level.
