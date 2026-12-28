# Ending

The **ending** of Conker's Bad Fur Day begins in the bank vault of [Heist](Heist.md) and runs through the last boss, a staged crash of the game and [Conker](Conker.md)'s coronation. It is
the event that the opening scene, with Conker already on the throne, looks back on.[^wq]

## Events

1. **The trap.** The robbery was a trap set by the [Panther King](Panther-King.md), who needs a red squirrel to replace his table leg. On his orders [Don Weaso](Don-Weaso.md) shoots [Berri](Berri.md), saying "business is business"
   (64/12),[^rom] and she dies.[^wp]
2. **The alien.** The King complains of indigestion. A creature hatched by [Professor Von Kriplespac](Professor-Von-Kriplespac.md) bursts from his chest and kills him.[^wp] The Professor, angry at the loss of the
   [Tediz](Tediz.md), sends the castle into orbit and orders the creature, Heinrich, to attack (64/15 to 64/17).
3. **The airlock.** Conker opens the airlock, which sweeps out the Professor and the bodies of the King and Berri.[^wp]
4. **The fight.** A lever on the throne opens a compartment with a powered suit. Conker blocks the alien's bite, knocks it out, swings it by the tail and throws it out of the airlock, three times in all.[^g]
5. **The lock-up.** The alien crawls back and is about to strike when the game seems to freeze.[^wp] Conker offers a programmer a deal: he will keep quiet about the crash in return for help (64/19). He picks a sword, asks for the throne
   room, and beheads the alien.[^wp]
6. **The crown.** The King's former servants crown him against his will. Too late, he remembers that he "should have brought berri back to life" (24/18). His closing speech says that you do not know what you have "until
   it's gone" (24/19).
7. **After the credits.** Conker drinks Scotch alone in the pub (29/6) and leaves in a storm, the opposite way from the first time.[^wp]

## Cut versions

Seavor has described an unused "Lock-Up Ending", triggered if Conker beat the boss and died at the same moment. The programmers would have been heard arguing over the bug.[^wp] It should not be confused with the lock-up scene
that is in the game. In another rejected version, shown after the credits, Berri was alive but a slave to King Conker. Outtakes for the credits were begun and dropped for lack of time.[^wp]

## In the ROM

| Level | Scenes | Contents |
| --- | --- | --- |
| 64, `W5_END_ARENA` | 64/2 to 64/19 | Trap, battle and lock-up |
| 24, `W5_THRONE_ROOM` | 24/16 to 24/19 | Last blow, coronation, closing speech |
| 29, `FRONTEND` | 29/6, 29/7 | The pub |

The task records are "End Arena", "Fight The Alien (no suit)", "Fight The Alien" and "End of Game Cutscene and Credits". All four belong to level 64.

The crash is an ordinary scripted scene. Scene 64/18, in which Conker decides that "the game's locked up", lasts 42 seconds. In 64/19, which lasts 79, he promises not to tell anyone about
the lockup, "quite a bad one at that".

## Differences between builds

None of the scenes above has any text or speech in the ECTS prototype, which was built four months before retail. It does have a "Fight The Alien" task. Its chapter list stops at "The Vault". Debug has the whole
ending in nearly the same words as retail. It has one extra line in 29/7, shown without speech, in which Conker decides to "go
the other way" as he leaves the pub.

## References

[^wq]: Wikiquote, "Conker's Bad Fur Day", <https://en.wikiquote.org/wiki/Conker%27s_Bad_Fur_Day>.
[^wp]: Wikipedia, "Conker's Bad Fur Day", <https://en.wikipedia.org/wiki/Conker%27s_Bad_Fur_Day>, sections "Plot" and on cut content.
[^g]: *Conker's Bad Fur Day: The Official Nintendo Player's Guide*, section 9, "Heist". Scan and text at <https://archive.org/details/conkersbadfurdaytheofficialnintendoplayersguidearchiveversion>.
[^rom]: Dialogue in the US build, cited as level/scene. Extract it with `python3 -m cbfd.text`; see [Text and dialogue](../../docs/text.md).

Categories: Chapters, Story
