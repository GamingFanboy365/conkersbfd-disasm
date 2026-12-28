# Running on a real GameCube

Dolphin can run programs with mistakes that crash or hang a console. These rules apply to every part of the port. **Nothing has been run on a console yet.**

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

## The game's own checks

The US ROM has eleven checks that make the game misbehave quietly when it has been changed ([Functions](../docs/functions.md#checks-against-copying)). The build compares the whole
ROM with its SHA-1, which is stricter. Five checks then read the real cartridge words as before. Six add up N64 code that is not in memory in the port; they are answered
with the result the unmodified code gives.

## Tests

Planned; none of these exists yet.

- **Strict build** (`make STRICT=1`): fills memory with a pattern, checks addresses, alignment, stacks and buffers, and stops with a report.
- **Dolphin with its strict settings**: memory protection (MMU) on, data cache emulation on.
- **Crash screen**: every fatal error shows the registers, the N64 function name and the last log lines, readable from a photo, and saves them to SD if there is one.
- **Hardware test** (`hwtest.dol`): tests memory, cache, ARAM, disc and SD speed, audio and graphics on the console without any game data, and shows a result screen to photograph.
