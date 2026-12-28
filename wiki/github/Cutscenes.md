# Cutscenes

**Cutscenes** tell most of the story of Conker's Bad Fur Day. They are played live by the game engine, with recorded speech and subtitles in speech bubbles. A scene can be skipped
once it has been watched.[^man]

## Making them

Programmer Chris Marlow wrote an editor that combined animation, sound, effects and cameras. It could not preview part of a scene, so each small fix meant watching the whole scene again.
Only the introduction was scripted in advance. The developers put the total length at about two hours.[^wp] Two of them, Robin Beanland and Chris Seavor, are credited with the "Cutscene Screenplay".[^cred]

## In the ROM

Scenes are stored by [level](Levels.md) and scene number, written here as 24/14. Each one holds actors, motion tracks, command tracks and texts. Commands are timed in sixtieths of a second. The
format is described in [Text and dialogue](../../docs/text.md#cutscenes).

| | US, EU | Debug | ECTS |
| --- | --- | --- | --- |
| Scenes | 483 | 475 | 398 |
| Scenes with text or speech | 319 | 317 | 250 |
| Texts | 887 | 888 | 420 |
| Length of scenes with text or speech | 162 minutes | 162 minutes | 128 minutes |

The lengths are sums of the stored scene times. They count alternative versions of the same moment, so they come to more than a player will see.

The longest scenes in the US build are:

| Scene | Minutes | Content |
| --- | --- | --- |
| 24/14 | 2:10 | [Professor Von Kriplespac](Professor-Von-Kriplespac.md) explains why the table needs a red squirrel |
| 24/1 | 2:03 | Throne room, one speech file and no subtitles; probably the opening scene, in which Conker starts his story[^wq] |
| 34/2 | 2:01 | [Conker](Conker.md) meets [Gregg](Gregg-the-Grim-Reaper.md) after his first death |
| 24/19 | 1:59 | Closing speech; see [Ending](Ending.md) |
| 55/1 | 1:55 | The weasels' toll; see [Sloprano](Sloprano.md) |

## The Panther King's table

Between Conker's adventures, scenes in the throne room (level 24) follow the [Panther King](Panther-King.md). His milk falls off a table with a missing leg. The Professor finds the "gap" and advises filling it with a red squirrel
(24/14), and [weasels](Weasels.md) are sent out to catch one. When Conker dies, they report that he is "a bit messy" (24/3), "frazzled" (24/6) or "soggy" (24/7), presumably according to how it happened.

## Repeated scenes

Collecting cash plays one of several short scenes in which the money speaks. The ECTS build uses one pair of lines for all of them, "so, you want some green stuff ?" and "cash prizes". Retail adds more, such as
"laughing all the way to the bank" (6/10) and "jet-packs and butlers" (49/5).

## Differences between builds

- 95 of the 420 ECTS texts, and 96 of the 888 in debug, are not in retail in the same words. Many changes are to spelling and punctuation.
- In ECTS, 87 scenes have recorded speech but no subtitles, against 24 in retail. Most of Spooky and the later throne room scenes are among them.
- ECTS has no spoken or subtitled scenes in the bank lobby, the vault or the final arena.
- Scenes 45/6 and 48/2, in the [War](War.md) and [Colors](Colors.md) levels, are only in ECTS and debug. In both, a voice calls "next !" twice and then complains of "useless" rubbish. Their speech file (207) is empty in retail.
- Retail replaced the talk before the hospital fight with Tediz chatting about the game itself (47/1). See [It's War](Its-War.md).
- US and EU dialogue is identical.

## References

[^man]: US instruction booklet, control list. Scan and text at <https://archive.org/details/Nintendo64Manuals_201812>.
[^wp]: Wikipedia, "Conker's Bad Fur Day", <https://en.wikipedia.org/wiki/Conker%27s_Bad_Fur_Day>, section on writing and cutscenes, citing the developers.
[^wq]: Wikiquote, "Conker's Bad Fur Day", <https://en.wikiquote.org/wiki/Conker%27s_Bad_Fur_Day>.
[^cred]: Credits text in the US build, language slot 0, file "credits".

Categories: Game contents, Audio and text
