# It's War

**It's War** is the eighth [chapter](Chapters.md) of Conker's Bad Fur Day. [Conker](Conker.md) is drafted into the war between the grey squirrels and the [Tediz](Tediz.md), an army of evil teddy bears.
Most of it is a shooter, with a pair of machine guns in place of the usual attack.

## Story and gameplay

| Area name | What happens |
| --- | --- |
| It's War | A recruiting speech is heard (6/24).[^rom] Back in [Windy](Windy.md), Conker finds barbed wire in his way and reports to an officer[^g] |
| Power's Off | In a harbor, he swims through underwater coils so that an electric eel chasing him charges them[^g] |
| TNT | Spiked creatures strapped with explosives come out of the toilets. Conker leads them to a wrecked plane and sets them off with a slingshot[^g] |
| The Assault | A landing craft takes him to a beach raked by machine guns. He runs between steel barriers[^g] |
| Sole Survivor | Inside the bunker he fights Tediz and passes laser beams and flamethrowers[^g] |
| Casualty Dept. | Tediz surgeons attack in a hospital. A captive in an electric chair asks to be freed, but the first switch electrocutes him (47/2, 47/3) |
| Saving Private Rodent | Conker takes over a gun turret, then shoots a firing squad to save [Rodent](Rodent.md), whose "titanium laminate" suit (28/9) shields him from mines |
| Chemical Warfare | He destroys a giant lock with a bazooka, then uses a tank to reach a lever among pools of acid[^g] |
| The Tower | The tank shoots out the four supports of a tower while Tediz dig up from the ground[^g] |
| Little Girl | A [little girl](Little-Girl.md) asks for rescue. Submarines fire missiles at Conker, and he sinks them with a bazooka[^g] |
| The Experiment | She is a puppet worn by a giant Tediz. Rodent arrives in the tank. The boss uses machine guns, lasers, then missiles, and turns to expose a target after each[^g] |
| Countdown | The puppet starts a self-destruct. Conker has four and a half minutes to escape through lasers and more Tediz[^g] |
| Peace at Last! | He runs back down the beach to the landing craft[^g] |

The matching of area names to events is ours, from the names, their order and the Player's Guide. Task symbols put the eel before the plane, and the guide describes the plane first.

## Development

The chaotic sound of the opening imitates *Saving Private Ryan*. Bullet hits were written as notes in the music data, panned widely for surround sound.[^wp]

## In the ROM

| Level | Internal name | Contents | Named tasks[^task] |
| --- | --- | --- | --- |
| 19 | `W2_HARBOUR` | Harbor | Electric Eel; Blast the wreckage |
| 4 | `W2_OUTSIDE_MOLEHOLE` | Beach | Beach Assault Bloodbath; Beach Sail Away |
| 27 | `W2_LIFTTUNNEL` | Bunker | Lift Tunnel |
| 30 | `W2_FLAMETUNNEL` | Flamethrower corridor | Flame Tunnel |
| 47 | `W2_LAB` | Hospital | Medical Mayhem |
| 38 | `W2_MACHINEGUNNEST` | Turret | Machine Gun Nest; Annihilation |
| 28 | `W2_CANYON` | Canyon | Execute Private Rodent?; Saved Private Rodent; Parachute Lock; Canyon End Tediz |
| 14 | `W2_TANK_FACTORY` | Tower | Tank Blow Tunnel Door; A Tank Too Far |
| 40 | `W2_TANKTUNNEL` | Acid chamber | Tank Acid Tunnel |
| 35 | `W2_WARBOSS` | Submarines and boss | Up Periscope; War Boss; War Boss Countdown |

## Differences between builds

- The hospital area is called "Experimenting" in both prototypes and "Casualty Dept." in retail.
- In ECTS and debug, Conker enters the hospital to horrified muttering; in ECTS a victim is "still alive". Retail replaces this with bored Tediz discussing the game itself, who jump "into character" when they
  see him (47/1).
- Rodent's suit was "kevlar, titanium laminate" in the debug build (28/9).
- The ECTS build has geometry for three more levels, `W2_MOLEHOLE` (3), `W2_WARZONE` (13) and `W2_MISSILE_SILO` (15), all rough shapes or plain floors.[^un] It also has tasks named "Beach Escape"
  and "Lift Tunnel Escape".

## References

[^g]: *Conker's Bad Fur Day: The Official Nintendo Player's Guide*, section 8, "It's War". Scan and text at <https://archive.org/details/conkersbadfurdaytheofficialnintendoplayersguidearchiveversion>.
[^rom]: Dialogue in the US build, cited as level/scene. Extract it with `python3 -m cbfd.text`; see [Text and dialogue](../../docs/text.md).
[^wp]: Wikipedia, "Conker's Bad Fur Day", <https://en.wikipedia.org/wiki/Conker%27s_Bad_Fur_Day>, section on audio, citing the developers.
[^task]: Task records in the US build, with symbol names from the debug build. See [Text and dialogue](../../docs/text.md#names).
[^un]: [Unused and cut content](../../docs/unused-content.md) and [Models](../../docs/models.md#models-only-in-the-prototypes).

Categories: Chapters
