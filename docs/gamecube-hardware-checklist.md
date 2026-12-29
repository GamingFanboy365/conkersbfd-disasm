# GameCube hardware checklist

For any homebrew project: things that work in Dolphin and fail on a real GameCube, and how to find out why. Copy this file into other projects freely (CC0).

How each point is known: **[console]** seen on a real GameCube (NTSC, Action Replay disc, Swiss, SD card adapter in slot B), **[manual]** from the
[IBM 750CX manual](https://datasheets.chipdb.org/IBM/PowerPC/750/750cx_um3-17-05.pdf), a close relative of the GameCube's processor, **[rule]** good practice, not tested here.

## Before the first try on a console

- [ ] **The program reports its own start.** Draw a coloured bar for each step straight to the video hardware, without a library ([`bars.h`](../port/platform/bars.h), no other file needed).
      A photo then shows where it stopped. This found our first hang in one try. **[console]**
- [ ] **The processor set-up follows the manual.** Turn off power management (`HID0[DPM]`) before the L2 cache is reset, have interrupts off, and put a limit on the wait. **[manual]** Our program hung with the
      start code of libogc and ran with [our own](../port/platform/early.S). **[console]** Which detail made the difference is not proven yet
- [ ] **Running caches are left alone** where possible. A retail game from 2001 that was read for comparison only turns on what is off, and resets the L2 only if it was off.
      It empties just the instruction cache, while it is on
- [ ] **Everything is written back before a jump.** `dcbf` on all code and data that was loaded or unpacked, then `sync`, `icbi`, `sync`, `isync`. Start code may empty the caches without saving them. **[manual]**
- [ ] **L1 is emptied while it is on.** The bits `ICFI` and `DCFI` in `HID0` do nothing while the cache is off. **[manual]**
- [ ] **No wait without a limit** for a disc, card, sound chip, graphics chip or interrupt. Show a message instead. **[rule]**
- [ ] **A crash screen** with registers and call chain, readable from a photo, set up before anything else. **[rule]**
- [ ] **Tested through a loader**, not only started directly by Dolphin: with junk in memory, the video already on and a strange command line. **[rule]**
- [ ] **Tested with Dolphin's MMU and data cache emulation on.** It finds some mistakes, not all: it has no L2 cache and no cost for cache misses. **[console]**

## Memory

- [ ] **Whole words only through the uncached address `0xC0000000`.** Writing one byte into `11223344` gave `FFAAFFFF`; Dolphin gives the expected `11AA3344`. **[console]**
- [ ] **Flush before writing uncached.** Old lines in the cache land on top of the new data later. **[rule]**
- [ ] **Flush before hardware reads memory, invalidate before the CPU reads what hardware wrote.** Buffers aligned to 32 bytes, a multiple of 32 bytes long. **[rule]**
- [ ] **No float or double from an odd address.** `lfs` and `lfd` off by one byte cause an exception; Dolphin lets them pass. `lfd` off by 4 bytes works, and so do unaligned integers. **[console]**
- [ ] **Memory is set before use.** After Swiss nearly all of it was zero **[console]**, but other loaders may leave data.
      A retail game that was read for comparison fills its free memory with zeros at the start
- [ ] **A program in a `.gcm` finds its own image on the SD card.** Swiss starts such a file (it reads the banner `opening.bnr` too), but we do not rely on a loader's stand-in for the disc drive: ours looks for
      the image by its header and reads its data from the card directly. **[console]**
- [ ] **The command line is not trusted.** Swiss passed 18 zero bytes instead of a path. **[console]**

## SD card adapters

- [ ] **Every block is checked with its CRC.** DMA reads gave wrong data on our adapter and are fine in Dolphin. Copying by the CPU was right. **[console]**
- [ ] **The block length is set to 512 (command 16) before own reads.** After `sdgecko_initIO` of libogc a card up to 2 GB gives blocks of 64 bytes, and every checksum is wrong. SDHC cards
      do not care, so a test with a newer card does not find it. With command 16 before every read, the same 2 GB card in slot B, which had failed on every sector, was read. **[console]**
- [ ] **Data is checked in pieces when it is loaded,** not all at the start. A list with a checksum for each 4 KB, made with the image, finds a damaged copy without a wait. Our first start read all 64 MB,
      about 35 seconds, and the player asked why. With the pieces the game starts at once and plays normally. **[console]** That a damaged piece is found was only tried in Dolphin.
- [ ] **A long read shows its progress.** Checking a 64 MB file takes about half a minute. With a count on the screen the tester sees that it works and does not switch off. **[console]**
- [ ] **There is a second way to read,** for example the library's reader, when the own one fails. **[rule]**
- [ ] **The real program is tested, not only a test program.** Our hardware test passed because it did one step more than the game, by chance. **[console]**
- [ ] **All three places are searched:** slot A, slot B and Serial Port 2 under the console. Tell the player which is which. **[console]**
- [ ] **Saves have a second place.** Our game once did not see the memory card in slot A. Saving on the SD card worked: two files written in turn, each with a number
      and a check sum, so that a power cut leaves the older one whole. **[console]**
- [ ] **Data can be normal files of the disc image.** The program reads the image's own file table and finds its files by name, also when the image lies on an SD card. **[console]**
- [ ] **Reads are large and few,** and planned: 512 bytes took 1.6 ms, 4 KB 3.1 ms, 32 KB 15.7 ms, about 2.2 MB/s at best, with the CPU busy for most of it. **[console]**
- [ ] **A slow or missing card** gives a message and another try, never half-loaded data. **[rule]**

## Memory card and controller

- [ ] **The save file has its own pictures.** Loaders such as Swiss show `opening.bnr` of the disc image, but the console's memory card screen shows the banner (96x32) and icon (32x32) stored in the save file.
      The logo has to go into both. **[console]**
- [ ] **The pictures have a block of their own** in the save file, apart from the saves. Then they can be changed later without a risk for the saves.
      Ours were replaced in a file that was already on the card, and the memory card screen shows the new ones. **[console]**
- [ ] **Two copies of a save, written in turn,** each with a number and a check sum, one block each. Saving with libogc's `CARD_` functions works. **[console]**
- [ ] **Rumble** with `PAD_ControlMotor` works; the motor is in the controller, so nothing has to be plugged in. **[console]**
- [ ] **The C stick is analog.** For a camera made for four buttons, the distance of the stick can set the speed. It feels right. **[console]**

## Graphics

- [ ] **Depth is cleared by the chip's own clear,** a copy with clear on (`GX_CopyDisp` or `GX_CopyTex`), not by drawing a rectangle at the far end of the depth range (z = w). Dolphin draws such a rectangle;
      on our console the old depths stayed. Models and textures were missing or broken, the picture was black with noisy stripes. The chip's clear fixed it. **[console]**
- [ ] **Picture and depth memory are cleared once at the start.** They hold noise after power on, in Dolphin they do not. **[console]**
- [ ] **To test for this in Dolphin,** fill the depth buffer with noise at the start (a rectangle with a Z texture). The picture must still be right.
- [ ] **The command buffer is flushed after it was cleared.** `memset` leaves zeros in the cache; they can be written to memory later, over drawing commands. The same holds for every buffer that only the
      chip writes to. **[rule]**
- [ ] **Set-up that never changes is sent again for every picture,** so that one lost command cannot spoil the rest. **[rule]**
- [ ] **Every texture unit has its own cache area** (`GX_SetTexRegionCallback`). libogc gives out eight areas in turn, so textures of one draw can get the same one. We do not know yet whether that does harm. **[rule]**
- [ ] **The hardware test draws what the program draws:** textures, 3D with perspective, decimal positions. Ours had only flat squares and passed, and then models and textures of the game were wrong on the
      console. **[console]**
- [ ] **The program can save pictures of its own video buffer** and its log to the card. Two such pictures led to the cause above in one try. Switch it off when all is well: each one stops the sound for a moment. **[console]**

## Speed

Speed in Dolphin says little about a console. Measured there: **[console]**

| | Console | Dolphin |
| --- | --- | --- |
| Load from L1 / L2 / memory | 2 / 11 / 49 clocks | 2 clocks for all |
| Copy memory | 141 MB/s | 707 MB/s |
| Read memory | 313 MB/s | 2595 MB/s |
| ARAM | 64 to 67 MB/s | 63 MB/s |

- [ ] **Cache misses are counted** when the time for a frame is estimated: one costs as much as dozens of instructions.
- [ ] **Data is kept small and together,** and read in order.

## What the screen says

| Screen | Meaning |
| --- | --- |
| Plain green | The picture in memory is all zeros. Nothing was drawn; the program stopped early or never started |
| Bars, then nothing | It stopped in the step after the last bar |
| Black | Something was drawn or the video is off. Look for the bars |

## What to ask the tester for

1. A photo of the whole screen, and the log file from the card
2. The loader and its version, the video cable, and where the card is plugged in
3. Whether other programs start from the same card
4. For a hang: two versions that differ in one thing only

More detail, and the full list of results: [Running on a real GameCube](../port/HARDWARE.md).
