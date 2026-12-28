# Goblings

**Goblings** are the green creatures that work as guards, servants and nuisances all over Conker's Bad Fur Day. The name is from the official Player's Guide, which divides them into Clangs, Monks and "Others".[^g] No text in the
game uses it.

## Kinds

| Kind | Where | What they do |
| --- | --- | --- |
| **Clangs** | [Windy](Windy.md), [Bats Tower](Bats-Tower.md), [Barn Boys](Barn-Boys.md) | Armored guards, often in or near water[^g] |
| **Large Clangs** | Level 23, below Bats Tower | Round metal hunters with one eye. The beam of a miner's helmet stuns them[^g] |
| **Monks** | Barn Boys, [Uga Buga](Uga-Buga.md), the pub | Hooded readers. They throw [Conker](Conker.md) into the air if disturbed, which can be useful[^g] |
| **Explosives carriers** | The harbor in [It's War](Its-War.md) | They follow Conker with a barrel of explosives strapped on. He leads them to a plane wreck and detonates them[^g] |
| **Flamethrower troops** | Level 30, in It's War | Soldiers in protective suits. The guide does not say that these are Goblings, but their blue limbs match the explosives carriers |

The explosives carriers are found on toilets. Each asks Conker for paper and then for a helping hand (19/3, 19/7).[^rom]

Clangs have a chapter area to themselves, "Clang's Lair", and a task, "Through The Clang's Domain".[^task]

## In the ROM

| Model | Shows | Triangles | Levels |
| --- | --- | --- | --- |
| 41 | Clang | 296 | 6, 7, 10, 11, 12, 18 |
| 158 | Large round Clang | 269 | 23 |
| 49 | Monk | 294 | 1, 2, 29, 67 |
| 52 | Explosives carrier | 371 | 3, 19 |
| 66 | Flamethrower soldier | 445 | 30 |

An explosives carrier is also in the list for level 3, `W2_MOLEHOLE`, which retail does not use. One of the debug symbols for the war tasks is `MOLEY_MINE_FIELD`, so these characters may once have been
moles.[^mod]

## Differences between builds

The ECTS build has model 42, a green creature with big ears and metal gloves and shoes. It looks like a Clang out of its armor. The slot is missing from later builds.[^proto] The flamethrower
soldier is also colored differently there.

## References

[^g]: *Conker's Bad Fur Day: The Official Nintendo Player's Guide*. Scan and text at <https://archive.org/details/conkersbadfurdaytheofficialnintendoplayersguidearchiveversion>.
[^rom]: Dialogue in the US build, cited as level/scene. Extract it with `python3 -m cbfd.text`; see [Text and dialogue](../../docs/text.md).
[^task]: Task records in the US build; symbol names from the debug build. See [Text and dialogue](../../docs/text.md#names).
[^mod]: Numbers and level placement are explained in [Character models](Character-Models.md).
[^proto]: [Unused and cut content](../../docs/unused-content.md) and [Models](../../docs/models.md#models-only-in-the-prototypes).

Categories: Characters
