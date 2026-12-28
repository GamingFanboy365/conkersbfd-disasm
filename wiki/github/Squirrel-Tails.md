# Squirrel Tails

**Squirrel tails** are the extra lives of Conker's Bad Fur Day.

## In the game

The tails hang from hooks around the kingdom. Each one gives [Conker](Conker.md) an extra life. When there are none left, the game has to be
reset and continued from the last save.[^g]

The rule is explained by [Gregg the Grim Reaper](Gregg-the-Grim-Reaper.md) the first time Conker dies (34/2). Squirrels, like cats, are awkward
cases for him. A squirrel that collects tails gets "an extra chance" for each one.[^text] The developers have described Gregg's scene as an attempt to give a
logical reason for a game character having several lives.[^wp]

The scene had to be guaranteed. Gregg appears again in [Spooky](Spooky.md), and at first nothing made sure that the player had met him by then. A tester
reached the chapter without dying once. In the finished game the death scene plays on arrival if it has not been seen.[^wp]

Some of the places the Player's Guide gives:[^g]

- a cove behind a breakable wall above the cheese pen in [Barn Boys](Barn-Boys.md). This tail is worth ten lives
- the entry to the pipes with fans in [Sloprano](Sloprano.md)

## Number of lives

A new game starts with three lives. The [cheat](Cheats.md) BOVRILBULLETHOLE raises the starting number. Cheat lists give it as 50.[^c1] The code
stores 51, probably because the life in use is counted too.[^code]

## In the ROM

- Object models 162 and 163 are a tail with a tag at the top.[^mod]
- Gregg's scene is speech 119 in level 34, `WFRONTEND_HELL`. It belongs to the task "First Death".[^text]
- The pause screen shows the tail with a number next to it. Footage of the game at E3 in May 2000 already shows this. See
  [E3 2000 build](E3-2000-Build.md).

## References

[^g]: *Conker's Bad Fur Day: The Official Nintendo Player's Guide* (Nintendo of America, 2001). Scan and text at <https://archive.org/details/conkersbadfurdaytheofficialnintendoplayersguidearchiveversion>.
[^text]: Dialogue, help, menu or task text in the US build, cited as level/scene. Extract it with `python3 -m cbfd.text`; see [Text and dialogue](../../docs/text.md).
[^wp]: Wikipedia, "Conker's Bad Fur Day", <https://en.wikipedia.org/wiki/Conker%27s_Bad_Fur_Day>, which cites developer commentary, interviews and contemporary press.
[^c1]: Cheat Happens, "Conker's Bad Fur Day" cheats, <https://www.cheathappens.com/3834-Nintendo_64-Conkers_Bad_Fur_Day_cheats>.
[^code]: Our reading of the disassembly. Addresses are for the US build unless noted.
[^mod]: Model numbers are from the US build and were matched by looking at the extracted models. See [Models](../../docs/models.md).

Categories: Items
