# Raptor (multiplayer)

**Raptor** is a [multiplayer](Multiplayer.md) team game in which hungry cavemen steal eggs from a nest and mother raptors eat the cavemen. For the
dinosaur itself, see [Raptor](Raptor.md).

## Sides

| Side | Goal | Points |
| --- | --- | --- |
| Ugas | Carry eggs from the nest to the tribe's [frying pan](Frying-Pan.md) | 2 for each egg |
| Raptors | Catch Ugas. Feed them to the chick at the nest | 1 for each Uga caught, 1 more if fed to the chick |

An Uga cannot use a weapon while he holds an egg. Otherwise he has caveman arms such as the bone bat and crossbow. A raptor bites with B or Z and swallows with
a second press.[^m][^g]

The Player's Guide gives two tips. Ugas can shake off a raptor by dropping from a ledge, since it will usually not follow. A raptor does best by staying
near the nest and letting the Ugas come to it.[^g]

## Briefings

The Ugas plan the raid over how hungry they are and warn each other about the "big mother dino" (63/1). If they win, they are "stuffed" (63/2). The
raptors' side is about a hungry chick (63/3). That side has subtitles but no speech file.[^text]

## In the ROM

- Level 63, `WMP_RAPTOR`: a stone temple with caves at both ends.[^mod] The guide calls it Temple when it is used for
  [Death Match](Deathmatch.md).[^g]
- The task is "MP Raptor". Speech files are 452 and 453.[^text]
- The front-end text has both "RAPTOR" and "RAPTOR1", and team names "UGAS" and "RAPTORS".[^text] In the ECTS build the first is spelled "UGGAS".

## References

[^m]: *Conker's Bad Fur Day* instruction manual, US version. Scan at <https://archive.org/download/Nintendo64Manuals_201812/Conker%27s%20Bad%20Fur%20Day%20%28USA%29_text.pdf>.
[^g]: *Conker's Bad Fur Day: The Official Nintendo Player's Guide* (Nintendo of America, 2001). Scan and text at <https://archive.org/details/conkersbadfurdaytheofficialnintendoplayersguidearchiveversion>.
[^text]: Dialogue, help, menu or task text in the US build, cited as level/scene. Extract it with `python3 -m cbfd.text`; see [Text and dialogue](../../docs/text.md).
[^mod]: Model numbers are from the US build and were matched by looking at the extracted models. See [Models](../../docs/models.md).

Categories: Multiplayer
