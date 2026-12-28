# Unused Content

**Unused content** in Conker's Bad Fur Day is material that is in a ROM but does not appear in the finished game, or that was planned and dropped. This page is a
summary. The full lists, with how sure each item is, are in [Unused and cut content](../../docs/unused-content.md).

## In the retail game

| Item | Notes |
| --- | --- |
| "CONKER 64" logo and a large Conker face | Left from the game's earlier title. In every build. Nothing was found that draws them. See [Twelve Tales research](../../docs/twelve-tales.md) |
| 39 speech files and 23 dialogue texts | No known use |
| Help pages in four more languages | Placeholders, still in English apart from a few swapped words |
| Test [cheats](Cheats.md) | Phrases such as SKIP CUTSCENES are present but blocked |
| Cheats 27 to 31 | Placeholders with no known effect |
| Expansion Pak support | The game still has code for 8 MB of memory, but it is always switched off. With it, the [Windy](Windy.md) hub would have 400 plants and motion blur |
| Crash debugger | Works only after a crash, and only with a cheat |
| Spare pieces of the daytime sky | Textures 5315 and 5459 onward in US |

Four scenes ask for speech that is not there. The ECTS build still has the files.[^un]

The title cards "Nintendo Presents", "A Rareware Game" and "Starring Conker & Berri" are not
unused. The retail game has code that draws them.[^code]

## Cut between the prototypes and retail

| ID | Level | Size of geometry in the ECTS build |
| --- | --- | --- |
| 62 | `WMP_HAUNTED_HOUSE` | 81,097 bytes, a full level |
| 21 | `W3_ED_TEST` | 5,134 |
| 13 | `W2_WARZONE` | 3,113 |
| 17 | `W1_DOG_FISH_NURSERY` | 2,939 |
| 3 | `W2_MOLEHOLE` | 2,619 |
| 9 | `HITS_TEST` | 722 |
| 15 | `W2_MISSILE_SILO` | 390 |
| 22, 31 | `MARK_TEST`, `PRESENT_CUTSCENE` | A plain floor |

Removed models include a blue mouse, a biplane, a purple [hoverboard](Hoverboard.md) and eight jungle plants. A sky with a green meadow and snowy mountains is in
the [ECTS prototype](ECTS-Prototype.md) but no level selects it.[^un]

### Systems

- **Little people.** In the ECTS build, two crowds of 15 tiny figures in orange robes and white headscarves walk around cavemen in the arena of [Tank](Tank.md). Driving over them
  gives points. In retail the crowd's code is empty and its pictures are gone.
- **Air bubbles** to collect under water, in three levels of the ECTS build. A conker of the same kind was programmed but never placed.
- **A censor beep.** The debug build can cover words in the speech with a tone, and has a cheat to turn it off. No speech file has the marks it needs.
- **Recorded demos** on the title screen of the ECTS build.
- **Unused objects**, such as a conveyor belt and something that explodes when touched. No level in any build has them.

These were read from the code and level data and not tried in a running game.[^un]

## Planned and never finished

These are from the developers' own accounts, as collected by Wikipedia.[^wp] None has been matched to ROM data here.

- **Poo Cabin tunnel.** Chocolate behind bars marks the entrance to a section that was not made. See
  [Anti-Gravity Chocolate](Anti-Gravity-Chocolate.md).
- **A longer "Yee Haa!"** in [Windy](Windy.md), with a cow used as a balloon.
- **A return of the bullfish**, to be killed with an exploding mouse.
- **Characters**: four cheeses, among them King Dick Cheesy III, and six cockroaches called the Drugrats.
- **"Lock-Up Ending"**, in which the game pretends to crash during the final fight and Conker bargains with the programmers. The finished
  [ending](Ending.md) keeps the core of this idea.
- **Outtakes** for the credits, and a last scene with [Berri](Berri.md) alive.

About a fifth more was planned than was made, mostly for lack of time. Nintendo also had some scenes removed, including a parody of the Ku Klux Klan and a joke about
Pokémon.[^wp]

## References

[^un]: [Unused and cut content](../../docs/unused-content.md) in this repository.
[^code]: Our reading of the disassembly. Addresses are for the US build unless noted.
[^wp]: Wikipedia, "Conker's Bad Fur Day", <https://en.wikipedia.org/wiki/Conker%27s_Bad_Fur_Day>, which cites developer commentary, interviews and contemporary press.

Categories: Development, Builds
