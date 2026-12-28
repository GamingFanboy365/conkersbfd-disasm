# Unused and cut content

Found by reading the ROMs. Each item says how sure we are:

- **Confirmed**: the data shows it is empty, unreachable or absent from a later build.
- **Candidate**: it looks unused, but not every way of reaching it has been traced.

## Levels removed between the prototypes and retail

The prototypes keep Rare's internal level names. Nine names gain an extra leading underscore in the debug
build, and those nine have geometry in the August 2000 build but none in debug or retail. **Confirmed.**

| ID | Internal name | Compressed geometry in ECTS |
|---|---|---|
| 3 | `W2_MOLEHOLE` | 2,619 bytes |
| 9 | `HITS_TEST` | 722 |
| 13 | `W2_WARZONE` | 3,113 |
| 15 | `W2_MISSILE_SILO` | 390 |
| 17 | `W1_DOG_FISH_NURSERY` | 2,939 |
| 21 | `W3_ED_TEST` | 5,134 |
| 22 | `MARK_TEST` | 374 (the common empty stub) |
| 31 | `PRESENT_CUTSCENE` | 374 (the common empty stub) |
| 62 | `WMP_HAUNTED_HOUSE` | 81,097 |

`WMP_HAUNTED_HOUSE` stands out. By its prefix it was a multiplayer version of the haunted house, and its
geometry is about as large as a full level. Retail has no geometry for it but still carries some of the
level's other data.

`WMP_ARENA` (ID 42) is a small leftover in both prototypes and has no geometry in retail.

## Models removed before retail

These models are in a prototype but have no match in retail, compared by geometry. **Confirmed** as removed; what
each was for is not known. Numbers are the prototype's own. The full list is in [Models](models.md).

| Model | Build | What it shows |
|---|---|---|
| Character 11 | ECTS | A blue mouse. Retail still has the empty slot |
| Character 47 | ECTS | An untextured biplane with a pilot |
| Character 67 | ECTS | A dogfish-like head in a pink bonnet, with a dummy |
| Characters 85 and 98 | ECTS | A winch with a grab; a purple hoverboard |
| Character 104 | ECTS, debug | A caveman body without a head |
| Props 28 to 35 | ECTS, debug | Eight jungle plants |
| Objects 25, 35, 89 and 90 | ECTS | A drinks carton, a green bottle and two flags |

## Speech and text with no known use

Retail has 39 speech files and 23 dialogue texts that nothing we have traced refers to. One text is a list of
accented letters that looks like a font test for translations. All are **candidates**. The lists are in
[Audio](audio.md) and [Text and dialogue](text.md).

Four retail cutscenes still ask for speech slots that are empty in retail but filled in the ECTS build.
**Confirmed.**

## The meadow sky

The August 2000 build has nine skies; debug and retail have seven. Sky 0 (textures 7235 to 7594) shows a
bright green meadow, a giant tree stump on a bushy hill, and snow-capped mountains. No level in that build
that uses a cube sky (mode 4) selects it. It is absent from debug and retail. **Confirmed unused** in that
build. See [Twelve Tales research](twelve-tales.md) for why it matters.

Sky 7, a plain field of clouds, is selected by `WMP_MAIN_WAR` and `WMP_BEACH_WAR`. Those levels
stop using a cube sky by the debug build.

## Leftovers in retail

| Item | Where | Status |
|---|---|---|
| Crash screen and debugger menus, with memory, struct, sound and soak-test pages | Debugger segment | Opens after a crash. Retail also needs cheat bit 13 (`0x2000`), set by the phrase `XFYHIJERPWAL IELWZS`; the prototypes do not |
| Language names (English, French, German, Spanish, Japanese) and five text slots, one filled | Front-end text | Candidate |
| Help text in five language slots; the four that are not English are unfinished placeholders | Help text | Placeholder text confirmed |
| Five cheat phrases that cannot be entered: VM INFO, SKIP CUTSCENES, SPEEDY MOVE, ALL GOOD CHEATS, INFO | Front-end cheat list; masked out by `0xFFC3FFFE` at `0x151EE464` | Confirmed. They work in the debug build |
| Placeholder cheat phrases such as `*HEAT THIRTY ONE` | Front-end cheat list | Candidate |
| Textures that no display list in the archive or game data refers to | Texture table | Candidate; many are animated or drawn by code |

## Unused code in retail

Nothing calls these functions in the US build, and no pointer to them was found. **Candidate**: a computed address is
still possible.

- A debug menu at `0x1503FB40`, with "RESETTING ALL TASKS" and "RESET TO PLAY !"
- A display list checker at `0x15040350`
- Two functions that draw straight into the frame buffer, `0x15040D9C` and `0x15040FCC`
- A routine at `0x15129C30` that moves a camera with the controller
- A second copy of most of the controller and Controller Pak library, which the prototypes do use

See [Functions](functions.md#unused-in-the-usa-build).

## Conker 64 logo and face

Every build, retail included, holds a full "CONKER 64" logo and a rendered Conker face made for the menu screens'
image format. Nothing that draws them was found. See [Twelve Tales research](twelve-tales.md).

## Spare sky pieces

Two runs of 72 textures (US 5315 and 5459) hold half-width copies of two sides of the daytime sky. No entry in the
sky table uses them, in any build. **Candidate**: other code has not been ruled out.

## Differences in the prototypes

- The task lists name entries that retail lacks, such as "Close The Blast Doors", "Beach Escape",
  "Lift Tunnel Escape" and "MP Haunted".
- The debug build's cheat list has placeholders where retail has finished phrases.
- Many subtitles were rewritten between debug and retail.
- 3,288 of the ECTS build's textures do not appear in retail. For debug the figure is 88.
