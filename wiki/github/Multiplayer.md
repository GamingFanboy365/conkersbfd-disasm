# Multiplayer

**Multiplayer** in Conker's Bad Fur Day is a set of seven games for up to four human players, with computer players to fill the gaps. The door is
behind the bartender in the Cock and Plucker. Inside are seven wine barrels, one for each game.[^m]

## The games

| Game | Sides | Goal |
| --- | --- | --- |
| [Beach](Beach.md) | Frenchies against Tediz | Get up the beach, or stop those who try |
| [Raptor](Raptor-Multiplayer.md) | Ugas against raptors | Steal eggs, or eat the thieves |
| [War](War.md) | Squirrels against Tediz | Total War: gas the enemy. [Colors](Colors.md): take their flag |
| [Heist](Heist-Multiplayer.md) | Every weasel for himself | Bring the bag of money home |
| [Tank](Tank.md) | Solo | Bring the chemical canister home |
| [Race](Race.md) | Solo | Finish first on a [hoverboard](Hoverboard.md) |
| [Death Match](Deathmatch.md) | Solo | Get the most kills |

The first three are team games. One player can also play any of them against the computer.[^m][^g]

## Options

| Option | Effect | Games |
| --- | --- | --- |
| AI | Skill of computer players: Inbred, Crap, Normal, Bastard or Einstein | All with robots |
| Radar | On or off | Most |
| Stopwatch | Time limit, 3 to 10 minutes. Unlimited if lives are set | Most |
| Lives | Infinite if a time limit is set | Most |
| Score | Points needed to win | Beach, Raptor, Colors |
| Kills | Kills needed to win | Tank, Death Match |
| Money bag | Bags needed to win | Heist |
| Laps | Length of the race | Race |
| Turret | A second player works the gun | Tank |

Computer players appear as purple pawns on the team screen. When scales are shown, the C buttons change the balance between the two
sides.[^m] The pause screen gives each player's rank, accuracy, kills, head shots and deaths.[^m]

The manual says that Kills is for Death Match only. The Player's Guide lists it for Tank as well.

Several [cheats](Cheats.md) add playable characters, such as Gregg, zombies, cavemen and Conker himself.

## In the ROM

| Level | Internal name | Used for |
| --- | --- | --- |
| 26 | `WMP_HEIST` | Heist |
| 36 | `WMP_TANK` | Tank |
| 43 | `WMP_BEACH` | Beach |
| 45 | `WMP_MAIN_WAR` | Total War |
| 48 | `WMP_BEACH_WAR` | Colors |
| 51 | `WMP_VOLCANO_RACE` | Race |
| 52 | `WMP_TUNNELS` | The Bunker, Death Match |
| 63 | `WMP_RAPTOR` | Raptor |

The tasks for them are numbers 183 to 190, "MP Heist" to "MP Raptor".[^text] The prototypes supply the internal names.

The menu text also holds other names, some of them perhaps older: "Cash Game", "Assault", "Capture Flag", "Gas Attack", "Tunnels" and "Bomb Battle". It
lists "Spooky" twice.[^text]

## A cut arena

The ECTS build has a ninth multiplayer level with full geometry, 62 `WMP_HAUNTED_HOUSE`, and a task called "MP Haunted". It reuses the
mansion of [Spooky](Spooky.md). Its geometry is gone from later builds.[^un] The Spooky entries in the menu may belong to it. A smaller leftover, 42
`WMP_ARENA`, is only in the prototypes.

## Reception

Reviews were mixed about this part of the game. GameSpot doubted that the modes would last, while IGN praised them.[^wp]

## References

[^m]: *Conker's Bad Fur Day* instruction manual, US version. Scan at <https://archive.org/download/Nintendo64Manuals_201812/Conker%27s%20Bad%20Fur%20Day%20%28USA%29_text.pdf>.
[^g]: *Conker's Bad Fur Day: The Official Nintendo Player's Guide* (Nintendo of America, 2001). Scan and text at <https://archive.org/details/conkersbadfurdaytheofficialnintendoplayersguidearchiveversion>.
[^text]: Dialogue, help, menu or task text in the US build, cited as level/scene. Extract it with `python3 -m cbfd.text`; see [Text and dialogue](../../docs/text.md).
[^un]: [Unused and cut content](../../docs/unused-content.md) in this repository.
[^wp]: Wikipedia, "Conker's Bad Fur Day", <https://en.wikipedia.org/wiki/Conker%27s_Bad_Fur_Day>, which cites developer commentary, interviews and contemporary press.

Categories: Multiplayer
