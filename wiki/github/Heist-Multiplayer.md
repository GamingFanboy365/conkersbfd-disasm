# Heist (multiplayer)

**Heist** is a [multiplayer](Multiplayer.md) game in which up to four [weasels](Weasels.md) rob the Feral Reserve Bank and each other. For the story chapter of
the same name, see [Heist](Heist.md).

## Rules

A big bag of money sits in the middle of the vault. A weasel picks it up by running into it, then has to get it back to the lobby of his own
color.[^m] It is meant to be a team job, but only one player can win.

- One hit is enough to make a carrier drop the bag.[^g]
- B drops the bag on purpose, for example to fight back.[^m]
- A dropped bag hops back toward the middle by itself. It shows as a white dot on the radar.[^m]
- Weapons, including bazookas, lie around the building.[^g]

The number of bags needed to win is an option.[^m]

## Briefing

The scene before the game (26/1) copies the planning scene of a heist film. [Don Weaso](Don-Weaso.md) hands out names, "Mr. Blue, Mr. Red, Mr. Yellow, Mr.
Green", and describes the target as "not very well guarded". Once inside, "it's every man for himself". The winner becomes his "new number one" (26/2). A third scene
lists men who have "gone for a swim" (26/3).[^text]

## In the ROM

- Level 26, `WMP_HEIST`: a round vault with four color-coded arms, in blue, red, yellow and green.[^mod]
- The task is "MP Heist". Speech files are 180, 181 and 206.[^text]
- Character models 87 and 113 are money bags. Which of them is the one carried here is not certain.[^mod]
- The menu text also has the name "Cash Game".[^text]

The same building is an arena in [Death Match](Deathmatch.md), under the name The Vault.[^g]

## References

[^m]: *Conker's Bad Fur Day* instruction manual, US version. Scan at <https://archive.org/download/Nintendo64Manuals_201812/Conker%27s%20Bad%20Fur%20Day%20%28USA%29_text.pdf>.
[^g]: *Conker's Bad Fur Day: The Official Nintendo Player's Guide* (Nintendo of America, 2001). Scan and text at <https://archive.org/details/conkersbadfurdaytheofficialnintendoplayersguidearchiveversion>.
[^text]: Dialogue, help, menu or task text in the US build, cited as level/scene. Extract it with `python3 -m cbfd.text`; see [Text and dialogue](../../docs/text.md).
[^mod]: Model numbers are from the US build and were matched by looking at the extracted models. See [Models](../../docs/models.md).

Categories: Multiplayer
