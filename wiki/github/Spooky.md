# Spooky

**Spooky** is the seventh [chapter](Chapters.md) of Conker's Bad Fur Day, a horror pastiche with zombies, a vampire and an angry mob. It takes place at night. [Conker](Conker.md) reaches it along the
stream in [Windy](Windy.md) after a barrel ride breaks the barrier there.[^g]

## Story and gameplay

1. **Mr Death.** A rockfall closes the way back (65/6).[^rom] [Gregg the Grim Reaper](Gregg-the-Grim-Reaper.md), busy fishing for catfish, hands Conker a shotgun because he hates the undead: "it's the only
   thing that kills them" (65/5). A lever opens the graveyard gates.[^g]
2. **The graveyard.** Zombies die only from a shot to the head. Twelve must be destroyed (65/4). Conker then follows a winding path past skeletal worms to a mansion.[^g]
3. **Count Batula.** The owner, [Count Batula](Count-Batula.md), takes Conker for a distant grandson and turns him into a bat (60/7). In this form Conker stuns [villagers](Villagers.md) with
   droppings, picks them up and drops them into a grinder, and the Count drinks the result.[^g] He drinks too much (60/12) and the spell ends.
4. **Zombies.** Conker is himself again. He needs three keys to open the front door, and must get past zombies and bats. A crossbow is used on the bats.[^g]
5. **Mr Barrel.** He rides a barrel down the path and against the current of a stream, back to where [Hungover](Hungover.md) took place.[^g]

[It's War](Its-War.md) follows.

## Development

Gregg normally explains Conker's extra lives when the player first dies. The team assumed that nobody could reach Spooky without dying, until a tester did. His first scene
therefore plays on arrival if it has not been seen.[^wp]

## In the ROM

| Level | Internal name | Contents | Named tasks[^task] |
| --- | --- | --- | --- |
| 65 | `W3_HORROR_INTRO` | Stream and graveyard | Horror Intro; Zombie Grave Shoot |
| 61 | `W3_HAUNTED_OUTHOUSE` | Path up to the mansion | None (symbol `HAUNTED_WORMS`) |
| 60 | `W3_HAUNTED_HOUSE` | Mansion and garden | Count Batula; Zombie Fest; Haunted Barrel Roll |

These are the only `W3_` levels in retail.

## Differences between builds

- Six late mansion scenes, 60/9 to 60/14, have no dialogue in the ECTS build. They include the Count's remarks on each meal.
- The rockfall scene (65/6) and the task "Haunted Barrel Roll" are also missing there.
- ECTS contains level 62, `WMP_HAUNTED_HOUSE`, with a task named "MP Haunted". Its geometry is close to the mansion's, so it was probably meant for
  [multiplayer](Multiplayer.md). Debug and retail have no geometry for it, but "SPOOKY" is still in the retail menu text.[^un]
- ECTS also has a test level with the same prefix, 21 (`W3_ED_TEST`), a stone hall.[^un]

## References

[^g]: *Conker's Bad Fur Day: The Official Nintendo Player's Guide*, sections 2.10 and 7, "Spooky". Scan and text at <https://archive.org/details/conkersbadfurdaytheofficialnintendoplayersguidearchiveversion>.
[^rom]: Dialogue in the US build, cited as level/scene. Extract it with `python3 -m cbfd.text`; see [Text and dialogue](../../docs/text.md).
[^wp]: Wikipedia, "Conker's Bad Fur Day", <https://en.wikipedia.org/wiki/Conker%27s_Bad_Fur_Day>, section on testing, citing the developers' commentary.
[^task]: Task records in the US build, with symbol names from the debug build. See [Text and dialogue](../../docs/text.md#names).
[^un]: [Unused and cut content](../../docs/unused-content.md) and [Models](../../docs/models.md#models-only-in-the-prototypes).

Categories: Chapters
