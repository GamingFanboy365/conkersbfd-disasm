# Tank

**Tank** is a [multiplayer](Multiplayer.md) game in which up to four tanks fight over a canister of chemicals. The manual describes it as more of a training ground
of the [Squirrel High Command](Squirrel-High-Command.md) than a real battle.[^m]

## Rules

The canister lies in the center of the arena. Driving over it picks it up. When a player brings it to his base, it releases gas that destroys every
tank still outdoors. The bases can be sealed, so the others can save themselves by getting home in time.[^m]

## Equipment

A tank holds one item at a time. Driving over it is enough to fit it.[^m]

| Item | Effect |
| --- | --- |
| High-Velocity Gun Barrel | Kills any tank with one shot. Wears out after three |
| Telescopic Sight | Straighter shots, a first-person view and zoom |
| Shield | Protects for a short time. The tank glows blue and a red bar shows what is left |
| Nitro-Booster | Speed on the A button until the fuel bar is empty |

What appears at a given spot is random.[^g]

With the Turret Players option, one player drives and another aims. Only two tanks with human crews fit in this mode, because each needs two parts of the
split screen.[^m]

## Briefing

The commander asks for the enemy to be "immediately evaporated" and for the weapon to be fetched from the "central silo area" (36/1). Winning earns praise for
"cost efficiency" (36/2).[^text]

## In the ROM

- Level 36, `WMP_TANK`: a round canyon with a pit in the middle.[^mod]
- The task is "MP Tank Battle". Speech files are 182, 183 and 209.[^text]
- Likely models are props 70 (sight), 71 or 100 (booster) and 88 (shield).[^mod]
- "Gas Attack" in the menu text may be an older name for this game or for [Total War](War.md).

In the [ECTS prototype](ECTS-Prototype.md), two crowds of tiny figures in orange robes walk around cavemen in this arena, and driving over them gives points. See
[Unused Content](Unused-Content.md#systems).

The E3 show in May 2000 already had a multiplayer barrel labeled "Tank". See [E3 2000 build](E3-2000-Build.md).

## References

[^m]: *Conker's Bad Fur Day* instruction manual, US version. Scan at <https://archive.org/download/Nintendo64Manuals_201812/Conker%27s%20Bad%20Fur%20Day%20%28USA%29_text.pdf>.
[^g]: *Conker's Bad Fur Day: The Official Nintendo Player's Guide* (Nintendo of America, 2001). Scan and text at <https://archive.org/details/conkersbadfurdaytheofficialnintendoplayersguidearchiveversion>.
[^text]: Dialogue, help, menu or task text in the US build, cited as level/scene. Extract it with `python3 -m cbfd.text`; see [Text and dialogue](../../docs/text.md).
[^mod]: Model numbers are from the US build and were matched by looking at the extracted models. See [Models](../../docs/models.md).

Categories: Multiplayer
