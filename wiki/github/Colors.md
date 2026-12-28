# Colors

**Colors** is one of the two versions of the [multiplayer](Multiplayer.md) game [War](War.md). It is a capture-the-flag match between the
[Squirrel High Command](Squirrel-High-Command.md) and the [Tediz](Tediz.md).

## Rules

Each side has a flag on a ledge outside its base. The other side has to take it and carry it to the holder in its own base.[^m][^g] The Squirrels' flag is
green and the Tediz' is red.[^g]

Pressing B plants the flag so that the carrier can use a weapon. Walking up to it picks it up again.[^g]

The game can be played to a set score.[^g]

## The arena

| Place | Notes from the Player's Guide |
| --- | --- |
| Overpass | The quick way to the enemy base. Easy for snipers to cover. A chainsaw lies on it |
| Ramps | Lead up into each base, past a machine gun turret |
| Watchtowers | Good for sniping |
| Trench | A trap with little room to escape |

## Briefing

The squirrel officer explains that "supreme victory" depends on demoralizing the enemy by stealing "their colors" (48/3). The Tediz version is much shorter:
take the flag, bring it back and shoot squirrels "on sight" (48/4).[^text] The manual presents the plan as a gentler follow-up to the chemical
weapons of Total War.[^m]

## In the ROM

- Level 48, `WMP_BEACH_WAR`. The task is "MP Beach War".[^text] The land is a version of the [Beach](Beach.md) level with more buildings.[^mod]
- Prop 89 is a green and white striped flag with an S. Prop 90 is a red banner with a T-shaped emblem.[^mod]
- Speech files are 208, 419 and 421.[^text]
- The front-end text also has the name "Capture Flag".[^text]

In the August 2000 build this level and the Total War level had a sky made of a cloud picture. By October both had stopped using it.[^un]

## References

[^m]: *Conker's Bad Fur Day* instruction manual, US version. Scan at <https://archive.org/download/Nintendo64Manuals_201812/Conker%27s%20Bad%20Fur%20Day%20%28USA%29_text.pdf>.
[^g]: *Conker's Bad Fur Day: The Official Nintendo Player's Guide* (Nintendo of America, 2001). Scan and text at <https://archive.org/details/conkersbadfurdaytheofficialnintendoplayersguidearchiveversion>.
[^text]: Dialogue, help, menu or task text in the US build, cited as level/scene. Extract it with `python3 -m cbfd.text`; see [Text and dialogue](../../docs/text.md).
[^mod]: Model numbers are from the US build and were matched by looking at the extracted models. See [Models](../../docs/models.md).
[^un]: [Unused and cut content](../../docs/unused-content.md) in this repository.

Categories: Multiplayer
