# Debug Prototype

The **debug prototype** is a build of Conker's Bad Fur Day made on October 25, 2000, about eight weeks before the US retail version.

| | |
| --- | --- |
| Build time in the ROM | Oct 25 2000 22:45:59 |
| Name in the header | `CONKER BFD DEBUG` |
| Region code | `NFUE` |
| Size | 64 MB |
| Key in this project | `debug` |

An encrypted version for a development cartridge also exists. It differs from the decrypted one by 61 bytes, in the header and boot code.[^bld]

## What it is

The game is nearly finished. All nine [chapters](Chapters.md) are in, and 7,722 of its 7,810 textures are in retail as well. It keeps things that Rare took
out or closed off before release, which makes it the most useful build for understanding the code:

- It has the internal names of the levels, such as `W1_BULL_PADDOCK`.
- It has 202 symbols for tasks, starting with `D_TASKS_`.
- The crash debugger always opens after a crash. In retail it needs a [cheat](Cheats.md).[^code]
- All cheat phrases can be entered, including the five test phrases that retail blocks: skip cutscenes, fast movement, all cheats, timing information and one
  shown only as asterisks.[^code]

## Differences from retail

| Area | Debug | Retail |
| --- | --- | --- |
| Tasks | 202 | 204 |
| Dialogue texts | 96 of 888 are worded differently | |
| Speech | Seven files were later recorded again or replaced | 453 files, against 450 |
| Music | Three sequences differ and three are missing | 149 sequences |
| Notices | "Copyright Rare Ltd 2000" | 2001, plus the Dolby, Miles, MP3, age and Rumble Pak notices |
| Chapter titles | "Experimenting", "Buga the Cnut" | "Casualty Dept.", "Buga the Knut" |
| Cheats 24 to 26 | Placeholders | Chapter cheats |

Except for WELDERSBENCH, the chapter cheats of the retail game have no unlocking code here. BEELZEBUBSBUM does something else here: it turns off a [censor beep](Unused-Content.md#systems).
No speech file has the marks that would start the beep, so nothing should be heard either way.[^un]

The credits have small corrections in retail, mostly to the spelling of names, and give credit for "La Marseillaise".[^cred]

## Leftovers

- Holding all four C buttons opens the crash debugger.[^un]
- Eight jungle plants (props 28 to 35) and a caveman body without a head (character 104) are gone from retail.[^un]
- Level 42, `WMP_ARENA`, still has some geometry.[^un]
- Nine level names have an extra underscore in front. Those nine levels had geometry in the [ECTS prototype](ECTS-Prototype.md) and have none here.[^un]

## References

[^bld]: [Supported builds](../../docs/builds.md) in this repository.
[^code]: Our reading of the disassembly. Addresses are for the US build unless noted.
[^cred]: Credits text in the US build, `credits` in the extracted menu text.
[^un]: [Unused and cut content](../../docs/unused-content.md) in this repository.

Categories: Builds
