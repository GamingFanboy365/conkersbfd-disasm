# Wasps

The **wasps** are a gang who steal the beehive of the [Queen Bee](Queen-Bee.md), twice, in [Windy](Windy.md). They talk like New York gangsters.

## In the game

[Conker](Conker.md) finds the hive in their nest and runs back with it. "Some wise guy's trying to steal our nice new hive," says one (6/7),[^rom] and three of them give chase. When the hive is back in place, machine guns come out of it, and
Conker shoots them down: "eat lead, muther buzzer!" (6/8).

The second theft leads into the nest itself, level 39. The same three complain that "it's the same little bastard" (39/1). Conker carries the hive in stages and climbs into it to fight off waves of wasps. The guide compares its
weapon to an antiaircraft gun.[^g] He taunts them with "chew on this, buzz suckers!" (6/29).

Three ordinary wasps also fly around the farmyard in [Barn Boys](Barn-Boys.md), level 12. They may be the [Sunflower](Sunflower.md)'s "tickly bees", which use a model of this type.

## Development

The voices were influenced by the prank calls of the Jerky Boys.[^wp] Tim Stamper had the idea of the stolen hive. See [Windy](Windy.md#development).

## In the ROM

| Model | Shows | Triangles | Levels |
| --- | --- | --- | --- |
| 5 | Ordinary wasp | 250 | 6, 12, 39 |
| 173 | First of the trio | 278 | 6, 39 |
| 174 | Second of the trio | 250 | 6, 39 |
| 175 | Third of the trio | 250 | 6, 39 |
| 120 | Green grub | 241 | 6 |

The trio have a model each, and the first is probably the boss of the three. Nineteen ordinary wasps are placed in the nest.[^mod] The grub is in level 6 and is likely the target of a task whose debug symbol is
`WASP_GRUB_SHOOTING`.[^task]

## Differences between builds

The dialogue of both chases is in all builds with small changes in spelling.

## References

[^rom]: Dialogue in the US build, cited as level/scene. Extract it with `python3 -m cbfd.text`; see [Text and dialogue](../../docs/text.md).
[^g]: *Conker's Bad Fur Day: The Official Nintendo Player's Guide*. Scan and text at <https://archive.org/details/conkersbadfurdaytheofficialnintendoplayersguidearchiveversion>.
[^wp]: Wikipedia, "Conker's Bad Fur Day", <https://en.wikipedia.org/wiki/Conker%27s_Bad_Fur_Day>, citing the developers.
[^mod]: Numbers and level placement are explained in [Character models](Character-Models.md).
[^task]: Task records in the US build; symbol names from the debug build. See [Text and dialogue](../../docs/text.md#names).

Categories: Characters
