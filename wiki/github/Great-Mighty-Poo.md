# Great Mighty Poo

The **Great Mighty Poo** is the boss of [Sloprano](Sloprano.md), a mountain of dung that sings opera and throws pieces of itself at [Conker](Conker.md).

## In the game

A voice from a pool of dung demands sweet corn (53/9).[^rom] Conker supplies six living kernels, and the Great Mighty Poo rises with the corn for teeth and introduces himself in song (53/0). The verses explain that sweet corn is the only
thing that "makes it through my rear", and that he plans to do something unpleasant with Conker's head.

While he holds a note, Conker throws a toilet roll into his mouth from one of three pads. After the sixth roll he sings so high that a glass screen shatters. Behind it is a chain that flushes him away.[^g] His last words
are "i'm flushing ... oh, what a world" (53/6).

Hands of dung also reach out of the pool. A frightened [dung beetle](Dung-Beetles.md) blames him for the loss of two friends, Tezza and Bazza (53/7). The instruction booklet tells Tezza's story too, as a legend
about "the Beast of Poo Mountain".[^man]

## The song

Its title in the credits is "Chucky Poo's Lament", with music and words by Robin Beanland and singing by Chris Marlow.[^cred] Marlow had experience of opera.[^wp] He is one of the few male characters not voiced by Chris Seavor.

An earlier idea had the sweet corn as backing singers, with voices by Louise Ridgeway and Aisling Duddy.[^wp]

## In the ROM

| Model | Shows | Triangles | Levels |
| --- | --- | --- | --- |
| 146 | The Great Mighty Poo | 653 | 53 |
| 149 | Hand of dung | 122 | 53 |
| 147 | Sweet corn kernel | 100 | 53 |
| 37 | Ball of dung | 64 | 0, 6, 53, 55, 60 |

The tasks are "Poo Sweetcorn Teeth", "Poovarotti Sings" and "Poovarotti Flush". Debug symbols call him only `POO_BOSS`.[^task] The model is placed in all four builds. In the US ROM the words of the song sit in scenes 53/0 to
53/2.

## Differences between builds

The ECTS build has no scenes for the first and third verses. His other lines there have speech but no subtitles.

## References

[^rom]: Dialogue in the US build, cited as level/scene. Extract it with `python3 -m cbfd.text`; see [Text and dialogue](../../docs/text.md).
[^g]: *Conker's Bad Fur Day: The Official Nintendo Player's Guide*. Scan and text at <https://archive.org/details/conkersbadfurdaytheofficialnintendoplayersguidearchiveversion>.
[^man]: *Conker's Bad Fur Day* US instruction booklet, "Characters & Legends" and controls. Scan at <https://archive.org/details/Nintendo64Manuals_201812>.
[^cred]: Credits text in the US build. See [Text and dialogue](../../docs/text.md).
[^wp]: Wikipedia, "Conker's Bad Fur Day", <https://en.wikipedia.org/wiki/Conker%27s_Bad_Fur_Day>, citing the developers.
[^task]: Task records in the US build; symbol names from the debug build. See [Text and dialogue](../../docs/text.md#names).

Categories: Characters
