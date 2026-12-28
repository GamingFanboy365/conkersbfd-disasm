# Heist

**Heist** is the ninth and last [chapter](Chapters.md) of Conker's Bad Fur Day, in which [Conker](Conker.md) and [Berri](Berri.md) rob a bank for the weasel gangster
[Don Weaso](Don-Weaso.md). It leads straight into the game's [ending](Ending.md). For the multiplayer mode of the same name, see [Heist (multiplayer)](Heist-Multiplayer.md).

## Story and gameplay

1. **The Windmill's Dead.** After the war, [Windy](Windy.md) is a ruin and the windmill has gone. [Rodent](Rodent.md) turns up alive in his armored suit (59/1).[^rom] Conker climbs down through the remains
   to a cave.[^g]
2. **The job.** Outside the Feral Reserve Bank, Don Weaso complains that the affair with the cavemen "kinda put me outta business" (57/4). Berri is with him, and this time she knows Conker. He
   agrees on one condition: an outfit as cool as hers.
3. **Enter the Vertex.** In the lobby, a scene modeled on *The Matrix*,[^wp] the pair fight through four groups of weasel guards. Pads behind the pillars make Conker leap sideways to the
   opposite pillar, shooting in flight.[^g]
4. **The Vault.** Conker hits bundles of cash with his [frying pan](Frying-Pan.md). After three, the scene changes[^g] and the [Panther King](Panther-King.md) appears. See [Ending](Ending.md).

## Development

The *Matrix* lobby gave composer Robin Beanland the idea of music that reacts to the player. Firing guns fades the upbeat parts out and calmer ones in.[^wp]

## In the ROM

| Level | Internal name | Contents | Named tasks[^task] |
| --- | --- | --- | --- |
| 59 | `W1_WINDMILL_EXPLODED` | Ruined hub | Windmill Exploded |
| 57 | `W5_BANK_ENTRANCE` | Outside the bank | Is That Bridge Safe; Bank Entrance |
| 54 | `W5_BANK` | Lobby | The Vertex (TM) |
| 58 | `W5_BANK_END` | Vault | Bank Vault |
| 64 | `W5_END_ARENA` | Final battle | End Arena; Fight The Alien |

Level 57 can be seen long before it can be used. On the first visit, Conker suspects that "somebody doesn't want me to be here", and the bridge gives way (57/1 to 57/3). The debug build calls the later
bank scene `CONKER_MATRIX`.

## Differences between builds

The ECTS build was made before much of this chapter's dialogue. It has no scenes with text or speech in the lobby, the vault or the final arena, against 1, 1 and 14 in retail, and Don Weaso's briefing (57/4) is
missing too. Level 64 has only one named task there, "Fight The Alien".

## References

[^g]: *Conker's Bad Fur Day: The Official Nintendo Player's Guide*, section 9, "Heist". Scan and text at <https://archive.org/details/conkersbadfurdaytheofficialnintendoplayersguidearchiveversion>.
[^rom]: Dialogue in the US build, cited as level/scene. Extract it with `python3 -m cbfd.text`; see [Text and dialogue](../../docs/text.md).
[^wp]: Wikipedia, "Conker's Bad Fur Day", <https://en.wikipedia.org/wiki/Conker%27s_Bad_Fur_Day>, sections on design and music, citing *Rare Replay* interviews.
[^task]: Task records in the US build, with symbol names from the debug build. See [Text and dialogue](../../docs/text.md#names).

Categories: Chapters
