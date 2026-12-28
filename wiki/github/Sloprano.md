# Sloprano

**Sloprano** is a [chapter](Chapters.md) of Conker's Bad Fur Day set inside the dung mountain in [Windy](Windy.md). It is best known for its boss, the
[Great Mighty Poo](Great-Mighty-Poo.md), who sings opera while he fights.

## Story and gameplay

1. **Corn off the Cob.** A nervous dung beetle warns [Conker](Conker.md) that his friends have been dragged under (53/7).[^rom] A voice from the central pool calls for sweet corn (53/9).
   Conker stuns living kernels with the [frying pan](Frying-Pan.md) and drops them in, six in all.[^g]
2. **Sweet Melody.** The Great Mighty Poo rises to sing. While he does, one of three pads becomes active at a time. From it, Conker throws toilet rolls into the
   singer's mouth. After the sixth, a high note breaks the glass over a side room. Conker takes the cash there and pulls a giant toilet chain, which flushes the boss away.[^g]
3. **U-Bend Blues.** The drained pool leads to flooded pipes, where Conker swims between the blades of large fans. A rope then takes him up to a ring of revolving
   blades.[^g]
4. **The Bluff.** Two weasels guard a bridge and want a $1,000 toll. They are also looking for a squirrel. Conker pays, and convinces them that he is an elephant, since
   squirrels are "big and grey" (55/1). Beyond them lies [Uga Buga](Uga-Buga.md).

A player without $1,000 has to go back and find more money.[^g] The weasels have a separate scene for that case (55/2).

## In the ROM

| Level | Internal name | Contents | Named tasks[^task] |
| --- | --- | --- | --- |
| 53 | `W1_POO_BOSS` | Inside the mountain | Poo Sweetcorn Teeth; Poovarotti Sings; Poovarotti Flush |
| 55 | `W1_U_BEND` | Pipes, blades and bluff | WEASEL POO SCAM |

"Poovarotti" does not appear in any dialogue. In retail, the words of the song are stored in scenes 53/0, 53/1 and 53/2, one verse to a scene. No cutscene command shows them. Something else, such
as code timed to the music, may do so.[^text] The credits list the song as "Chucky Poo's Lament", written by Robin Beanland and performed by Chris Marlow.[^cred]

## Differences between builds

The ECTS build has far less dialogue in both levels. Level 53 has four scenes with text or speech, against nine in retail; level 55 has one against four. It has no scenes for the song's first and
third verses or for being short of the toll. In the debug build, the toll is "a thousand dollars" in words where retail has "$1000".

## References

[^g]: *Conker's Bad Fur Day: The Official Nintendo Player's Guide*, section 5, "Sloprano". Scan and text at <https://archive.org/details/conkersbadfurdaytheofficialnintendoplayersguidearchiveversion>.
[^rom]: Dialogue in the US build, cited as level/scene. Extract it with `python3 -m cbfd.text`; see [Text and dialogue](../../docs/text.md).
[^task]: Task records in the US build, with symbol names from the debug build. See [Text and dialogue](../../docs/text.md#names).
[^text]: [Text and dialogue](../../docs/text.md#text-with-no-known-use).
[^cred]: Credits text in the US build, language slot 0, file "credits".

Categories: Chapters
