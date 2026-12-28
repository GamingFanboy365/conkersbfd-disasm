# Bats Tower

**Bats Tower** is a [chapter](Chapters.md) of Conker's Bad Fur Day about a ruined tower, the river beside it and the flooded machinery beneath. It is third
in the game's own chapter list and fourth in the official Player's Guide.[^g] The game writes the name without an apostrophe.

## Story and gameplay

1. **The job.** Snobbish [catfish](Catfish.md) ask [Conker](Conker.md) to deal with the "awful brute" (7/4)[^rom] that guards their safe, the
   [Bullfish](Bullfish.md). They offer ten percent of the contents.
2. **The tower.** Conker swims in past the chained fish. A foul-mouthed [cog](Cogs.md) demands his missing parts (11/1). Conker climbs the tower on narrow ledges and
   ropes, fighting bats, to pull a lever that opens an underwater grate.[^g]
3. **The cogs.** He stuns three runaway cogs with the [frying pan](Frying-Pan.md) and puts them back on their pegs. Then he runs on a wheel to drive
   the machine, which winds in the fish's chain.[^g] The three ladies turn on the big cog and leave for "the caribbean" (11/6).
4. **The safe.** The catfish swim to the safe and open it while Conker keeps off its guards with a [slingshot](Slingshot.md).[^g]
5. **The deep.** Wearing a lamp that stuns the one-eyed metal Clangs, he swims down a long shaft to pull a lever.[^g]
6. **The boiler room.** Conker drinks from a beer keg and urinates on the [Fire Imps](Fire-Imps.md) to put them out. They wake a walking boiler, "polished to the nth
   degree" (10/6). Each of four levers halts it so that he can smash its brass testicles, which he then rolls away. One fits a dent in the floor and the other flattens an enemy in the exit.[^g]
7. **The money.** Conker returns with the cash, learns that his ten percent comes to ten dollars, and decides to keep the lot (7/10). The Bullfish breaks
   loose and chases him until it crashes into a cliff. More cash is collected from its back.[^g]

## In the ROM

| Level | Internal name | Contents | Named tasks[^task] |
| --- | --- | --- | --- |
| 7 | `W1_DOG_FISH` | River | Meet the Toff Catfish; Open The Safe; Crazy Dogfish Escapes |
| 11 | `W1_COG_LAND` | Tower and cog room | Cog Needs His Women; Pull The Dogfish In; The Vampire Bats Tower |
| 18 | `W1_INSIDE_SAFE` | Inside the safe | Second Safe Lock Intro; Open The Blast Doors; Miners helmet; Inside Safe Cash |
| 23 | `W1_DOG_FISH_NURSERY_PART1` | Underwater tunnels | Through The Clang's Domain |
| 10 | `W2_BOILERROOM` | Boiler room | Fire Imp Frenzy; Boiler Big Nuts Boss; Bowling Bollocks |

The chapter list says "Bullfish", but level and task names say "dogfish". The boiler room is the only level here with the `W2_` prefix, which otherwise marks [It's War](Its-War.md).

## Differences between builds

The ECTS build has geometry for another level, 17 (`W1_DOG_FISH_NURSERY`), shaped like a maze. It goes with a task called "Baby Dogfish Money Chase". Debug has the level's name but no geometry, and retail has
neither.[^un] ECTS also has the task "Close The Blast Doors". A task named "Crazy Dogfish (dont select)" is in both prototypes.

Rare planned a return visit in which Marvin the mouse would be fed to the fish, in the manner of *Jaws*. It was dropped.[^wp]

## References

[^g]: *Conker's Bad Fur Day: The Official Nintendo Player's Guide*, section 4, "Bats Tower". Scan and text at <https://archive.org/details/conkersbadfurdaytheofficialnintendoplayersguidearchiveversion>.
[^rom]: Dialogue in the US build, cited as level/scene. Extract it with `python3 -m cbfd.text`; see [Text and dialogue](../../docs/text.md).
[^task]: Task records in the US build, with symbol names from the debug build. See [Text and dialogue](../../docs/text.md#names).
[^un]: [Unused and cut content](../../docs/unused-content.md) and [Models](../../docs/models.md#models-only-in-the-prototypes).
[^wp]: Wikipedia, "Conker's Bad Fur Day", <https://en.wikipedia.org/wiki/Conker%27s_Bad_Fur_Day>, section on cut content, citing Chris Seavor.

Categories: Chapters
