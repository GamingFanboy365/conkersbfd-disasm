# Hoverboard

The **hoverboard** is a rocket-powered board ridden over lava in [Uga Buga](Uga-Buga.md) and in the multiplayer [Race](Race.md). The manual calls it
the Jet Board, and the Player's Guide the jetboard.[^m][^g] In dialogue it is just "Simon's board", after a rider who has fallen off and burned up (50/2).[^text]

## In the story

A gang of young cavemen steals Conker's [money](Money.md) and dares him to race for it. He takes the dead rider's board. The aim is to catch
the three riders and hit each one. After the second hit a gate opens a new path to the last. After the third the way out opens, up a ramp
and over a gap.[^g]

| Control | Action |
| --- | --- |
| Stick up | Accelerate |
| Stick down | Brake |
| Stick left or right | Steer |
| A | Jump. Holding it keeps the board up longer |
| B | Swing the [frying pan](Frying-Pan.md) |
| Z | Fire a missile or booster (multiplayer only) |

## In the ROM

| Item | Number |
| --- | --- |
| Story level | 50, `W1_VOLCANO_RACE` |
| Multiplayer level | 51, `WMP_VOLCANO_RACE` |
| Tasks | "Ugga Lava Race Start", "Ugga Lava Race" |
| Board | Object 93 in US: black with a skull on it |

The two levels use nearly the same track. The multiplayer version leaves out much of the scenery in the middle.[^mod]

## Differences between builds

The August 2000 [ECTS prototype](ECTS-Prototype.md) also has a purple board, character 98 in that build. No later build has a match for
it.[^un] An undated promotional video shows Conker riding a purple board over the lava. Whether it is the same model has not been confirmed.

## References

[^m]: *Conker's Bad Fur Day* instruction manual, US version. Scan at <https://archive.org/download/Nintendo64Manuals_201812/Conker%27s%20Bad%20Fur%20Day%20%28USA%29_text.pdf>.
[^g]: *Conker's Bad Fur Day: The Official Nintendo Player's Guide* (Nintendo of America, 2001). Scan and text at <https://archive.org/details/conkersbadfurdaytheofficialnintendoplayersguidearchiveversion>.
[^text]: Dialogue, help, menu or task text in the US build, cited as level/scene. Extract it with `python3 -m cbfd.text`; see [Text and dialogue](../../docs/text.md).
[^mod]: Model numbers are from the US build and were matched by looking at the extracted models. See [Models](../../docs/models.md).
[^un]: [Unused and cut content](../../docs/unused-content.md) in this repository.

Categories: Items, Mechanics
