# Hungover

**Hungover** is the first [chapter](Chapters.md) of Conker's Bad Fur Day. It is a short tutorial in which [Conker](Conker.md), sick
from a night at the pub, learns the basic controls on his way out of an unfamiliar valley.

## Story and gameplay

1. **Scaredy Birdy.** Conker meets [Birdy](Birdy.md), a drunken scarecrow, in a fenced vegetable patch. Birdy explains
   [context-sensitive pads](Context-Sensitive-Pads.md), and the first one gives Conker a remedy for his hangover.[^rom][^g] Conker hears the
   name as "Beardy" (41/2). A second pad serves a drink to Birdy, who goes off to bed.
2. **Pan Handled.** Past the river, Conker climbs the cliffs with high jumps and his spinning tail. A hanging switch opens the Key Grotto. Inside, he
   stuns a living key with the [frying pan](Frying-Pan.md) and uses it to unlock the way out.[^g]
3. **Gargoyle.** A talking gargoyle blocks a bridge. It complains about two hundred years of sitting on "gothic architecture" (41/12). Blows
   from the frying pan amuse it so much that it loses its balance and falls. A boulder then lands in the path, and a pad with a dynamite plunger clears it.[^g]

The way out leads to [Windy](Windy.md). Cash by the waterfall is out of reach at first and has to be collected on a
later visit.[^g] The debug build names that goal `TRAINING_WATERFALL_CASH`.[^task]

The area is seen again at night in [Spooky](Spooky.md), whose route starts and ends beside it.

## In the ROM

| Level | Internal name | Contents |
| --- | --- | --- |
| 41 | `W1_TRAINING` | The valley and cliffs |
| 46 | `W1_TRAINING_CAVE` | A small cave with a wooden door, probably the Key Grotto |

The prefix `W1_` is shared with the levels of Windy, Bats Tower, Barn Boys, Sloprano and Uga Buga. Named tasks are "Training - Scarecrow", "Training - Jumping",
"Training - Frying Pan", "Training - The Baddie" and "Training - Waterfall Cash".[^task] Debug symbols still call the scarecrow "Beardy"
(`TRAINING_BEARDY_HELIUM`).

Level 41 has 14 scenes with text or speech. Two short exchanges, 41/5 and 41/6, are repeated almost word for word as 41/14 and 41/15.

## Differences between builds

Both prototypes spell Birdy's name "birdie" in one line (41/2). His explanation of the pads (41/3) was also reworded for retail.

## References

[^rom]: Dialogue in the US build, cited as level/scene. Extract it with `python3 -m cbfd.text`; see [Text and dialogue](../../docs/text.md).
[^g]: *Conker's Bad Fur Day: The Official Nintendo Player's Guide*, section 1, "Hungover". Scan and text at <https://archive.org/details/conkersbadfurdaytheofficialnintendoplayersguidearchiveversion>.
[^task]: Task records in the US build, with symbol names from the debug build. See [Text and dialogue](../../docs/text.md#names).

Categories: Chapters
