# Buga the Knut

**Buga the Knut** is the giant leader of the [Ugas](Ugas.md) and the boss of the [Uga Buga](Uga-Buga.md) chapter. His name appears to play on that of King Cnut.

## In the game

He watches [Conker](Conker.md) in the arena with [Jugga](Jugga.md) at his side and sends in first a [raptor](Raptor.md), then armed cavemen (20/2 to 20/9).[^rom] With his men eaten, he boasts that nobody has "a bone as big
as mine". Jugga, who thinks the squirrel is cute, dares him to prove it, and he jumps down to fight (20/12).

Conker rides the raptor. Buga's jumps shake the ground, so the player must leap over the shock. When he raises his weapon to strike, the raptor bites him in the groin, and then from behind. This is repeated until he
loses his loincloth and his secret is out: "my very small willy" (20/21).[^g]

## Name

| Place | ECTS | Debug | Retail |
| --- | --- | --- | --- |
| Chapter list | Bugga the Cnut | Buga the Cnut | Buga the Knut |
| Task list | Bugga the Cnut | Bugga the Cnut | Bugga the Knut |

The debug symbol for the fight is `UGGA_BOSS`.[^task] The dialogue does not use his name.

## In the ROM

| Model | Shows | Triangles | Levels |
| --- | --- | --- | --- |
| 84 | Buga | 1350 | 15, 20 |
| 106 | His bone club | 132 | 20 |
| 89 | His loincloth | 74 | 20 |

With 1,350 triangles he is the second most detailed character. A copy of him is in the list for level 15, `W2_MISSILE_SILO`, a wartime level left out of the game.[^mod]

## Differences between builds

ECTS and debug have another model, 104: Buga without a head. The slot is empty in retail.[^proto] What it was for is not known.

## References

[^rom]: Dialogue in the US build, cited as level/scene. Extract it with `python3 -m cbfd.text`; see [Text and dialogue](../../docs/text.md).
[^g]: *Conker's Bad Fur Day: The Official Nintendo Player's Guide*. Scan and text at <https://archive.org/details/conkersbadfurdaytheofficialnintendoplayersguidearchiveversion>.
[^task]: Task records in the US build; symbol names from the debug build. See [Text and dialogue](../../docs/text.md#names).
[^mod]: Numbers and level placement are explained in [Character models](Character-Models.md).
[^proto]: [Unused and cut content](../../docs/unused-content.md) and [Models](../../docs/models.md#models-only-in-the-prototypes).

Categories: Characters
