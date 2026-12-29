# GameCube port

Goal: Conker's Bad Fur Day, from your own US ROM, as a GameCube program that runs at full speed. **Work in progress. Nothing here is playable yet.**

No ROM, no game data and no code translated from the ROM is in this repository. The build translates the code of your own ROM on your computer.

## State

| Part | State |
| --- | --- |
| Recompiler | Translates the whole game. The code for the GameCube is about 2.6 MB. Not yet compared with the original instructions function by function |
| Runtime | The translated game runs on a [test host](tests/host/README.md) without picture and sound: logos, title, menu, the intro and the first levels, 30,000 game frames without a crash |
| Renderer | Draws the logos and the opening outside the pub in the Dolphin emulator. Not yet compared scene by scene with the N64 |
| Audio | Linked in and running. Nobody has compared the sound of the running game yet |
| Platform | Disc image, controllers, saves and crash screen work in Dolphin. Reading the ROM from an SD card is tested with a simulated card only |
| Real console | A small hardware test exists. **Nothing has run on a console yet**, and the speed is not measured |

## Speed

The game makes at most 30 pictures a second, on the N64 too. At 486 MHz that leaves about 16.2 million processor cycles for each one.

PowerPC instructions of the translated game code for each picture, counted in the test host over 17,000 pictures (renderer, sound synthesis and memory waits not included):

| Scene | Average | 95% are below | Worst |
| --- | --- | --- | --- |
| Logos | 0.27 million | 0.40 million | 3.5 million |
| Title and menu | 1.11 million | 1.46 million | 1.80 million |
| Intro | 0.63 to 0.85 million | 1.07 to 1.41 million | 89 million, while loading |
| First level, standing still | 0.94 million | 0.96 million | 0.98 million |

If an instruction takes 2 cycles on average, which is a guess, the game code needs about one eighth of the time. These are counts, not measurements on a console. Levels with
many enemies and multiplayer are not counted yet.

## Building

You need devkitPPC and libogc, Python 3 with `requirements.txt`, and your own US ROM at `roms/us.z64`. From the root of the repository:

```bash
make -f port/Makefile -j2 iso
```

This makes `build/gc/conker.dol` and `build/gc/conker.iso`. **Both contain parts of the game. Do not share them.** `make -f port/Makefile hwtest` makes the
hardware test, which contains nothing from the game.

## How it works

1. **Recompiler** (`cbfd/recomp.py`). Translates every function of the US build from MIPS to C, using the function boundaries, jump tables and names of the
   disassembly. The C files go to `build/gc/gen/` and are compiled for the GameCube's PowerPC.
2. **Runtime** (`port/runtime`). Replaces the N64 operating system library (threads, messages, DMA, timers, controllers, EEPROM).
3. **Renderer** (`port/gx`). Reads the game's display lists and draws them with the GameCube's graphics chip.
4. **Audio** (`port/audio`). Does the work of the N64's audio and MP3 microcode.
5. **Platform** (`port/platform`). ROM access from disc, video, controllers, memory card. There is a second version for Linux on PowerPC, used for tests.

## Memory

| Addresses | Use |
| --- | --- |
| `0x80000000`-`0x800030FF` | GameCube system area |
| `0x80003100`-`0x803FFFFF` | N64 memory at its own addresses |
| `0x80400000`-`0x817FFFFF` | The port: 20 MB for code, buffers and stacks |
| ARAM, 16 MB | Cache of the 64 MB ROM |

## Real hardware

The target is a real console, not only an emulator. The rules every part follows are in [Running on a real GameCube](HARDWARE.md).
