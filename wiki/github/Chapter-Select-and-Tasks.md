# Chapter Select and Tasks

The **chapter select** screen lets the player return to parts of the story, and the **task** system is what the game uses inside to keep track of them.

## Chapter select

The screen lists the parts of the game that have been finished in any saved game. Replaying one does not change the save.[^m] There are 71
entries in nine groups:[^text]

| Group | Entries | First and last |
| --- | --- | --- |
| [Hungover](Hungover.md) | 4 | Hungover, Gargoyle |
| [Windy](Windy.md) | 9 | Windy, Mr Barrel |
| [Bats Tower](Bats-Tower.md) | 10 | Bats Tower, Bullfish's Revenge |
| [Barn Boys](Barn-Boys.md) | 9 | Barn Boys, Slam Dunk |
| [Sloprano](Sloprano.md) | 5 | Sloprano, The Bluff |
| [Uga Buga](Uga-Buga.md) | 10 | Uga Buga, Buga the Knut |
| [Spooky](Spooky.md) | 5 | Spooky, Mr Barrel |
| [It's War](Its-War.md) | 14 | It's War, Peace at Last! |
| [Heist](Heist.md) | 5 | Heist, End Cutscene |

The first entry is always open. The cheat WELDERSBENCH opens all of them, and other [cheats](Cheats.md) open the first entry of one group.[^code] Each
entry has its own picture. The pictures are US textures 2998 to 3042 and there are fewer of them than entries.

## Saved games

There are three saved games, shown as three rooms of the Cock and Plucker.[^g] Each lists its level, starting point, cash, number of tasks
and time.[^text] The cartridge has little memory for saves. According to Wikipedia the game was split into long chapters so that three saves would fit in
four kilobytes.[^wp]

## Tasks

A task is one step of the story, one multiplayer game or one long cutscene. Programmer Shawn Pile wrote a language for them that let designers
change the game's structure in seconds instead of minutes.[^wp]

| Build | Task records |
| --- | --- |
| ECTS, August 2000 | 180 |
| Debug, October 2000 | 202 |
| US and EU retail | 204 |

Many records have internal names, which were never meant to be seen. They are blunter than the chapter titles:

- "The Queen's lost her Home (again)!"
- "Frankie Wants to Poke You!"
- "Cog Needs His Women"
- "Poovarotti Sings"
- "Execute Private Rodent?"
- "Ha Ha Ha Your Dead"

Tasks 183 to 190 are the [multiplayer](Multiplayer.md) games.

## Differences between builds

| ECTS or debug | Retail |
| --- | --- |
| Close The Blast Doors, Baby Dogfish Money Chase, Beach Escape, Lift Tunnel Escape, MP Haunted (ECTS) | Gone |
| Crazy Dogfish (dont select) (ECTS and debug) | Gone |
| Bugga the Cnut (ECTS task) | Bugga the Knut |

Some chapter titles changed too. "Buga the Cnut" became "Buga the Knut" and "Experimenting" became "Casualty Dept." The ECTS build has 70 titles. It has no
"End Cutscene".[^text]

## References

[^m]: *Conker's Bad Fur Day* instruction manual, US version. Scan at <https://archive.org/download/Nintendo64Manuals_201812/Conker%27s%20Bad%20Fur%20Day%20%28USA%29_text.pdf>.
[^text]: Dialogue, help, menu or task text in the US build, cited as level/scene. Extract it with `python3 -m cbfd.text`; see [Text and dialogue](../../docs/text.md).
[^code]: Our reading of the disassembly. Addresses are for the US build unless noted.
[^g]: *Conker's Bad Fur Day: The Official Nintendo Player's Guide* (Nintendo of America, 2001). Scan and text at <https://archive.org/details/conkersbadfurdaytheofficialnintendoplayersguidearchiveversion>.
[^wp]: Wikipedia, "Conker's Bad Fur Day", <https://en.wikipedia.org/wiki/Conker%27s_Bad_Fur_Day>, which cites developer commentary, interviews and contemporary press.

Categories: Mechanics
