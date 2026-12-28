# Beach

**Beach**, or Beachhead in the game's menu, is a [multiplayer](Multiplayer.md) team game in which squirrel refugees run up a beach under fire
from the [Tediz](Tediz.md). It is based on the landing scene in [It's War](Its-War.md).

## Sides

| Side | Goal | Means |
| --- | --- | --- |
| Frenchies | Get from the pier to a truck in the caves under the Tediz base, which leaves for Paris | Speed, cover and one trap |
| Evil Tediz | Stop them | Turret gun, bazooka, sniper rifle |

The Frenchies are unarmed. Power Boost Pills lie on the beach and make them faster for a while. A single dynamite plunger blows up the Tediz bunker.[^m]
The Player's Guide puts it on a narrow ledge along the path to the right.[^g] Refugees of both sexes can be played.[^g]

The Tediz fire from the second floor of the bunker. The guide compares their weapons:[^g]

- the bazooka is accurate and powerful but slow to reload
- the turret gun is strong but not accurate

There is a time limit on the run, and the game can be played to a set score.[^g]

## Briefings

The Frenchies' introduction (43/1) promises them that "there'll be a truck waitin'", along with a chateau, wine and "that funny-shaped bread". The Tediz
are told to keep civilians from "their precious Paris" (43/2).[^text]

## In the ROM

- Level 43, `WMP_BEACH`. The task is "MP Beach".[^text]
- Speech files 353, 355 to 357 and 422 belong to the level's scenes.[^text]
- Its land is also the base of level 48, `WMP_BEACH_WAR`, where the sea is left out and more tunnels are added.[^mod] That level is used for
  [Colors](Colors.md).
- The menu text has a CIVILIAN option next to TURRET PLAYER.[^text]
- Both prototypes spell the name "Beach-Head".[^text] E3 footage from May 2000 shows a front-end entry called "Beach Assault", but it
  leads into the story chapter. See [E3 2000 build](E3-2000-Build.md).

In 2001 the game was used for competitions at American colleges, on a tour run with Playboy.[^wp]

## References

[^m]: *Conker's Bad Fur Day* instruction manual, US version. Scan at <https://archive.org/download/Nintendo64Manuals_201812/Conker%27s%20Bad%20Fur%20Day%20%28USA%29_text.pdf>.
[^g]: *Conker's Bad Fur Day: The Official Nintendo Player's Guide* (Nintendo of America, 2001). Scan and text at <https://archive.org/details/conkersbadfurdaytheofficialnintendoplayersguidearchiveversion>.
[^text]: Dialogue, help, menu or task text in the US build, cited as level/scene. Extract it with `python3 -m cbfd.text`; see [Text and dialogue](../../docs/text.md).
[^mod]: Model numbers are from the US build and were matched by looking at the extracted models. See [Models](../../docs/models.md).
[^wp]: Wikipedia, "Conker's Bad Fur Day", <https://en.wikipedia.org/wiki/Conker%27s_Bad_Fur_Day>, which cites developer commentary, interviews and contemporary press.

Categories: Multiplayer
