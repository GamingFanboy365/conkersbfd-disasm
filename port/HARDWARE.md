# Running on a real GameCube

Dolphin can run programs with mistakes that crash or hang a console. These rules apply to every part of the port. The hardware test runs on a
real console, see [Reports from a console](#reports-from-a-console). The game runs there too. Most of this page holds for any GameCube program.

For other projects there is a short [checklist](../docs/gamecube-hardware-checklist.md) without anything special to this game.

## Rules

| Trap | Rule |
| --- | --- |
| **Data cache.** The disc drive, ARAM, audio, graphics chip and EXI devices read and write memory behind the CPU's cache | Flush (`DCFlushRange`) before hardware reads a buffer, invalidate (`DCInvalidateRange`) before the CPU reads what hardware wrote. Buffers for hardware are aligned to 32 bytes and a multiple of 32 bytes long, and share no cache line with other data |
| **Uncached writes** (`0xC0000000`). On the console, writing one byte into the word `11223344` gave `FFAAFFFF` instead of `11AA3344`. Dolphin writes it correctly | Write RAM through the uncached address in whole 32-bit words only, never bytes or halfwords. Better: write through the cache and flush |
| **Texture cache of the graphics chip** | `GX_InvalidateTexAll` or a region invalidate after texture memory is written again. Wait for the copy to finish before the CPU or a texture uses an EFB copy |
| **Alignment.** Integer loads and stores may be unaligned; floating-point, `lmw`/`stmw` and `lwarx`/`stwcx.` accesses that are not on a 4-byte boundary cause an exception ([IBM 750CX manual](https://datasheets.chipdb.org/IBM/PowerPC/750/750cx_um3-17-05.pdf)). `dcbz` causes one on uncached memory. Paired singles are treated the same way here | Never read a float through a pointer that may be off by 1 to 3 bytes. Code for N64 `lwl`/`lwr` pairs uses integer registers |
| **Memory is not zero at power-on** | Clear or set everything before use, N64 memory included. The test build fills memory with a pattern first |
| **Bad pointers.** On the console an access outside mapped memory stops the program. On the N64 some of them did too, but a stray read from address 0 or past the end of memory may have gone unnoticed | The strict test build finds them. A read the original game really makes gets a fix by name, not a silent catch-all |
| **Low memory** `0x80000000`-`0x800030FF` holds exception handlers | Nothing in the port writes there |
| **Floating point.** Exceptions stay off; very small numbers and rounding follow the N64's setting | The mode is set for the main thread and every other thread. Conversions out of range must give the same result as on the N64 |
| **Paired singles** need a set-up register (GQR) | GQR values the compiler or libogc rely on are not changed, or are restored |
| **Graphics chip hangs.** Bad vertex counts, wrong vertex descriptors or an overrun FIFO stop it for good | Vertex counts are checked against what `GX_Begin` announced in the test build. A timeout on the draw-done signal writes the state to the log and resets the chip |
| **Interrupts** | Handlers are short, use no floating point unless they save it, and never wait |
| **Stacks** | Every thread's stack has a guard pattern that is checked. Sizes come from measurements, with room to spare |
| **Slow and failing drives** | Every disc or SD read can fail or take seconds. It is tried again, then a message appears. The game waits and never uses half-loaded data |
| **Memory card** can be missing, full, wrong or pulled out | A card that does not answer is asked again up to four times. If it stays that way, the game is saved on the SD card (`CONKERA.SAV`, `CONKERB.SAV`) and says so. The log `CONKERnn.TXT` has what the slot answered |
| **Loaders** need memory of their own while they load the program | Our disc loader sits at `0x81200000`, so loaded sections end below that address. The limits of other loaders are not known yet. It is also not known whether loaders that replace the disc drive with an SD card do so for homebrew, so the ROM can be read straight from an SD card too |

## A program that shows nothing

What helps when a program works in Dolphin and shows an empty screen on the console. None of it is special to this port.

**What the colour says.** A picture in memory is stored as brightness and two colour values, and zero in all of them is **green**, not black (black is `0x10801080`). A plain green screen
means that the video hardware shows memory full of zeros: often the picture of the loader, wiped while the next program started. It does not say which program stopped.

**Bars.** The start of a program can report its progress with no library, no interrupts and no working loader. [`bars.h`](platform/bars.h) fills a buffer through the uncached
address `0xC0000000` + *n* and writes its address to the video registers, `0xCC00201C` (first field) and `0xCC002024` (second field). Each step reached adds one coloured bar. This works
because the loader left the video on. Below 16 MB the address is written as it is; above, it is shifted right by 5 and bit 28 is set. The last bar in a photo names the step that did not end.

| Where to put a bar | What a stop before it means |
| --- | --- |
| First instruction | The loader did not start the program: wrong load address, or the loader was overwritten |
| After unpacking and its checksum | The file is damaged, or its target overlaps something in use |
| Before and after the processor set-up (`PPCEarlyInit`) | Caches or address translation |
| `__SYS_PreInit`, which libogc calls first in `SYS_Init` | Command line or the clearing of the BSS |
| `main` | `SYS_Init`: it waits for EXI, the DSP and ARAM without a limit |
| After `VIDEO_Init`, and after a first interrupt | Without interrupts libogc never shows a new picture |

**Differences between Dolphin and a console at the start.**

- **Loader.** Dolphin starts a DOL on a freshly set-up machine. On a console another program ran just before: memory holds its data, the caches are full, the video is on, devices may be busy.
  Test through a small loader of your own that fills memory with junk, turns the video on, passes a file name and then jumps.
- **Caches.** libogc's `PPCEarlyInit` turns the caches off and empties them *without writing them back*. All a loader or unpacker wrote must be flushed (`dcbf`) before the jump, and the
  instruction cache invalidated (`icbi`). Dolphin does not model the L2 cache.
- **Resetting the L2 cache.** The [manual of the IBM 750CX](https://datasheets.chipdb.org/IBM/PowerPC/750/750cx_um3-17-05.pdf), a close relative of the GameCube's processor, says in section 9.1.4: never do a global invalidate of the L2 with dynamic
  power management on (`HID0[DPM]`), only with the L2 off, and wait in a tight loop without interrupts. It takes about 32,000 clocks. Linux
  [turns power management off first](https://android-kvm.googlesource.com/linux/+/df448cdfc01ffc117702a494ef302e7fb76df78a/arch/powerpc/kernel/l2cr_6xx.S) because of a processor bug. The libogc used here sets `HID0[DPM]`, then does the
  invalidate, and waits for its end without a limit. libogc 3.1.0 had another fault in the same place: it set the wrong bit and
  [kept old cache contents](https://github.com/KakarottoCake/Riftwii/pull/87).
- **What a retail game does.** The start code of one retail game from 2001 was read for comparison. It turns each cache on only if it is off, and leaves a running L2 as it is. Only when the L2 is off
  does it reset it, with interrupts disabled. It empties the L1 instruction cache once,
  while that cache is on, and does not empty the L1 data cache or turn any cache off there, as libogc does. So the start on which our program hung does much more to the caches than this game's own start code.
  What the console or the disc's loader does before that was not read.
- **Free memory.** The USA version of the same game fills its free memory with zeros before it makes its main heap. A program that does this behaves the same after every loader.
- **Resetting the L1 caches.** The flash invalidate bits of `HID0` (`ICFI`, `DCFI`) only work while the cache is on (same manual, table 2-4). Set them in the write that turns the caches on.
- **Memory after Swiss.** Nearly all of it was zero when our program started, so a green screen after Swiss only means that nothing was drawn. The command line had the right form, but its text was
  zeros too (18 empty words), so do not rely on the program's path.
- **Uncached drawing.** Flush a buffer before writing to it through `0xC0000000`, or zeros still in the cache land on top of the picture later.
- **No endless waits.** Every wait for hardware at the start gets a limit and a message.

**Ask for a photo**, the loader and its version, the video cable, and whether other programs start from the same card.

## Reports from a console

GameCube, Action Replay disc, Swiss (version not known), SD card adapter in slot B.

| Program | Result | What it shows |
| --- | --- | --- |
| Hardware test 2, packed | Plain green | It stopped before it drew anything |
| Hardware test 3, packed, with bars | Two bars (white, yellow), rest black | Swiss started it, it unpacked itself and its checksum was right. It stopped between the jump to the program and libogc's `SYS_Init`: in `PPCEarlyInit`, the command line or the BSS |
| **Hardware test 4**, packed, with the processor set-up in [`early.S`](platform/early.S) | **Runs: 11 passed, 0 failed** | The new set-up works on the console |

Test 4 differs from test 3 in that set-up and in a flush before drawing on the screen. It switches power management off before the L2 reset and writes all of memory back first. Which of the two mattered is not
known: the results of the comparison version with libogc's own start, and of a plain program with the same libogc, are still to come. The command line is not the reason: test 4 got the same kind and ran.

### Measured on the console

NTSC, AV cable, 60.0 pictures per second, processor version (`PVR`) `00083410`, 486 MHz, bus 162 MHz, disc drive dated 2002-08-23. "Dolphin" is the same test there.

| | Console | Dolphin |
| --- | --- | --- |
| L2 reset | done after 151 looks at the busy bit | at once |
| One load from L1 / L2 / memory | 4.1 / 23.6 / 100.2 ns, or 2 / 11 / 49 clocks | 4.1 ns for all: no cost for cache misses |
| Copy / read memory | 141 / 313 MB/s | 707 / 2595 MB/s |
| ARAM write / read, 2 KB | 64 / 67 MB/s, 32 us | 63 / 63 MB/s, 32 us |
| Graphics chip | 625 million pixels, 13.1 million triangles per second | |
| Sound clock | 32,028 and 48,042 Hz | |
| Float from an address off by 1 (`lfs`, `lfd`) | exception | none |
| Double from an address off by 4 (`lfd`) | works | works |

SD card adapter in slot B, 1.9 GB card addressed by byte (the test's "port 2" is the socket under the console, which was empty):

| Way of reading | Speed | One read of 4 KB |
| --- | --- | --- |
| libogc | 1259 KB/s | |
| Ours, 16 MHz, copied by the CPU | 1341 KB/s | 4.3 ms, longest 4.6 |
| **Ours, 32 MHz, copied by the CPU** | **2183 KB/s** | 3.1 ms, longest 3.4 |
| Ours, DMA, 16 and 32 MHz | checksum of the data wrong (error `400`); works in Dolphin | |

**The first start of the game failed here** with "read error 400" (wrong checksum) on every sector, although the hardware test had read the same card without a fault. The last thing that libogc's
`sdgecko_initIO` does is to set the card's block length to 64 bytes, for reading the card's status. Cards up to 2 GB keep that, SDHC cards always use 512. libogc's own reader sets 512 again, and the hardware
test had used that reader first; the game had not. Now command 16 (block length 512) goes before every read. Our software card for Dolphin had ignored that command, which is why no test showed it; it obeys it
now and gives the same error with the old code.

**Confirmed on the console:** with this change the game's own program reads the ROM from the same card in slot B, started from Swiss.

**The game itself then started, but models and textures were drawn wrong.** The table it had made from the ROM on the console was right in all 7762 entries, so the ROM is read correctly. 
Three things that an emulator does not show were changed first: the command buffer is flushed after it is cleared, the fixed set-up is sent for every picture, and each texture unit has its own cache area. That did
not help. But that version also saved pictures of its video buffer to the card, and they gave the cause away: black, with upright stripes full of noise.

**The cause: the depth buffer was never cleared.** The renderer cleared it by drawing a rectangle at the very far end of the depth range (z = w). The emulator draws that, the console did not. So the noise that the
picture memory holds after power on stayed and hid nearly everything. The emulator showed the same kind of stripes once its depth buffer was filled with noise and never cleared. Now the chip clears depth itself, with a
copy that clears (`GX_CopyTex` with clear on, colour writing off), and the whole drawing area is cleared once at the start. **With this the picture is right on the console.**

**Later versions, all confirmed on the console:** the game runs from separate files inside `conker.gcm`, started from Swiss. It starts at once, because each 4 KB is checked when it is loaded and not all 64 MB
at the start. Saving on the memory card in slot A and on the SD card, rumble, and the camera on the C stick work.
The console's memory card screen shows the logo as banner and icon.

At 32 MHz a read of 512 bytes takes 1.6 ms, of 4 KB 3.1 ms and of 32 KB 15.7 ms, so few large reads are much better than many small ones. The CPU is busy for most of it: 13.7 ms for 32 KB,
or about 0.43 ms for each KB (the text of the test's log says 64 KB, which is wrong).

## The game's own checks

The US ROM has eleven checks that make the game misbehave quietly when it has been changed ([Functions](../docs/functions.md#checks-against-copying)). The build compares the whole
ROM with its SHA-1, which is stricter. Five checks then read the real cartridge words as before. Six add up N64 code that is not in memory in the port; they are answered
with the result the unmodified code gives.

## Tests

- **Strict build** (`make STRICT=1`): checks in the runtime, renderer, audio and platform parts, and memory filled with a pattern. Checks on every memory access of the game code make the program
  too big for the console; the test host on a PC does those.
- **Dolphin with its strict settings**: memory protection (MMU) on, data cache emulation on.
- **Crash screen**: a fatal error shows the registers, the N64 function name and the last log lines, readable from a photo, and saves them to SD if there is a card.
- **Hardware test** (`make hwtest`): tests memory, cache, ARAM, disc and SD speed, audio and graphics on the console without any game data, and shows a result screen to photograph.
