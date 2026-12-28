# Cheats

**Cheats** in Conker's Bad Fur Day are phrases typed in at the Cheats menu, by the fireplace of the Cock and Plucker. They open chapters, add multiplayer
characters and change a few rules. One of the [Fire Imps](Fire-Imps.md) judges each entry and swears at the player when it is wrong. It also objects to
rude words that are not cheats.

The Player's Guide jokes that it gives no codes because its fictional author, Birdy Brand, "does not know any cheats".[^g]

## Phrases that work in retail

Effects in this table come from two published lists[^c1][^c2] and were checked against the code of the US build.[^code] "Bit" is the phrase's
place in the game's list.

### Chapters

| Phrase | Bit | Opens |
| --- | --- | --- |
| WELDERSBENCH | 15 | Every chapter and scene |
| PRINCEALBERT | 25 | [Barn Boys](Barn-Boys.md) |
| CLAMPIRATE | 26 | [Bats Tower](Bats-Tower.md) |
| ANCHOVYBAY | 24 | [Sloprano](Sloprano.md) |
| MONKEYSCHIN | 14 | [Uga Buga](Uga-Buga.md) |
| SPANIELSEARS | 12 | [Spooky](Spooky.md) |
| BEELZEBUBSBUM | 2 | [It's War](Its-War.md) |
| CHOCOLATESTARFISH | 1 | [Heist](Heist.md) |

Each single-chapter phrase opens only the first scene of its chapter. See [Chapter Select and Tasks](Chapter-Select-and-Tasks.md).

### Multiplayer characters

| Phrase | Bit | Adds |
| --- | --- | --- |
| WELLYTOP | 5 | [Conker](Conker.md) |
| EASTEREGGSRUS | 4 | Neo Conker |
| BILLYMILLROUNDABOUT | 17 | [Gregg the Grim Reaper](Gregg-the-Grim-Reaper.md) |
| RUSTYSHERIFFSBADGE | 16 | The sergeant and the Tediz leader |
| BEEFCURTAINS | 8 | Zombies and [villagers](Villagers.md) |
| EATBOX | 7 | Cavemen |
| CHINDITVICTORY | 6 | [Weasel](Weasels.md) henchmen |

### Rules

| Phrase | Bit | Effect |
| --- | --- | --- |
| BOVRILBULLETHOLE | 9 | Start with extra [lives](Squirrel-Tails.md). The lists say 50. The code stores 51 instead of 3 |
| EASY | 22 | Easier game. Sets a difficulty value of 1 |
| VERYEASY | 23 | Easier still. Sets the value to 2 |
| DUTCHOVENS | 11 | [Frying pan](Frying-Pan.md) in [Race](Race.md). Turns DRACULASTEABAGS off |
| DRACULASTEABAGS | 10 | [Baseball bat](Baseball-Bat.md) in Race. Turns DUTCHOVENS off |
| SPUNKJOCKEY | 3 | A new death animation in multiplayer, according to the lists. The code adds an extra effect at intervals, but what it shows was not confirmed |
| XFYHIJERPWAL IELWZS | 13 | Turns on the crash debugger. There is a space before IELWZS |

The cheat lists call the last one a "debug mode", which sounds like more than it is. The code reads its flag in one place. If the game crashes, the
exception handler loads a debugger with register, memory and sound pages. Without the phrase, retail builds skip that step.[^code] Nothing changes
in normal play.

## Phrases that are blocked

Five more phrases are in the retail list but cannot be entered. The code masks them out with the constant `0xFFC3FFFE`, in the US and EU builds
alike.[^code] In the [debug prototype](Debug-Prototype.md) they all work.

| Phrase | Bit | Effect in the debug build |
| --- | --- | --- |
| VM INFO | 0 | Unknown. The debug build shows only asterisks here |
| SKIP CUTSCENES | 18 | L skips any cutscene |
| SPEEDY MOVE | 19 | D-pad down sets a movement flag, apparently for moving fast |
| ALL GOOD CHEATS | 20 | Also turns on bits 2 to 8 and 15 to 17 |
| INFO | 21 | Turns on timing of each frame |

Entries 27 to 31 are placeholders such as "\*HEAT THIRTY ONE". Some have slipped letters, as in "\*HEAT TWENTY SIGHT". No effect was found for them.

## Phrases in the prototypes

| Bit | ECTS, August 2000 | Debug, October 2000 | Retail |
| --- | --- | --- | --- |
| 0 | BIFFINSBRIDGE | \*\*\*\*\*\*\* | VM INFO |
| 4 | EASTEREGGSAREUS | EASTEREGGSRUS | EASTEREGGSRUS |
| 6 | NUTBINGCOEDS | CHINDITVICTORY | CHINDITVICTORY |
| 7 | BAPHOMETSVAN | EATBOX | EATBOX |
| 12 | KOJACKSROLLNECK | \*\*\*\*\*\*\* | SPANIELSEARS |
| 13 | DEBUG | DEBUG | XFYHIJERPWAL IELWZS |
| 20 to 23 | Placeholders | As retail | ALL GOOD CHEATS, INFO, EASY, VERYEASY |
| 24 to 26 | Placeholders | Placeholders | ANCHOVYBAY, PRINCEALBERT, CLAMPIRATE |

What the phrases do in the ECTS build is unknown, since the code that reads them there was not found.

## How it works

The phrases are stored sideways. The menu text has 19 strings of 32 letters, and phrase number *n* is read down column *n*. That keeps them from
showing up when someone looks through the ROM for words. An accepted phrase sets one bit in a 32-bit word at `0x800E9D00`.[^code] No code that saves the
word was found, so cheats probably last until the console is turned off.

The Imp has separate speech for a rude word (193, 194), a correct phrase (195, 196), a wrong one (197, 198) and the same wrong one again
(199).[^text]

## Unconfirmed

One of the lists also gives SEXYMANN, for a scene with Birdy.[^c1] It is not in the phrase list of any of the four builds, so it cannot work through this
menu.

## References

[^g]: *Conker's Bad Fur Day: The Official Nintendo Player's Guide* (Nintendo of America, 2001). Scan and text at <https://archive.org/details/conkersbadfurdaytheofficialnintendoplayersguidearchiveversion>.
[^c1]: Cheat Happens, "Conker's Bad Fur Day" cheats, <https://www.cheathappens.com/3834-Nintendo_64-Conkers_Bad_Fur_Day_cheats>.
[^c2]: Critical Hits, "Conker's Bad Fur Day" cheats (in Portuguese), <https://criticalhits.com.br/dicas/conkers-bad-fur-day-cheats-codigos-dicas-e-desbloqueaveis/>.
[^code]: Our reading of the disassembly. Addresses are for the US build unless noted.
[^text]: Dialogue, help, menu or task text in the US build, cited as level/scene. Extract it with `python3 -m cbfd.text`; see [Text and dialogue](../../docs/text.md).

Categories: Cheats, Mechanics
