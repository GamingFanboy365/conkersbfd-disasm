# War

**War** is the [multiplayer](Multiplayer.md) team game between the [Squirrel High Command](Squirrel-High-Command.md) and the
[Tediz](Tediz.md). It has two versions: Total War, described here, and the capture-the-flag game [Colors](Colors.md).

## Total War

The two armies hold opposite halves of one fortress. Under each half are sewers with a vent that can pump gas into the air.[^m]

1. Get into the enemy half and steal their chemical canister. A side's own canister is no use to it, because a safety device blocks it.[^m]
2. Take it down to the sewers and put it in the hole in the floor. The carrier cannot use weapons on the way.[^g]
3. Survive. A warning light flashes, and everyone without a gas mask dies, friend or foe. The room with the hole is also safe.[^m][^g]

According to the Player's Guide the canister goes into the sewers under the enemy's half.[^g]

### Useful places

The guide points out:[^g]

- a sniper's nest on each side, facing the other
- a bazooka in the open field between the halves, good against the nests
- long sewer passages, where a gun with a scope has the advantage

The two sides play the same and differ only in looks.[^g]

## Briefings

The squirrel sergeant lists the choices: defend, attack or fetch the canister. Asked for questions, his men have none (45/1). The Tediz get "show no mercy!" (45/3) and
later celebrate as "above-average bears" (45/4).[^text]

## In the ROM

- Level 45, `WMP_MAIN_WAR`. The task is "MP War".[^text]
- The level is long and narrow, with a gray base at one end, a similar one at the other and grass between them.[^mod]
- Speech files are 176 to 179.[^text]
- The front end uses both "War" and "Total War", and the options screen has "Weasels v Tediz".[^text] No such match-up is described in the manual.
- Likely models are props 80 and 81 for the canister and its socket, and 84 for the gas mask.[^mod]

## References

[^m]: *Conker's Bad Fur Day* instruction manual, US version. Scan at <https://archive.org/download/Nintendo64Manuals_201812/Conker%27s%20Bad%20Fur%20Day%20%28USA%29_text.pdf>.
[^g]: *Conker's Bad Fur Day: The Official Nintendo Player's Guide* (Nintendo of America, 2001). Scan and text at <https://archive.org/details/conkersbadfurdaytheofficialnintendoplayersguidearchiveversion>.
[^text]: Dialogue, help, menu or task text in the US build, cited as level/scene. Extract it with `python3 -m cbfd.text`; see [Text and dialogue](../../docs/text.md).
[^mod]: Model numbers are from the US build and were matched by looking at the extracted models. See [Models](../../docs/models.md).

Categories: Multiplayer
