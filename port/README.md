# GameCube port

Goal: Conker's Bad Fur Day, from your own US ROM, as a GameCube program that runs at full speed. **Work in progress. Nothing here is playable yet.**

No ROM, no game data and no code translated from the ROM is in this repository. The build translates the code of your own ROM on your computer.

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
