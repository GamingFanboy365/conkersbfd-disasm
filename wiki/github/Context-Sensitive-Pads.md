# Context-Sensitive Pads

**Context-sensitive pads** are floor pads marked with a letter B that give [Conker](Conker.md) whatever he needs at that moment. The manual
calls them Context Zones, or B Button Pads.[^m]

## How they work

When Conker stands on a pad, a light bulb appears over his head with a "ting!" sound. Pressing B then does something that depends on the
place.[^m] The bulb can also appear without a pad, for example in mid-air above the water tank in [Barn Boys](Barn-Boys.md), where B turns
Conker into an anvil.[^g]

| Place | What B does |
| --- | --- |
| [Hungover](Hungover.md) | Produces a tablet that cures Conker's hangover[^g] |
| [Windy](Windy.md), Poo Cabin | Takes out a [slingshot](Slingshot.md)[^g] |
| [Barn Boys](Barn-Boys.md), flooded cellar | Takes out [throwing knives](Throwing-Knives.md)[^g] |
| [Bats Tower](Bats-Tower.md), under water | Lights a battery-powered helmet lamp[^g] |
| [Sloprano](Sloprano.md) | Gives a roll of toilet paper to throw. One of three pads works at a time[^g] |
| [Uga Buga](Uga-Buga.md), arena | Hypnotizes the [raptor](Raptor.md)[^g] |
| [It's War](Its-War.md) | Gives a bazooka[^g] |

The idea lets the game change what Conker can do without a list of permanent power-ups.

## The tutorial

[Birdy](Birdy.md) the scarecrow explains the pads at the start of the game (41/2 to 41/5). He is drunk, and his explanation of the name is that
"it's sensitive to context!" After trying one, Conker decides that the pads "give me just what I need, at that moment in time" (41/7).[^text]

In Windy, Birdy also sells a manual. Its price is argued over in the dialogue as ten dollars. The Player's Guide says the money comes back to
Conker by itself afterward.[^g] From then on an instruction book appears the first time a more complex pad is used. The start of it can be called up
again later, and B skips it.[^text]

## In the ROM

- The first-use help pages are stored per level. There are six in English: levels 2 (catapult), 3 (urination), 43 (high jump and hover),
  44 (frying pan), 66 (swimming) and 67 (the book itself).[^text]
- Help text has five language slots. The four that are not English hold unfinished placeholders, such as "The SPANISH Catapult".[^text]
- Speech files 166 to 174, 225 to 230 and 438 to 441 read the pages aloud.[^text]
- Object model 166 is the light bulb. Prop 99 is a glass of water with a tablet in it, and object 134 is an anvil.[^mod]

The model of the pad itself has not been identified. It may be part of each level's own geometry.

## References

[^m]: *Conker's Bad Fur Day* instruction manual, US version. Scan at <https://archive.org/download/Nintendo64Manuals_201812/Conker%27s%20Bad%20Fur%20Day%20%28USA%29_text.pdf>.
[^g]: *Conker's Bad Fur Day: The Official Nintendo Player's Guide* (Nintendo of America, 2001). Scan and text at <https://archive.org/details/conkersbadfurdaytheofficialnintendoplayersguidearchiveversion>.
[^text]: Dialogue, help, menu or task text in the US build, cited as level/scene. Extract it with `python3 -m cbfd.text`; see [Text and dialogue](../../docs/text.md).
[^mod]: Model numbers are from the US build and were matched by looking at the extracted models. See [Models](../../docs/models.md).

Categories: Mechanics
