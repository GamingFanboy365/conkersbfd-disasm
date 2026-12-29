# GameCube port

Goal: Conker's Bad Fur Day, from your own US ROM, as a GameCube program that runs at full speed. **Work in progress.** It can be played in the Dolphin emulator, and it runs on a
real console with the right picture. So far only its beginning was looked at there.

No ROM, no game data and no code translated from the ROM is in this repository. The build translates the code of your own ROM on your computer.

## State

| Part | State |
| --- | --- |
| Recompiler | Translates the whole game, about 2.6 MB of code. A test that runs recorded calls through the original instructions and through the translation is in progress |
| Runtime | All 59 real levels run in the [test host](tests/host/README.md), 1,200 game frames each with strict checks and a walking character, without a crash. In 51 of them the drawing commands equal the N64 emulator's in all six frames compared. The rest: shadows in the first frame after loading (19, 25, 41, 60) and effects or random numbers that depend on the clock (25, 38, 47, 49, 55). Multiplayer: 11 of 13 modes equal, the other two differ in when a sound ends. A new game, three saves, loading, erasing a file, options and multiplayer settings give the same as the emulator, byte for byte |
| Renderer | Draws all 50 recorded scenes. Compared by eye with an emulator that does not know this game's lights and shadows. Lighting compared with the original microcode: 178 of 905,752 vertices differ visibly |
| Audio | Music, effects and speech play. The sound was listened to and found right |
| Platform | SD card, disc image, the game's files on the disc image, controllers, saves, logs and crash screen work in Dolphin |
| Real console | The game starts from an SD card, also as one `.gcm` file, and **runs with the right picture**. In a log of the first 45 seconds it held 30 pictures a second, except while loading and saving screenshots. Saving works on the memory card and on the SD card. The controller's rumble and the camera on the C stick work. Later levels and multiplayer were not tried there yet |

## Speed

The game makes at most 30 pictures a second, on the N64 too. At 486 MHz that leaves about 16.2 million processor cycles for each one.

Estimated cycles for game code and renderer, in millions, with cache misses. The model uses the sizes of the console's caches and the memory times measured on a real one:

| Scene | Average | 95% are below | Worst |
| --- | --- | --- | --- |
| Logo scene with Conker | 2.6 | 3.3 | 4.5 |
| Outside the pub | 2.6 | 2.8 | 3.2 |
| Inside the pub | 6.2 | 8.0 | 38.5, once, while loading |
| Level 25 | 3.0 | 4.6 | 4.9 |
| Level 27 | 3.3 | 3.7 | 3.9 |
| Level 41 | 2.9 | 3.9 | 4.7 |
| Level 59 | 3.3 | 3.4 | 4.5 |
| Level 64 | 3.9 | 4.0 | 4.3 |

**Not in these numbers:** sound (0.4 to 0.8 million instructions on average), the graphics library's own work, slow floating point instructions, SD card reads and waiting for the graphics
chip. The levels were measured from their start and without input. So there is room, but only a console can show full speed.

**On a real console,** first 45 seconds (logos and the start of the title sequence), with the right picture: 30 pictures a second in every second without loading or a screenshot. The processor is
idle for 19 to 30 of every 33 ms, the graphics chip works for 2.4 to 9.4 ms. Loading the first scene at the pub made one picture take 135 ms.

Game code alone, in millions of PowerPC instructions for each picture, counted while playing with random input. Cache misses and the renderer are not included:

| | Average | 95% are below | Worst |
| --- | --- | --- | --- |
| Heaviest multiplayer mode (7), 4 screens, 4 players and 4 bots | 2.08 | 2.60 | 2.88 |
| Heaviest single player level (33) | 1.11 | 1.44 | not separated from loading |

The renderer's share in multiplayer is not measured.

## Building

You need devkitPPC and libogc, Python 3 with `requirements.txt`, and your own US ROM at `roms/us.z64`. From the root of the repository:

```bash
make -f port/Makefile -j2 iso
```

This makes `build/gc/conker.dol` and `build/gc/conker.iso`. **Both contain parts of the game. Do not share them.** `make -f port/Makefile hwtest` makes the
hardware test, which contains nothing from the game.

`conker.iso`, renamed to `conker.gcm`, is **the whole game in one file**. On an SD card it needs no other file: the program finds the image on the card and reads the
game's data from it. **This works on a real console:** Swiss shows the banner, starts `conker.gcm` and the game runs. The game starts at once, without reading
the whole file first. `conker.dol` also takes a plain ROM file; only that is checked completely at its first start, which takes about 35 seconds.

### Files on the disc

The image has no ROM in it. [`port/tools/gcfiles.py`](tools/gcfiles.py) cuts the ROM into 45 named files under `data/`, such as `models/characters.bin`, `pictures/textures.bin`, `sound/music.bin` and
`sound/speech.bin`, and the port finds them by name in the GameCube disc's own file table. The N64's program code is left out, because the port has its own translation of it.

- The game still asks for data by its ROM position. `data/layout.bin` says which file holds which positions, and `port/platform/romfile.c` turns one into the other. The files may lie anywhere on the disc.
- **Damage is found while playing:** `data/checks.bin` has a CRC-32 for every 4 KB, and each piece is checked when it is loaded. A bad piece is read again. If it stays bad, the game waits and says
  that the file is damaged. Before, the first start read all 64 MB with a count on the screen. **On a real console the game now starts at once and plays normally.** Damaged and moved files were only tried in Dolphin.
- `data/pictures/unpacked_sizes.bin` is a table that the game otherwise makes from all 7,762 textures. It equals the one a real console had made.
- `python3 port/tools/gcfiles.py roms/us.z64 OUT` writes the files to a folder. `mkdisc.py --files OUT` builds an image with your changed files. A file must keep its size.
- **How it was tested:** 27,964 different reads recorded from the game lie completely inside the files. 6,140 reads, with the borders of all files among them, gave the ROM's bytes in Dolphin,
  also with the files in another order at odd places. **On a real console the game runs from these files.**

**Banner.** The build makes the image's banner (96x32, shown by the console's menu and loaders) from the game's logo in your ROM: `port/tools/art.py` puts its three words side by side, because the logo
stands upright. The only wide logo in the ROM is the older "CONKER 64" one; it is [not used](../README.md#no-twelve-tales-reconstruction).

The console's memory card screen does not look at that banner. It shows a banner and an icon that are stored in the save file. Both are made from the logo too: the words side by side for the banner,
the upright logo for the icon. A save file from an older version gets them at the next start. The saves in it stay as they are. **On a real console the memory card screen shows both.**

## Saved games

- **Memory card in slot A:** one file of 3 blocks. The first save makes it, without a question. Other files on the card are never touched, and a card is never formatted.
- **SD card:** used when the memory card is missing, full or does not answer. The files are `CONKERA.SAV` and `CONKERB.SAV`, written in turn.
- **At the start** the newest undamaged save of both places is loaded.

On a real console one start did not see a memory card that was in the slot. The cause is not known yet. The slot is now asked again after a
reset of the library's memory of it, and the log says what it answered. That part was only tried in Dolphin, with a card that was made to fail.

**Both work on a real console:** two saves on the SD card came back complete, with the right check sums, and the game saves on the memory card.

## Made for the GameCube controller

| GameCube | Does what the N64's ... did |
| --- | --- |
| Control stick, A, B, Start, D-pad | the same |
| L trigger | Z (crouch), and L (skip a scene already seen) |
| R trigger | R (aim) |
| C stick | C buttons. The camera stays the game's own: left and right turn it, faster the further the stick is pushed; up changes the distance, down puts it behind Conker |
| Z | Z |
| X, Y | L |

- **Pictures of the buttons** in texts and on the pause screen are the GameCube's, drawn by [`port/tools/gcmod.py`](tools/gcmod.py) from scratch.
- **Speech:** in two lines Conker says "Z" for the button. Both now have the "L" that he says in another line (speech 169). The build takes it from your ROM and moves the MP3 frames as they are.
- **"Insert rumble pak" is gone.** The controller has its motor built in and shakes for a moment when the menu comes up. Rumble works on a real console.
- **Skipping the opening.** Between the choice of a save file and the first moment of play, Start shows "Skip cutscene" for five seconds. Start again while it is there goes straight to the game. On the N64, Start paused the opening.
- The N64 logo at the start stays as it is.

The ROM is not changed: the runtime lays the new pictures and sounds over what it reads (`port/platform/gcmod.c`), and the rest is in `port/runtime/controls.c`. Rumble and
the C stick were confirmed on a real console. The rest was only tried in Dolphin so far.

## How it works

1. **Recompiler** (`cbfd/recomp.py`). Translates every function of the US build from MIPS to C, using the function boundaries, jump tables and names of the
   disassembly. The C files go to `build/gc/gen/` and are compiled for the GameCube's PowerPC.
2. **Runtime** (`port/runtime`). Replaces the N64 operating system library (threads, messages, DMA, timers, controllers, EEPROM).
3. **Renderer** (`port/gx`). Reads the game's display lists and draws them with the GameCube's graphics chip.
4. **Audio** (`port/audio`). Does the work of the N64's audio and MP3 microcode.
5. **Platform** (`port/platform`). Access to the game's files, video, controllers, memory card. There is a second version for Linux on PowerPC, used for tests.

## Memory

| Addresses | Use |
| --- | --- |
| `0x80000000`-`0x800030FF` | GameCube system area |
| `0x80003100`-`0x803FFFFF` | N64 memory at its own addresses |
| `0x80400000`-`0x817FFFFF` | The port: 20 MB for code, buffers and stacks |
| ARAM, 16 MB | Cache of the game's data (64 MB) |

## Real hardware

The target is a real console, not only an emulator. The rules every part follows are in [Running on a real GameCube](HARDWARE.md).
