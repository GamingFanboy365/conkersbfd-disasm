# Audio

Tool: `python3 -m cbfd.audio ROM OUT`. Archive sections:

| | us, eu | debug | ects |
| --- | --- | --- | --- |
| Speech | 22 | 22 | 23 |
| Sound banks | 23 | 23 | 24 |

## Speech

A plain archive table (flags 0): 462 slots, 377 in ECTS. There is no file header. Each file is a chain of MPEG-2
Layer III frames, 22,050 Hz mono, mostly 24 kbit/s with some 32, 40 and 48 kbit/s frames, with **lip-sync records**
placed between frames:

| Bytes | Content |
| --- | --- |
| 2 | `L:` (4C 3A) |
| 1 | 1; 2 only in files 9 and 10 (files 9, 10 and 14 in ECTS). Meaning unknown |
| 1 | Shape code. Codes come in groups (5-10, 15-20, 25-30, 35-40, 75-80, 85-90); meaning unknown |
| 4 | Length in samples, four 7-bit groups, high bits set |
| 1 | 0 |

The length runs to the next record: over all 220 retail files that have records it agrees with the distance to the next
one to within 3 frames. The last record of a file has length 0. `lip_sync_update` reads them while the speech plays.
In the prototypes it also accepts records that start with `B`, which switch a censor beep on and off, but no file has one. See
[Unused and cut content](unused-content.md#systems-removed-before-retail).

A standard player chokes on the records, so the extractor removes them from the `.mp3` and lists them in
`audio/speech/index.json` as `[start sample, second byte, shape code, length]`.

After the last whole frame there are up to 1,134 leftover bytes: often an ID3v1 tag (156 retail files), then pieces of
MP3 frames with every 32-bit word byte-reversed, which looks like stale encoder buffer. They are dropped, and
counted per file.

## Sound banks

| Part | Content |
| --- | --- |
| 0 | Bank index, compressed. Magic `B1` |
| 1 | Sound and instrument records (the "ctl" data) |
| 2 | VADPCM sample data ("tbl") |
| 3 | Sequences. Magic `S1` |
| 4-6 | Retail only: MP3 Huffman offsets, value tables and decoding trees, uncompressed |
| 4 | Debug only: the same tables as one compressed block (59,552 bytes = the three retail parts added together) |

ECTS has parts 0-3 only.

**Index.** Libultra's bank header, but with packed pointers: `B1`, bank count, offset of the bank; then instrument count,
flags, sample rate (22,050), percussion (0) and one word per instrument. Word 0 is the plain offset of instrument 0,
stored in the index itself. Every other word is `offset / 8` in the top 24 bits, pointing into part 1. The low byte of
an effect's word is its record size minus 1, capped at 255. The low byte of an instrument's word is not understood.

- **Instrument 0** holds the sound effects: 1,762 in retail, 1,758 in debug, 1,572 in ECTS.
- **Instruments 1-169** (1-166 in ECTS) are musical. Sequences pick them with controller 32 as a bank number: instrument =
  128 x bank + program. That is inferred from the values used: bank 1 only goes up to program 41, and 128 + 41 = 169.

**Records** are the standard libultra structures (`ALInstrument`, `ALSound`, envelope, key map, wave table, loop,
codebook), except that offsets are relative to the start of the effect or instrument record they belong to.
All samples are VADPCM with order-2 codebooks; there are no raw samples.

**Rates.** An effect plays at 22,050 x 2^((key base x 100 + detune - 6000) / 1200) Hz. This gives sensible rates (15,956,
15,592, 22,050, 7,978, 11,025 Hz...), and the WAV files use it. Its other key-map bytes do not hold normal ranges; they are
exported untouched. Instrument samples are written at 22,050 Hz with the root key in the `smpl` chunk (when looped)
and in `audio/sounds/bank.json`.

**Sequences.** 149 in retail, 146 in debug, 84 in ECTS. Libultra compact MIDI: 16 track offsets and a division
(384 or 480), with `FE` back references, note lengths inside note-on, and loop events. They are written as format 1
MIDI. Counted loops would be unrolled; endless ones become `loopStart` / `loopEnd` markers and play once. Sequences 3 and
58 have a second loop end with an invalid offset straight after an endless loop; it can never be reached and is skipped.
The `.mid` files use the game's own instrument numbers, so a General MIDI player will pick the wrong sounds.

## Checks

| | us | eu | debug | ects |
| --- | --- | --- | --- | --- |
| Speech files | 453 | 453 | 450 | 377 |
| Samples (effects + instrument sounds) | 2,786 | 2,786 | 2,772 | 2,472 |
| Looped samples | 491 | 491 | 491 | 425 |
| Sequences | 149 | 149 | 146 | 84 |
| Failed | 0 | 0 | 0 | 0 |

- **VADPCM:** each loop record stores 16 decoded samples from the original encoder. Every one that can be compared
  matches our output: 486 of 490 exactly in retail, the other four within 2 units (rounding and clipping at -32,768).
- Every sample decodes to exactly 16 values per 9 bytes. Median spectral flatness is 0.08 (white noise is near 1), and
  only 8 samples clip in more than 1% of their values.
- An independent decoder read all the cleaned US and ECTS `.mp3` files without a warning.
- All US MIDI files were re-read by a separate parser. Every track is well formed.
- One oddity in every ROM: effect 928 has a loop end of 10,430 in a sample of 10,400. The loop is clamped and reported as a
  warning.

## Differences between builds

Speech was compared as cleaned MP3 data. US and EU are identical.

| | Slots |
| --- | --- |
| Empty in retail | 81, 109, 120, 157, 159, 207, 304, 394, 396 |
| Empty in debug | 12, 81, 109, 120, 157, 159, 258-259, 347-348, 394, 396 |
| **Only in ECTS** | 81, 109, 120, 157, 159 |
| In ECTS and debug, not retail | 207, 304 |
| Replaced between debug and retail | 87, 152, 178, 234, 252, 309, 424 |
| Added to retail since debug | 12, 258-259, 347-348 |

12, 258-259 and 347-348 also hold files in ECTS, but different ones from retail's. ECTS stops at slot 376. Of its 377
files, 286 are the same in retail, 84 were replaced and 7 were removed.

Sequences 35, 66 and 143 differ between debug and retail, and 146-148 are new in retail.

## Speech with no known use

[Text and dialogue](text.md) describes how cutscenes and help text name speech files. In US, code was also searched for
fixed ids: 190-192 and 200-201 are picked at random by one routine, and 193-199 belong to the cheat entry screen.

**Candidate unused** (US and EU, 39 files): 1, 4, 8, 59, 60, 68, 80, 86, 108, 110, 113, 114, 117, 125, 126, 145, 185, 202,
238-242, 250, 258, 259, 279, 342, 368, 369, 420, 423, 424, 445, 447, 458-461.

This is not proof. Three other paths can play speech and were not traced: a character script command (table entry at
0x80086990, two-byte id), a callback at 0x1509E640 whose caller supplies the id, and a boot-code routine (0x8001A3FC) that
computes the id as 100 x a stored number + an argument.

Four cutscenes ask for speech slots that are empty in retail: slot 120 (level 6 scene 6, level 34 scene 3, level 37 scene 2)
and slot 157 (level 35 scene 16). Both slots are filled in ECTS.
