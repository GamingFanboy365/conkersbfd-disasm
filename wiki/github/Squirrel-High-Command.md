# Squirrel High Command

The **Squirrel High Command** leads the army of grey squirrels that fights the [Tediz](Tediz.md) in Conker's Bad Fur Day. The name is used in print, not in the game's text: the instruction booklet calls the
[Tank](Tank.md) mode a "Squirrel High Command training ground".[^man]

## In the game

The war is announced in the opening call from the pub, where [Conker](Conker.md) has met "a couple of guys" about to "fight some war somewhere" (29/3).[^rom] A recruiting speech with the line "your country needs you
now, boys" plays in [Windy](Windy.md) (6/24), and Conker is in the army.

The campaign goes badly for them. Soldiers at the beach are cut down (4/3), and Conker is told that this is "the last assault" (4/1).

## Sergeant

A burly officer gives most of the orders. At the harbor he finds that the line of recruits is one squirrel long, forgets the time in the middle of his briefing, and gives up on it (19/5). At the end he looks over the ruins and
condemns generals in "big fancy houses" twenty miles behind the lines (19/16).

He also briefs players in multiplayer: War (45/1), Tank (36/1), Beach (43/1) and [Colors](Colors.md) (48/3). Before the beach landing he gets the phrase "home and dry" wrong and is corrected.

## In the ROM

| Model | Shows | Triangles | Levels |
| --- | --- | --- | --- |
| 88 | Soldier | 515 | 4, 6, 19, 28, 29, 36, 47, 48 |
| 128 | Soldier, simpler | 195 | 45, 48 |
| 135 | Sergeant | 502 | 4, 6, 19, 36, 43, 45, 48 |
| 176 | Sergeant, simpler | 490 | none |
| 168 | Squirrel flag | 28 | 48 |

The sergeant is in seven levels, always as a single character. "Sergeant" is our name for him: no text in the game gives his rank. Soldiers also drink in the pub, level 29, where ten are placed.[^mod]

## Differences between builds

The Colors briefing (48/3, 48/4) is not in ECTS, whose level 48 reuses the speeches for War. The new lines name the task: "steal their colors". ECTS also has two fewer soldiers on the beach in level 4.

## References

[^man]: *Conker's Bad Fur Day* US instruction booklet, "Characters & Legends" and controls. Scan at <https://archive.org/details/Nintendo64Manuals_201812>.
[^rom]: Dialogue in the US build, cited as level/scene. Extract it with `python3 -m cbfd.text`; see [Text and dialogue](../../docs/text.md).
[^mod]: Numbers and level placement are explained in [Character models](Character-Models.md).

Categories: Characters
