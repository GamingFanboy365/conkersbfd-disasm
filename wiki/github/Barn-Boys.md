# Barn Boys

**Barn Boys** is a [chapter](Chapters.md) of Conker's Bad Fur Day set in and around a farm whose tools, crates and hay are alive. It is fourth in
the game's own chapter list and third in the official Player's Guide.[^g]

## Story and gameplay

1. **The mouse.** A crate named Jack wants the crate stacked on top of him gone, and may help if [Conker](Conker.md) deals with a mouse (12/3). His
   friend Burt opens the gate to a pen of cheese when he hears Jack's name (12/4). Fed three pieces, the mouse, Marvin, explodes.[^g][^wp] The top crate drops, which gives
   a way up to the roof, where a large button opens the barn door.[^g]
2. **The pitchfork.** Inside, a paint pot and a brush goad [Franky](Franky.md) the pitchfork into attacking. Conker leads him into the walking haystacks
   to destroy them.[^g] Mocked for failing, Franky tries to hang himself, only to find that he has no neck (1/4, 1/5).
3. **The sunflower.** A lever frees the [King Bee](King-Bee.md), who wants to pollinate a shy [sunflower](Sunflower.md). Conker brings groups of
   tickling bees to her until she gives in. He can then bounce on her to reach the upper barn.[^g]
4. **The Haybot.** Conker drives off bats with a blowtorch and cuts Franky down with [throwing knives](Throwing-Knives.md). Riding Franky, he burns the
   hay from a haystack that proves to be a robot. The floor breaks, and the fight goes on below. Conker lures its missiles into water pipes, then
   presses the button on its back, three times in all.[^g]
5. **Escape.** Franky is snapped in two and patched up (16/10, 16/13). The cellar floods, and Conker must cut live wires before he swims out.[^g]
6. **The dive.** From a platform high above the barn he jumps into a water tank and turns into an anvil on the way down.[^g]

For the farm's residents, see [Barn Boys characters](Barn-Boys-Characters.md).

## Area names

The game lists Marvin, Mad Pitchfork, Sunny Days, Barry + Co, Buff You, Haybot Wars, Frying Tonight and Slam Dunk. "Buff you" is also a line shouted inside the barn
(1/9), and Barry is one of the bats (1/13).[^rom] "Frying Tonight" probably refers to the live wires and "Slam Dunk" to the high dive.

## Development

Seavor decided to fill the game with film parodies after adding a *Terminator* reference to the barn. Burt, who does nothing but open one gate, was a
joke about characters in other games who exist only to be spoken to. Four more residents of the cheese pen were cut, including "Ninja
Cheese".[^wp]

## In the ROM

| Level | Internal name | Contents | Named tasks[^task] |
| --- | --- | --- | --- |
| 12 | `W1_BARN_OUTSIDE` | Farmyard and roof | Feed Marvin; Meet King Bee; Sunflower Babe; Sunflower Babe Bounceable; Leap Of Faith |
| 1 | `W1_BARN_INSIDE` | Barn | Frankie Wants to Poke You!; Burn The Bats; Free Frankie ? ! !; Giant Haystack; Barn Flipper Cash |
| 16 | `W1_BARN_ARENA` | Cellar | Terminator Haystack; Barn Arena Escape |

Subtitles write "Franky", but the task names have "Frankie". One subtitle in the ECTS build (16/10) uses that spelling too.

## Differences between builds

The level names, tasks and most dialogue match in all four builds. Scenes 12/21 to 12/23, two cash pickups and a second version of the King Bee's introduction, are not in ECTS.

## References

[^g]: *Conker's Bad Fur Day: The Official Nintendo Player's Guide*, section 3, "Barn Boys". Scan and text at <https://archive.org/details/conkersbadfurdaytheofficialnintendoplayersguidearchiveversion>.
[^rom]: Dialogue in the US build, cited as level/scene. Extract it with `python3 -m cbfd.text`; see [Text and dialogue](../../docs/text.md).
[^wp]: Wikipedia, "Conker's Bad Fur Day", <https://en.wikipedia.org/wiki/Conker%27s_Bad_Fur_Day>, sections on development and cut content, citing the developers.
[^task]: Task records in the US build, with symbol names from the debug build. See [Text and dialogue](../../docs/text.md#names).

Categories: Chapters
