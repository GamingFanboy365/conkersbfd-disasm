# Rock Solid

**Rock Solid** is a nightclub for living rocks in the [Uga Buga](Uga-Buga.md) [chapter](Chapters.md) of Conker's Bad Fur Day. It also gives its name to one of the chapter's areas.

## Getting in

Bouncers keep [Conker](Conker.md) out at first; one tells him "no sneakers" (2/9).[^rom] After he finds a caveman's headdress, a gang of cavemen follows him to the door. When he strikes one of the
[rock creatures](Rock-Creatures.md) outside, the gang joins in, until none are left.[^g] The doorman gives in but still asks for a password. The first guess is "felatio";
"fedelio" is accepted (2/9).

## Inside

The club is a single round cave with a sunken dance floor, a bar, and dancers. The goal is to free [Berri](Berri.md), who is held in a cage.[^g]

1. Conker rolls a boulder from behind the bar onto a floor switch by the entrance ramp.
2. He drinks from a keg and urinates on one of the drunken rocks, which curls into a ball. He steers it through the middle door the same way, then pushes it up a ramp onto a second switch.
3. Two more doors open. A rock washed into each opens the cage.[^g]

Berri runs past without recognizing Conker in his headdress (49/4). There is cash in her empty cage.[^g] When he tries to follow her, a weasel stops him because of the money and takes him to see "the
boss" (49/10), [Don Weaso](Don-Weaso.md).

## In the ROM

The club is level 49, `W1_ROCK_SOLID`. It has five scenes with text or speech. The task records are "Rock Solid", "Rock Solid Roll Rock", "Rock Solid Cash" and
"MEET WEASEL BOSS", plus two without names, which the debug build calls `ROCK_SOLID_DOOR` and `ROCK_SOLID_DANCING`.[^task] The rocks outside belong to level 2, where the matching symbol is
`ROCKY_BOUNCERS`.

## Differences between builds

In the debug build, the first guess at the password is a run of censor symbols. Retail spells it out. The ECTS build has no named "Rock Solid Roll Rock" task. Its cash
pickup has the stock lines used all over that build, while retail has a joke about "jet-packs and butlers" (49/5).

## References

[^g]: *Conker's Bad Fur Day: The Official Nintendo Player's Guide*, section 6, "Uga Buga". Scan and text at <https://archive.org/details/conkersbadfurdaytheofficialnintendoplayersguidearchiveversion>.
[^rom]: Dialogue in the US build, cited as level/scene. Extract it with `python3 -m cbfd.text`; see [Text and dialogue](../../docs/text.md).
[^task]: Task records in the US build, with symbol names from the debug build. See [Text and dialogue](../../docs/text.md#names).

Categories: Game contents, Levels
