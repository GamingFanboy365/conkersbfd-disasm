# Audio microcode

How the US build turns voices into sound on the RSP: the command list, the arithmetic, and how the GameCube port does the same work.
Found by reading the microcode and by running it: an RSP interpreter runs the ROM's own microcode, and
the port's C code is compared with it bit by bit (`port/tests/audio`).

## The task

| Field | Value |
| --- | --- |
| Type | 2 (audio) |
| Boot code | `0x800290D0`, 0xD0 bytes |
| Microcode | `0x800291A0` |
| Data segment | `0x8002C960`, 0x800 bytes |

- There is one audio microcode. MP3 is one of its commands, in a part that is loaded when needed (0x9C0 bytes from microcode + 0xF70).
- The game's CPU code does most of the MP3 work: header, Huffman, dequantisation, stereo and the inverse MDCT (`mp3_*`). The microcode only does the last
  step, the polyphase synthesis.
- `audio_handle_frame` runs on every second retrace (30 times a second). It makes 736 samples, or 552 when 249 or more samples of the previous
  buffers are still waiting (`AI_LEN`). The samples come in passes of **184**, each with its own part of the list.
- The rate asked for is 22,050 Hz. The N64 divides its video clock by 2,208, which gives 22,048 Hz. Sound is 16-bit stereo.

## Memory

Data memory addresses in commands are relative to 0x500. A buffer is 184 samples = 0x170 bytes.

| Address | Content |
| --- | --- |
| -0x100 (0x400) | Table: ADPCM codebook or filter factors |
| 0 | First voice buffer, also the interleaved output (0x2E0 bytes) |
| 0x170 | Second voice buffer |
| 0x4E0, 0x650 | Dry left, dry right |
| 0x7C0, 0x930 | Wet left, wet right (input of the echo) |

Transfers with RDRAM: both addresses are cut to multiples of 8, the length is rounded up to 8.

## Commands

Each command is two words, `w0` and `w1`. The command is `w0 >> 24`; the top bit is ignored. `hi` and `lo` are the halves of a word.
*limit* means limited to 16 bits.

| | Command | Fields |
| --- | --- | --- |
| 0 | Overdrive | `w0.lo` buffer, `w1.hi` level (unsigned), `w1.lo` gain |
| 1 | ADPCM decoder | `w0` state address. `w1`: flags 31-28, output bytes 27-16, input offset 15-12, output address 11-0 |
| 2 | Clear | `w0.lo` address, `w1` bytes (rounded up to 16, at least 16) |
| 3 | Envelope mixer | `w0` bit 16: start. `w0.lo` right start volume. `w1` state address (0x50 bytes) |
| 4 | Load | `w0` bits 23-12 length, 11-0 address, `w1` RDRAM address |
| 5 | Resampler | `w0` state address (16 bytes). `w1`: bit 30 start, 29-14 pitch (0x8000 = 1), 13-2 input address, 1-0 output buffer: 0 first, else second |
| 6 | Save | Like load, other direction |
| 7 | MP3 synthesis | `w0 & 0x1E` place in the window, `w1` block address |
| 8 | MP3 state | `w1` address of 0x440 bytes |
| 9 | Volume parameters | See below |
| A | Move | `w0.lo` source, `w1.hi` target, `w1.lo` bytes, in steps of 16 |
| B | Load table | `w0.lo` bytes, `w1` address |
| C | Mixer | `w0.lo` gain, `w1.hi` source, `w1.lo` target |
| D | Interleave | None. Dry left and right to address 0 |
| E | Pole filter | `w0` bit 16 start, `w0.lo` gain or buffer, `w1` bits 31-24 buffer, 23-0 state address (8 bytes) |
| F | Loop state | `w1` address of the ADPCM state at the loop point |

### 0 Overdrive

`y = limit(x * gain) * level >> 16`. Not seen in the recorded scenes; checked with random lists only.

### 1 ADPCM

Frames of 9 bytes give 16 samples. High half of the first byte: scale (values above 12 count as 12). Low half: codebook entry. An entry is two rows of eight
factors, *p* and *q*. Samples are made eight at a time from the last two before them, *a* (older) and *b*:

`y[i] = limit((p[i] * a + q[i] * b + sum of q[i-1-j] * r[j] for j < i, + r[i] * 2048) >> 11)`, with `r` = 4-bit value shifted left by the scale.

16 samples of state come first in the output. Flag 1 starts from zero, flag 2 takes the state of command F instead of the voice's own.

### 3 and 9 Envelope mixer

Command 9 runs from each part into the next, so the game sends the flags in the order 6, 4, 0:

| Flags (`w0` 23-16) | Sets |
| --- | --- |
| 6 | Left start volume `w0.lo`, dry level `w1.hi`, wet level `w1.lo`, and then both of the following |
| 4 | Right target volume `w0.lo` and rate `w1` (16.16, change over eight samples), and then the following |
| 0 | Left target and rate |

The volume moves by the rate until it reaches the target. Eight samples share a step, each at its own part of it. For every sample:

- `s' = round(s * 32767 / 32768)`, or `-s` on a side that is turned over
- `gain = round(volume * level / 32768)` for dry and wet
- `bus = limit(bus + round((s' * gain - bus) / 32768))`

Bit 0 of the dry level turns the left side over, bit 0 of the wet level the right side: this is the surround effect. Bit 1 of the same words asks for a
ramp from one sign to the other over the first eight samples. Surround was not seen in the recorded scenes; checked with random lists.

### 5 Resampler

Four-point interpolation with a table of 64 phases (data segment + 0xC0). The products are rounded one by one, the sum is limited. The state holds four samples
and the fraction.

### C Mixer

`d = limit(round((d * 32767 + s * gain) / 32768))`

### E Pole filter

The table of command B decides which filter it is.

- First two factors 0: **low pass with one pole**, on the first or second voice buffer. `y = limit((gain * x + c * y1) >> 14)`, done eight samples at a time with the
  powers of *c* from the table. The start flag has no effect: the microcode tests it after a shift and really sees bit 14 of the gain, which is never set.
  On the second buffer it also writes over the last eight samples of the first, which nothing reads afterwards.
- Else: **resonant filter with two poles**, on the buffer in `w0.lo`. `y = b0 * x + b1 * x1 + b0 * x2 + 2 * a1 * y1 + 2 * a2 * y2`. Every product is rounded, every sum
  limited.

### 7 MP3 synthesis

The block has 8 bytes of gains (two 16.16 numbers) and 18 x 32 sub-band samples, which are replaced by 576 output samples. It is the standard's
synthesis with a fast 32-point cosine transform in 16 bits. The state is the standard's V buffer in two halves of 17 rows of 16. Window and cosines are in the data
segment from 0x2C0. The second gain is used for output samples 17 to 31 when the place in the window is odd.

## On the GameCube

`port/audio` does the list on the CPU. The tables are read from the game's data segment while it runs.

- `audio_task.c`, `mp3_synth.c`: exact, in integers.
- `audio_fast.c`, `kernels_ps.S`: the most expensive commands with paired singles, used on the GameCube. ADPCM and the voice states are exact. The rest can be off by a few units.
  Build with `AUDIO_EXACT` for the exact version.
- `ai_ring.c`, `ai_gc.c`: output. The game's buffers are copied at once, brought to 48 kHz and queued. A reserve of 48 ms, which is not shown to the
  game, covers late frames. The resampler follows the fill level by up to 0.4 %, because the video and the audio clock of a console are not in step.

The MP3 code of the game stays as it is, so the lip-sync records work unchanged.

Against the microcode, over 17,596 recorded tasks (logos, title, menu, speech, several levels, water, echo) and 24,000 random ones:

| Version | Result |
| --- | --- |
| Exact | No difference in any sample or state |
| Fast | Recorded scenes: signal to difference 63 to 85 dB. At most 7 units off, 54 in one test with an echo setting forced on |

Time in Dolphin, which does not count cache misses, for the list of 1/30 s: 0.5 to 1.8 ms on average, 3.0 ms at most (exact version: 12.5 ms at most).
Instructions for 1/30 s with the output resampler: 0.4 to 0.55 million on average, 1.5 million at most. The time on a console is not measured.

The game's audio thread waits for sample data that is not yet in the port's ROM cache. If that takes longer than the reserve, the sound fades out and starts again.
In Dolphin this happens with a disc image, where one seek takes 50 to 200 ms, and not when disc reads are fast.
