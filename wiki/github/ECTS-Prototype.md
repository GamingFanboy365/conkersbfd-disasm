# ECTS Prototype

The **ECTS prototype** is the oldest build of Conker's Bad Fur Day covered by this project. It was made on August 26, 2000, about four months before the
US retail version.

| | |
| --- | --- |
| Build time in the ROM | Aug 26 2000 15:45:59 |
| Name in the header | `CBFD ECTS` |
| Region code | `NFUE` |
| Size | 64 MB |
| Key in this project | `ects` |

The header suggests that it was made for ECTS, the European Computer Trade Show. An encrypted version also exists and differs by 24 bytes.[^bld]

## How it is built

The game code is not compressed and is loaded all at once. Retail and the [debug prototype](Debug-Prototype.md) store it compressed and load it in pages. The
archive has 32 sections, where debug has 31 and retail 30.

| Content | ECTS | Retail |
| --- | --- | --- |
| Tasks | 180 | 204 |
| Speech files | 377 | 453 |
| Music sequences | 84 | 149 |
| Sound effects | 1,572 | 1,762 |
| Skies | 9 | 7 |
| Textures not in the other build | 3,288 | |

There are no credits yet, and the font has 94 characters.

It is the only one of the four builds that uses the Expansion Pak. With 8 MB of memory it can draw a larger picture, about 1.56 times as wide and 1.58 times as
high, and the [Windy](Windy.md) hub gets plants. Later builds still hold parts of this code but keep it switched off. This was read from the code and not tried on a
console. See [Unused and cut content](../../docs/unused-content.md#expansion-pak-support).

## Content that was cut later

- **Nine levels** have geometry here and none later: a mole hole, a missile silo, a "warzone", a dogfish nursery, a present cutscene and three
  test levels, together with a multiplayer haunted house.[^un]
- **`WMP_HAUNTED_HOUSE`** (level 62) is the only one of these that is full size. It is a [multiplayer](Multiplayer.md) arena in the mansion of
  [Spooky](Spooky.md), and has the task "MP Haunted".
- **Tasks**: "Close The Blast Doors", "Baby Dogfish Money Chase", "Beach Escape" and "Lift Tunnel Escape".
- **Models**: a blue mouse, a biplane with a pilot, a dogfish-like head in a pink bonnet, a winch with a grab and a purple [hoverboard](Hoverboard.md).[^un]
- **Skies**: a meadow that no level uses, and a field of clouds used by two war arenas.[^un]

- **Little people**: crowds of tiny figures in the [Tank](Tank.md) arena that can be run over for points.[^un]
- **Air bubbles** to collect in three levels.[^un]

The build cannot save. The functions that store a game are empty, and every cutscene counts as already seen.[^un] Left alone, the title screen plays recorded demos.

See [Unused Content](Unused-Content.md) for the details.

## Differences in text and speech

- 87 cutscenes have speech but no subtitles yet. In retail 24 are like that.
- 84 speech files were replaced later and 7 removed.[^au]
- Cavemen are "Uggas" in the menus and the chapter is "Ugga Bugga".[^text]
- Several [cheat](Cheats.md) phrases are different, such as BIFFINSBRIDGE and KOJACKSROLLNECK.
- The task for Buga is spelled "Bugga the Cnut".

The notice reads "Copyright Rare Ltd 2000".[^text]

It is also the closest surviving build known to this project to the one shown at E3 in May. See [E3 2000 build](E3-2000-Build.md).

## References

[^bld]: [Supported builds](../../docs/builds.md) in this repository.
[^un]: [Unused and cut content](../../docs/unused-content.md) in this repository.
[^au]: [Audio](../../docs/audio.md) in this repository.
[^text]: Dialogue, help, menu or task text in the US build, cited as level/scene. Extract it with `python3 -m cbfd.text`; see [Text and dialogue](../../docs/text.md).

Categories: Builds
