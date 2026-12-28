# Windy

**Windy** is the second [chapter](Chapters.md) of Conker's Bad Fur Day and the hub of its world. It is a green valley with a windmill on a
hill, a farm, a river and a mountain of dung. Most other chapters are entered from here.[^g]

## Story and gameplay

The chapter is played in several visits.

| Area name | What happens |
| --- | --- |
| Mrs Bee | The [Queen Bee](Queen-Bee.md) has lost her hive to the [wasps](Wasps.md). Conker carries it back along the path while they chase him, and is paid $100[^g] |
| Poo Cabin | Birdy sells Conker a manual for the [slingshot](Slingshot.md), which he uses on [dung beetles](Dung-Beetles.md) blocking the route. A beetle in the cabin wants cows made to "crap" so that he can roll balls of it (44/1) |
| Pruned | In the cow pasture above the cabin, Conker opens a barrel of prune juice into a trough[^g] |
| Yee Haa! | He tricks a bull into breaking open the cow pens, then rides it. Each of three cows drinks, empties itself and is charged by the bull[^g] |
| Sewage Sucks | "Confidence pills" (44/3) let Conker swim underwater. He dives through the flooded cabin[^g] |
| Great Balls of Poo | He pushes balls of dung out of the cabin. They crush a guard in the pond, blow up a large beetle and open the way into the dung mountain and [Sloprano](Sloprano.md)[^g] |
| Wasps' Revenge | The hive is stolen again. The Queen Bee's fee is argued up to $400 (6/28). Conker enters the nest and shoots the wasps with the gun inside the hive[^g] |
| Mr Barrel | At the windmill, a talking barrel charges $2,110 (6/36) for a ride downhill. It smashes the barrier in the stream that leads to [Spooky](Spooky.md)[^g] |

The matching of area names to events is ours, from the names, their order and the Player's Guide.

By [Heist](Heist.md) the windmill has been destroyed. Conker remarks that he was sure it was going to be "the final level" (59/1).

## Development

Tim Stamper of Rare came up with the stolen beehive. Project lead Chris Seavor thought it lacked a payoff and added the hive's guns. According to
interviews cited by Wikipedia, this set the pattern for later missions: a setup, the task, then an extreme punchline.[^wp] The bull ride was once
planned to be larger, with Conker flying on an inflated cow and dropping bricks.[^wp]

## In the ROM

| Level | Internal name | Contents |
| --- | --- | --- |
| 0 | `W1_BULL_PADDOCK` | Cow pasture |
| 6 | `THE_WINDMILL` | The hub |
| 39 | `W1_BEE_CAVERN` | Inside the wasps' nest |
| 44 | `W1_POO_CABIN` | Poo Cabin |
| 59 | `W1_WINDMILL_EXPLODED` | The hub with the windmill in ruins |

Level 6 has 28 scenes with text or speech, the most of any level.[^rom]

Scene 6/1 also holds one line in French and a list of accented letters that no command shows. It looks like a font test. The prototypes have it in 6/31 as well.

## Differences between builds

In the ECTS build, the Queen Bee's second plea (6/28) reuses the lines from the first. The haggling over the price was written later: it is in debug and
retail. ECTS also has no dialogue for being short of money at the barrel (6/36) or for arriving too early at Poo Cabin (6/38). Scene 6/39, in which
Conker looks at a signpost, is only in retail.

## References

[^g]: *Conker's Bad Fur Day: The Official Nintendo Player's Guide*, section 2, "Windy". Scan and text at <https://archive.org/details/conkersbadfurdaytheofficialnintendoplayersguidearchiveversion>.
[^rom]: Dialogue in the US build, cited as level/scene. Extract it with `python3 -m cbfd.text`; see [Text and dialogue](../../docs/text.md).
[^wp]: Wikipedia, "Conker's Bad Fur Day", <https://en.wikipedia.org/wiki/Conker%27s_Bad_Fur_Day>, sections on development and cut content, citing the developers.

Categories: Chapters
