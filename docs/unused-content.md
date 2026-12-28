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

## Expansion Pak support

The game was once meant to do more with 8 MB of memory. A byte says whether the Expansion Pak is there, and code in every build tests it.
Only the ECTS build lets it stay on. **Confirmed** from the code; nothing here has been tried on a console.

| Build | Flag | How it is set |
|---|---|---|
| ECTS | `0x80013ED0` | On when the memory size at `0x80000318` is 8 MB |
| Debug | `0x80017EE0` | Set the same way, then cleared by the next few instructions |
| USA, Europe | `0x80038080`, `0x800383E0` | Always cleared, by `expansion_flag_clear` in the USA build |

What the flag still controls in the USA build:

| Function | With the flag on |
|---|---|
| `memory_limits_init` | the four limits at `0x80038090` move from the end of 4 MB (`0x803F5000`) to the end of 8 MB (`0x807F5000`) |
| `plants_init_level` | plants are also set up in `THE_WINDMILL` (level 6) |
| `motion_blur_set` | motion blur also works in `THE_WINDMILL` |
| `level_sky_init`, `sky_set` | all 360 tiles of a cube sky are loaded at the start of the level and let go when the sky changes |
| `character_spawn` and `0x1502FD70` | skip special cases that depend on `FRONTEND` (level 29) |

The Windmill's own level header asks for 400 plants in all four builds, as many as any level has. With the flag off they are never made,
so the [Windy](../wiki/github/Windy.md) hub has no plants of this kind in the finished game.

The ECTS build also has a larger picture that needs the flag. `0x151CCD7C` scales the screen by about 1.56 across and 1.58 down for the logo
level (33), and elsewhere when a setting and two other conditions allow it. The function is not in retail in this form.

## Leftovers in retail

| Item | Where | Status |
|---|---|---|
| Crash screen and debugger menus, with memory, struct, sound and soak-test pages | Debugger segment | Opens after a crash. Retail also needs cheat bit 13 (`0x2000`), set by the phrase `XFYHIJERPWAL IELWZS`; the prototypes do not |
| Language names (English, French, German, Spanish, Japanese) and five text slots, one filled | Front-end text | Candidate |
| Help text in five language slots; the four that are not English are unfinished placeholders | Help text | Placeholder text confirmed |
| Five cheat phrases that cannot be entered: VM INFO, SKIP CUTSCENES, SPEEDY MOVE, ALL GOOD CHEATS, INFO | Front-end cheat list; masked out by `0xFFC3FFFE` at `0x151EE464` | Confirmed. They work in the debug build |
| Placeholder cheat phrases such as `*HEAT THIRTY ONE` | Front-end cheat list | Candidate |
| An effect that was taken out: `removed_effect_create` (`0x151A11CC`) is empty, and three functions that nothing calls still pass it long lists of values | Game code | Confirmed empty; what it looked like is not known |
| `strap_shape_test_line` (`0x151B4B78`), a strap shape that is only a straight line of fixed points from -1000 to 1000 | Table `0x8008FAF8` | Candidate; looks like a test |
| `debug_check_collision_lists` (`0x15114F44`), stops the game on bad collision entries in levels 18, 19 and 54 | Game code | No caller found |
| `debug_printf` (`0x80002088`), still called on sound errors but prints nowhere | Boot code | Confirmed |
| Two tables of level draw functions (`0x8008CD74`, `0x8008CD7C`) | Level header bytes `0xC` and `0xD` | Entry 0 in every level |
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

## Systems removed before retail

Found while naming the functions that only the prototypes have. All of this was read from the code and the level data; none of it was tried in a running game.
Addresses are for the build named in the second column.

| What | Build and code | What it does | Used there? |
| --- | --- | --- | --- |
| Little people | ECTS `0x150ED900` | 15 tiny figures walk around a character. They have grey faces, white headscarves and orange robes with a green hem (textures 2150 to 2160). A tank that drives over them scores, and shots throw them away | Yes: two groups in level 36, the arena of Tank, around a caveman (character 22). Retail keeps the call, but the function is empty and the textures are gone |
| Air bubbles and conkers to collect | ECTS `0x15088ED0` | Flat pictures placed in a level. A bubble (texture 1155) gives air back under water. A conker (texture 1521) only makes stars and a sound | Bubbles: 21, in levels 11, 19 and 23. Conkers: never, and the loader turns every pickup into a bubble. Debug still loads them, but no level has any |
| Censor beep | Debug `0x151F4CE4`, `0x1520BDD0` | Marks in the speech and sound data replace the sound with a tone. The cheat in place 2 (BEELZEBUBSBUM) turns this off | The code is complete, but no speech file in any build has such a mark. Whether sound effects have them was not found out |
| Recorded demos | ECTS `0x151CA64C` | The title screen plays five recorded games in random order | Yes. In retail the state that starts them is empty |
| Four-chapter menus | ECTS `0x151C5910` | Three menu pages with four fixed starting points each | Yes. Retail has the save files there |
| Conveyor belt | ECTS `0x15108554` | Object type `0x47`: moves its texture and whatever stands on it | No object in any build has the type |
| Projected picture | ECTS `0x1510E810` | Object type `0xF`: a picture shifted as if another object threw it, like a lamp | No |
| Mine-like object | ECTS `0x1510F104` | Object type `0x12`: attacks when touched, then hides | No |
| Flying movement | ECTS `0x15050B84` | A character that banks up to 70 degrees and pitches | Yes: once, for the biplane in level 3, itself a removed level |
| Swinging control stick | ECTS `0x1503EA88` | Draws a small 3D control stick inside a line of text | Retail uses animated pictures |
| Script commands | ECTS `0x15075B10` and others | Four commands for characters, such as staying behind a group, or keeping a distance from a type of character | Not checked |
| Screen sizes | Debug `0x150081B0` | Seven, from 160 x 120 to 640 x 480 | The game picks 292 x 216. ECTS also uses 456 x 342 with 8 MB of memory |
| Graphics lock-up tracer | ECTS `0x1508A870` | If drawing hangs, repeats the frame step by step to find the bad command | Yes |
| Letters on the cartridge | Debug `0x8000381C`, ECTS `0x8000361C` | Compares four letters in the cartridge's boot area with `OJFS`, `PMFS`, `LSFS`, `MPFS` (debug also `PCFS`, `CS01`) and would stop the game | No: switched off in both. What the letters stand for is unknown |
| Crash on purpose | Debug `0x1501C790` | Holding all four C buttons opens the crash debugger | Yes |

The ECTS build cannot save: the functions that store a game are empty. It also treats every cutscene as already seen.

## Differences in the prototypes

- The task lists name entries that retail lacks, such as "Close The Blast Doors", "Beach Escape",
  "Lift Tunnel Escape" and "MP Haunted".
- The debug build's cheat list has placeholders where retail has finished phrases.
- Many subtitles were rewritten between debug and retail.
- 3,288 of the ECTS build's textures do not appear in retail. For debug the figure is 88.
