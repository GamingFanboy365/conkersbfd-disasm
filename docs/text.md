# Text and dialogue

Tool: `python3 -m cbfd.text ROM OUT`. It writes JSON with ROM offsets to `text/`, plus `cutscenes.txt` for reading.

| | us, eu | debug | ects |
| --- | --- | --- | --- |
| Cutscenes and dialogue | 6 | 6 | 7 |
| Help text | 26 | 27 | 28 |
| Menus and credits | 28 | 29 | 30 |

## Cutscenes

Section > level > scene. The level index matches the level names below. A scene is itself an entry table, compressed in
the later builds and stored plain in ECTS. Entry 0 starts with four 16-bit counts: **A** actors, **M** motion tracks, **C** command tracks,
**T** texts. Then come A + A entries (positions, then models or animation: a guess), M motion entries, C command
tracks and T texts. The counts add up for every scene in all four builds (483, 483, 475 and 398).

A command track is a list of 8-byte commands:

| Byte | Meaning |
| --- | --- |
| 0 | Command. 0 starts a group, and the rest of the first word is its time in ticks |
| 1 | Delay in ticks after the previous command |
| 2-3 | Argument |
| 4 | Action |
| 5 | Style (text only; 0-2, meaning unknown) |
| 6-7 | Extra value |

| Command | Meaning | How we know |
| --- | --- | --- |
| 7 | Text. Argument = text entry; action 0 show, 2 next page, 1 close | In retail, 827 of 864 showings turn exactly as many pages as the text has |
| 11 | Speech. Argument = speech file; action 0 play; extra = volume 0-255, 0 meaning full | Handler at US 0x150265CC |
| 6, 10 | Sound effect (argument = effect) | Inferred: the highest value stays just under the effect count in every build |
| 8 | Music (argument = sequence) | Inferred the same way |
| FF, FE, FD | Track header; FF holds the scene length | FF fits; the others are unknown |

There are **60 ticks a second**: scenes with one speech file close their subtitles a little before the audio ends (median 57
ticks per second of audio, with the upper deciles at 60).

**Subtitle to speech.** A line does not name its audio file. The link is time: the extractor gives each showing the speech
file playing at that moment. In retail this finds one for 771 of 864 showings. The rest are scenes without speech, or
lines that fall outside every file.

The words after FF, FE and FD are unused and often hold scraps of ASCII such as decimal numbers and column headings,
apparently from a text export of the authoring tool.

## Characters

Text is one byte per character, ending in 0. Unlisted codes appear as `{XX}` in the output.

| Code | Meaning |
| --- | --- |
| 0A | New line |
| BD (BB in ECTS) | Page break. BE and BF moved the same way, from BC and BD |
| A1-A4 | Prefix; probably colour. A1 follows the end of a coloured run, so it looks like "normal" |
| B2-B5 | Symbols used in place of swear words |
| A6 | Before a censored word. Meaning unknown |
| A8, A9 | A and B buttons (from the wording around them) |
| AA-AD | C buttons: left, right, up, down |
| AE, AF, B0, B1 | Z, L and R buttons, control stick (moves from side to side) |
| BC | The next two bytes are one character of the double font |
| B6-B9, BA, BE, BF | Not identified |

The signs are textures: 2164 (A), 2168 (B), 7731 (Z), 2941 (L), 3668 (R), 2985, 3744, 4695 and 1689 (C) and 2023-2028 (stick).

## Help text

Language slot (5) > level > two entries: the text, and a list of 16-bit speech ids. The US routine at 0x15080828 loads it
and steps through the list. Slot 0 covers six levels, the others three.

Slots 1-4 are **unfinished placeholders in every build, retail included**. They repeat the English hints with the language's
name dropped in ("SPANISH", "GERMAN", "JAPANESE"), and slot 2 (French) is the English text with
"the" and "and" swapped for "le" and "et".

## Menus, chapters, credits, cheats

Language slot (5) > file: 0 menus, 1 multiplayer and pause, 2 chapter names, 3 credits. A file is a run of 0-terminated
strings, each starting on an even offset. Retail fills slot 0 only. Debug and ECTS fill all five slots, but all with the same
English text; ECTS has no credits, and its slots 1-4 are compressed twice.

**Cheat phrases** are stored sideways in the menus file: 19 strings of 32 characters, where string *n* holds letter *n* of
all 32 phrases. The block starts at string 144 in retail, 132 in debug and 126 in ECTS. A few debug strings have an extra 33rd
character. In retail and debug, words that the entry screen recognises follow the block.

## Names

- **Tasks** (start points) are records in game data: name pointer, flags, id, level, two more bytes and two pointers. They are 20
  bytes long, 28 in ECTS. Some records have no name.
- **Levels:** 69 `D_BACKGROUNDS_*` names in the debugger overlay of the two prototypes, in the same order. Debug puts
  an underscore before nine of them (3, 9, 13, 15, 17, 21, 22, 31 and 62), probably to mark levels no longer in use.
  Retail has no level names, so its `levels.json` is empty.
- **Task symbols:** 202 `D_TASKS_*` names, debug only.

## Counts

| | us | eu | debug | ects |
| --- | --- | --- | --- | --- |
| Scenes with text or speech | 319 | 319 | 317 | 250 |
| Texts | 887 | 887 | 888 | 420 |
| Help entries | 18 | 18 | 18 | 17 |
| Menu files | 4 | 4 | 20 | 15 |
| Task records | 204 | 204 | 202 | 180 |
| Failed | 0 | 0 | 0 | 0 |

## Differences between builds

US and EU text is identical. The others were compared on letters and digits only, ignoring spacing and punctuation:

- **Debug to retail:** 96 of 888 texts are not in retail in the same words. Most are spelling and wording fixes, several towards
  American spelling.
- **ECTS to retail:** 95 of 420 are not in retail in the same words, spread over 25 levels, most in levels 1, 11, 12 and 35.
- **Cheats:** ECTS has five phrases that later builds replaced (columns 0, 4, 6, 7 and 12) and placeholders from column 20
  on. Debug has asterisks in columns 0 and 12 and placeholders from 24. In both, column 13 is a debug phrase; retail
  puts what looks like scrambled letters there. Columns 27-31 in retail are still damaged placeholders.
- **Tasks only in ECTS:** "Close The Blast Doors", "Baby Dogfish Money Chase", "Beach Escape", "Lift Tunnel Escape",
  "MP Haunted". "Crazy Dogfish (dont select)" is in ECTS and debug only.
- **Menus:** legal lines about sound technology, the age notice and the rumble pak prompt were added
  after debug.

## Text with no known use

**Candidate unused** (US and EU, 23 texts, level/scene:text): these are stored, but no command in their own scene shows
them.

- 0/9:2; 2/9:7-10 and 12; 6/28:5; 12/11:6 and 10; 12/13:4; 12/23:6 and 10; 19/18:0; 48/3:5; 60/1:3; 64/10:0; 64/19:0; 67/3:0
- **6/1:3 and 4:** one French line, and a list of accented letters that looks like a **font test for translated versions**.
  ECTS and debug have a second copy in 6/31.
- 53/0:0, 53/1:0 and 53/2:0 look like song lyrics. Something other than cutscene commands, such as code timed to the music, may show
  these.

In debug, scene 28/10 also has six texts that are never shown.
