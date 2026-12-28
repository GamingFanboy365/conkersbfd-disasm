# Baseball Bat

The **baseball bat** is a melee weapon that was planned as [Conker](Conker.md)'s main attack and survives in the finished game mostly as a
[cheat](Cheats.md).

## History

Early in development Conker was going to hit things with a bat. The developers replaced it with the [frying pan](Frying-Pan.md), because metal
hitting something allowed a funnier sound.[^wp]

## In the finished game

Entering DRACULASTEABAGS in the cheat menu gives players a bat in the [Race](Race.md) game.[^c1][^c2] It cannot be combined with DUTCHOVENS, the
frying pan version: turning one on turns the other off.[^code]

The cavemen have their own version, the bone bat. The manual lists it among the multiplayer weapons, and the Player's Guide calls it an older model that
is still effective at close range.[^m][^g] See [Weapons](Weapons.md).

## In the ROM

| Model | US number |
| --- | --- |
| Wooden bat with a blue grip | Objects 56 and 57 |
| Bone bat with a bloody end | Objects 52 and 122 |

The cheat works by replacing the number of the attack animation. Animation 852 becomes 853 with the bat, or 476 with the pan. The code
that does this is shared by multiplayer, but skips levels 43, 45, 48 and 52, the Beach and war arenas.[^code] Whether the bat also shows up in other modes has not been tested.

Both names were already in the August 2000 [ECTS prototype](ECTS-Prototype.md).

## References

[^wp]: Wikipedia, "Conker's Bad Fur Day", <https://en.wikipedia.org/wiki/Conker%27s_Bad_Fur_Day>, which cites developer commentary, interviews and contemporary press.
[^c1]: Cheat Happens, "Conker's Bad Fur Day" cheats, <https://www.cheathappens.com/3834-Nintendo_64-Conkers_Bad_Fur_Day_cheats>.
[^c2]: Critical Hits, "Conker's Bad Fur Day" cheats (in Portuguese), <https://criticalhits.com.br/dicas/conkers-bad-fur-day-cheats-codigos-dicas-e-desbloqueaveis/>.
[^code]: Our reading of the disassembly. Addresses are for the US build unless noted.
[^m]: *Conker's Bad Fur Day* instruction manual, US version. Scan at <https://archive.org/download/Nintendo64Manuals_201812/Conker%27s%20Bad%20Fur%20Day%20%28USA%29_text.pdf>.
[^g]: *Conker's Bad Fur Day: The Official Nintendo Player's Guide* (Nintendo of America, 2001). Scan and text at <https://archive.org/details/conkersbadfurdaytheofficialnintendoplayersguidearchiveversion>.

Categories: Items, Weapons
