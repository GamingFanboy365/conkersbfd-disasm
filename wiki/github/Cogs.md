# Cogs

The **cogs** are living gear wheels in [Bats Tower](Bats-Tower.md). [Conker](Conker.md) needs them to pull in the chain that holds the [Bullfish](Bullfish.md).

## In the game

Three have run away from the machine and roll around the tower. Conker stuns each with the [frying pan](Frying-Pan.md), carries it to the bottom and puts it on an empty peg. When all five wheels are in place, he runs
clockwise on a platform in the floor to drive them.[^g]

The fugitives are female. Once loose again, they announce that they are "free at last to exact our revenge on this evil cog" (11/4)[^rom] and call for **Mr. Big Cog**, a large cog with a mustache who deals with the rude half
of [Carl and Quentin](Carl-and-Quentin.md). They leave for the Caribbean (11/6).

## In the ROM

| Model | Shows | Triangles | Levels |
| --- | --- | --- | --- |
| 15 | Runaway, red | 200 | 11, 24 |
| 70 | Runaway, blue | 200 | 11 |
| 76 | Runaway, green | 200 | 11 |
| 23 | Mr. Big Cog | 208 | 11 |
| 82 | Carl and Quentin | 258 | 11 |

The three runaways have the same number of triangles and bones and differ in color. The red one also attends Conker's coronation in level 24.

| Name in the task list | Debug symbol[^task] |
| --- | --- |
| Cog Needs His Women | `NASTY_AND_NICE_COGS` |
| (none) | `COGS_ORDER` |
| Pull The Dogfish In | `TURN_THE_COGS` |

The chapter list calls the area "Cogs' Revenge".

## References

[^g]: *Conker's Bad Fur Day: The Official Nintendo Player's Guide*. Scan and text at <https://archive.org/details/conkersbadfurdaytheofficialnintendoplayersguidearchiveversion>.
[^rom]: Dialogue in the US build, cited as level/scene. Extract it with `python3 -m cbfd.text`; see [Text and dialogue](../../docs/text.md).
[^task]: Task records in the US build; symbol names from the debug build. See [Text and dialogue](../../docs/text.md#names).

Categories: Characters
