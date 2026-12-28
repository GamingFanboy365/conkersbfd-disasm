# Death Match

**Death Match** is a [multiplayer](Multiplayer.md) game in which every player fights alone and kills are all that count. Its barrel in the
multiplayer room is marked with a skull.[^m]

## Arenas

There are five. Four come from other games.[^m][^g]

| Arena | Also used for |
| --- | --- |
| Total War | [War](War.md) |
| Colors | [Colors](Colors.md) |
| The Vault | [Heist](Heist-Multiplayer.md) |
| Temple | [Raptor](Raptor-Multiplayer.md) |
| Bunker | Death Match only |

## The Bunker

The Bunker has traps of its own:[^m]

- **Fire trap.** Stepping on a pad sends flame down a corridor.
- **Electric trap.** Stepping on a pad electrifies the whole room behind the player.
- **Urinals.** A player can relieve himself here and use the stream as a weapon. The Player's Guide warns that it takes time to
  start and stop, so a gun should be ready.[^g]

A turret gun covers three corridors that meet, and there is a sniper rifle in an exposed spot.[^g]

## Settings

A match can end after a number of kills or a time limit, or when lives run out. The guide says that choosing a number of kills removes the
time limit.[^g] The manual says the same of lives.[^m]

## In the ROM

- The Bunker is level 52, `WMP_TUNNELS`, with the task "MP Tunnels". Its dark corridors form a grid around larger rooms.[^mod] No scene of the
  level has dialogue.[^text]
- The retail menu spells the game "Death Match". Both prototypes have "Death-Match".[^text]
- The front-end text keeps "Tunnels" as a game name.[^text]

Level 42, `WMP_ARENA`, is a small leftover in both prototypes and has no geometry in retail.[^un] Whether it was a death match arena is not known.

## References

[^m]: *Conker's Bad Fur Day* instruction manual, US version. Scan at <https://archive.org/download/Nintendo64Manuals_201812/Conker%27s%20Bad%20Fur%20Day%20%28USA%29_text.pdf>.
[^g]: *Conker's Bad Fur Day: The Official Nintendo Player's Guide* (Nintendo of America, 2001). Scan and text at <https://archive.org/details/conkersbadfurdaytheofficialnintendoplayersguidearchiveversion>.
[^mod]: Model numbers are from the US build and were matched by looking at the extracted models. See [Models](../../docs/models.md).
[^text]: Dialogue, help, menu or task text in the US build, cited as level/scene. Extract it with `python3 -m cbfd.text`; see [Text and dialogue](../../docs/text.md).
[^un]: [Unused and cut content](../../docs/unused-content.md) in this repository.

Categories: Multiplayer
