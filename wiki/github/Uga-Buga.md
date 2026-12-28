# Uga Buga

**Uga Buga** is the sixth [chapter](Chapters.md) of Conker's Bad Fur Day. It takes place in and around a volcano that is home to cavemen, dinosaurs and living rocks. It is reached from
the bluff at the end of [Sloprano](Sloprano.md).

## Story and gameplay

1. **The temple.** [Conker](Conker.md) climbs a temple patrolled by [raptors](Raptor.md) and turns into an anvil on top of a stone cat's head to open the way on.[^g]
2. **The rocks.** Drunken [rock creatures](Rock-Creatures.md) line a cavern. Conker rolls a boulder from the door of the [Rock Solid](Rock-Solid.md) club through a tunnel to clear a path.[^g]
3. **The sacrifice.** He hatches a dinosaur egg by sitting on it. The hatchling follows him, eating cavemen, to an altar, where he crushes it under a stone weight.[^g]
4. **Phlegm.** Pepper dropped up the nose of a stone dragon makes it sneeze and clears its tongue. Past the swinging uvulas in its throat, Conker finds a
   headdress that makes the cavemen follow him.[^g]
5. **Rock Solid.** With their help he smashes the bouncers and enters the club, where he frees [Berri](Berri.md) from a cage. She does not recognize him in his headdress (49/4).
6. **The bomb.** [Don Weaso](Don-Weaso.md) hands Conker a bomb and orders him to drop it on the cavemen, whom he calls "several little problems" (56/4).[^rom] It must not
   be dropped or knocked on the way. The blast floods the chamber with lava.[^g]
7. **The race.** Young cavemen steal Conker's money. He chases them over lava on a jetboard, a kind of [hoverboard](Hoverboard.md), and must hit all three.[^g]
8. **The arena.** In a coliseum, Conker hypnotizes a dinosaur, rides it and feeds it the armed cavemen. He then beats their huge leader, [Buga the Knut](Buga-the-Knut.md), by biting him.[^g]
9. **Jugga.** The cavewoman [Jugga](Jugga.md) tells him that they "won't work" (20/26). He finds cash back on the bluff.

## In the ROM

| Level | Internal name | Contents |
| --- | --- | --- |
| 25 | `W1_VOLCANO_INSIDE` | Temple in the volcano |
| 2 | `W1_BRONTO_CAVERN` | Rock cavern and dragon's head |
| 67, 68 | `W1_RAPTOR_NEST`, `W1_RAPTOR_NEST_FLOODED` | Egg chamber, before and after the lava rises |
| 66 | `W1_BRONTO_THROAT` | Dragon's throat |
| 49 | `W1_ROCK_SOLID` | The club |
| 56 | `W5_BLADE_BOARDROOM` | Don Weaso's boardroom |
| 50 | `W1_VOLCANO_RACE` | Lava race |
| 20 | `W1_DINO_ARENA` | Coliseum |

The names say "Bronto" where the Player's Guide says "dragon". The boardroom has the `W5_` prefix used for the [Heist](Heist.md) levels. The race and temple have multiplayer
counterparts, levels 51 and 63: see [Race](Race.md) and [Raptor](Raptor-Multiplayer.md).

## Differences between builds

| Item | ECTS | Debug | Retail |
| --- | --- | --- | --- |
| Chapter name | Ugga Bugga | Uga Buga | Uga Buga |
| Boss's name in the chapter list | Bugga the Cnut | Buga the Cnut | Buga the Knut |

Task names keep the older "Ugga" spelling in every build, as in "Ugga Lava Race". The ECTS build also has none of the dialogue in scenes 67/3 and 67/4.

## References

[^g]: *Conker's Bad Fur Day: The Official Nintendo Player's Guide*, section 6, "Uga Buga". Scan and text at <https://archive.org/details/conkersbadfurdaytheofficialnintendoplayersguidearchiveversion>.
[^rom]: Dialogue in the US build, cited as level/scene. Extract it with `python3 -m cbfd.text`; see [Text and dialogue](../../docs/text.md).

Categories: Chapters
