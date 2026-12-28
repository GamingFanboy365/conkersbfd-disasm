# Birdy

**Birdy** is a drunken scarecrow who teaches [Conker](Conker.md) about [context sensitive pads](Context-Sensitive-Pads.md) at the start of Conker's Bad Fur Day.

## In the game

In [Hungover](Hungover.md) the hung-over Conker asks him the way home. Birdy gives his name, Conker hears it as "Beardy", and Birdy replies that he scares birdies (41/2).[^rom] He shows Conker a pad marked B. Pressing
the button gives each of them what he needs: a drink for the scarecrow (41/6) and something for the headache for Conker (41/7). Birdy defines context sensitive as "sensitive to context" (41/4) and goes to
bed.

He is in [Windy](Windy.md) too, next to a pad for the [slingshot](Slingshot.md). It will not work without a manual, which he offers for "ten dollars" and a promise of long love (6/21). Once Birdy has turned away, the
money hops back to Conker (6/22).[^g]

## Background

The instruction booklet calls him "a wealth of knowledge" who is "usually drunk", and also makes the Beardy joke.[^man] The official guide presents itself as a "Birdy brand" manual and gives him a mock biography.[^g] He was based on
a bearded member of staff at Rare.[^wp]

## In the ROM

| Model | Shows | Triangles | Levels |
| --- | --- | --- | --- |
| 139 | Birdy | 416 | 6, 29, 41 |

Tasks in the debug build carry the names `TRAINING_DRUNKEN_SCARECROW`, `TRAINING_BEARDY_HELIUM` and `TRAINING_BEARDY_EXTRA_DRINK`.[^task] "Helium" matches scenes 41/5 and 41/14, in which someone praises the
"really nice helium". Model 139 is also placed in level 29, the pub and front end.[^mod]

## References

[^rom]: Dialogue in the US build, cited as level/scene. Extract it with `python3 -m cbfd.text`; see [Text and dialogue](../../docs/text.md).
[^g]: *Conker's Bad Fur Day: The Official Nintendo Player's Guide*. Scan and text at <https://archive.org/details/conkersbadfurdaytheofficialnintendoplayersguidearchiveversion>.
[^man]: *Conker's Bad Fur Day* US instruction booklet, "Characters & Legends" and controls. Scan at <https://archive.org/details/Nintendo64Manuals_201812>.
[^wp]: Wikipedia, "Conker's Bad Fur Day", <https://en.wikipedia.org/wiki/Conker%27s_Bad_Fur_Day>, citing the developers.
[^task]: Task records in the US build; symbol names from the debug build. See [Text and dialogue](../../docs/text.md#names).
[^mod]: Numbers and level placement are explained in [Character models](Character-Models.md).

Categories: Characters
