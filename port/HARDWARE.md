# Running on a real GameCube

Dolphin can run programs with mistakes that crash or hang a console. These rules apply to every part of the port. The hardware test has been started on a
real console and stops early, see [Reports from a console](#reports-from-a-console). The game has not been tried there yet. Most of this page holds for any GameCube program.

## Rules

| Trap | Rule |
| --- | --- |
| **Data cache.** The disc drive, ARAM, audio, graphics chip and EXI devices read and write memory behind the CPU's cache | Flush (`DCFlushRange`) before hardware reads a buffer, invalidate (`DCInvalidateRange`) before the CPU reads what hardware wrote. Buffers for hardware are aligned to 32 bytes and a multiple of 32 bytes long, and share no cache line with other data |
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
| **Memory card** can be missing, full, wrong or pulled out | The game goes on without saving and says so |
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
- **Resetting the L1 caches.** The flash invalidate bits of `HID0` (`ICFI`, `DCFI`) only work while the cache is on (same manual, table 2-4). Set them in the write that turns the caches on.
- **Empty BSS.** A DOL whose BSS size is 0 may meet a loader with a loop that cannot do 0. Give it a small, harmless area.
- **Uncached drawing.** Flush a buffer before writing to it through `0xC0000000`, or zeros still in the cache land on top of the picture later.
- **No endless waits.** Every wait for hardware at the start gets a limit and a message.

**Ask for a photo**, the loader and its version, the video cable, and whether other programs start from the same card.

## Reports from a console

GameCube, Action Replay disc, Swiss (version not known), SD card adapter in slot B.

| Program | Result | What it shows |
| --- | --- | --- |
| Hardware test 2, packed | Plain green | Nothing by itself |
| Hardware test 3, packed, with bars | Two bars (white, yellow), rest black | Swiss started it, it unpacked itself and its checksum was right. It stopped between the jump to the program and libogc's `SYS_Init`: in `PPCEarlyInit`, the command line or the BSS |

**Suspected, not proven:** the L2 reset with power management on, described above. Against it speaks that every program made with this libogc starts this way,
so a wait that always hangs would have been noticed. A plain program with the same libogc (`probe1`) will show whether the start is at fault or something in our own file. Hardware test 4 does the processor set-up in IBM's order with a limit on the wait. A second version with libogc's own
start is there to compare. Both pass in Dolphin, as did tests 2 and 3, so only the console can decide.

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
