# Conker's Bad Fur Day disassembly

A disassembly and documentation project for *Conker's Bad Fur Day* (Nintendo 64), covering both retail
releases and two prototypes.

## No Twelve Tales reconstruction

Unlike my *Star Fox Adventures* and *Dinosaur Planet* repos, **this project will not reconstruct
*Twelve Tales: Conker 64***. Leftovers are researched and documented only, and unused data will not be used
to rebuild it.

This is out of respect for Chris Seavor, who directed Bad Fur Day. In 2001 a fan asked Rare's official site
what had survived from the earlier game. Bad Fur Day's team leader answered:

> "Forget Twelve Tales, just forget it. It was never even nearly finished let alone released."
>
> [Rarewhere Scribes, April 11, 2001](https://web.archive.org/web/20010611055856/http://rareware.com/recent/scribes/apr1101.html) (archived)

*Bad Fur Day* itself is a different matter. `reconstruct.py` rebuilds the E3 2000 version from your own ECTS
ROM, as far as the evidence allows. See [E3 2000](docs/e3-2000.md). It uses nothing suspected to come from Twelve Tales.

Findings are in [Twelve Tales research](docs/twelve-tales.md).

## Progress

<!-- progress:start -->
| Build | Functions named | Of these, tentative | Functions found | Code bytes disassembled | Verified against ROM |
| --- | --- | --- | --- | --- | --- |
| Retail, USA | **5952** (100.0%) | 66 | 5952 | 2,243,740 | 2,243,740 (100%) |
| Retail, Europe | **5954** (100.0%) | 66 | 5954 | 2,246,516 | 2,246,516 (100%) |
| Debug prototype | **5911** (100.0%) | 62 | 5911 | 2,220,192 | 2,220,192 (100%) |
| ECTS prototype | **5577** (100.0%) | 52 | 5577 | 2,081,052 | 2,081,052 (100%) |
<!-- progress:end -->

Every build is fully disassembled, and the output reassembles to the same bytes as the ROM. Every function of every build also has a name, with its evidence next to it. A name
says what the code does; it is not Rare's own name unless a string in the ROM gives it. "Tentative" names are a best reading and may be wrong.
See [Functions](docs/functions.md). What this does not give is source code: the output is assembly, not C.

## GameCube port

A port to the GameCube has been started. It translates the code of your own US ROM and replaces the N64's operating system, graphics and sound with GameCube
versions. It runs in the Dolphin emulator and **on a real GameCube**, where only the beginning has been looked at so far. See [the port's README](port/README.md).

## Setup

You need your own ROM. No ROMs, extracted assets or generated assembly are in this repository.

```bash
pip install -r requirements.txt
```

```bash
python3 extract.py path/to/your-rom.z64
```

Assets go to `assets/<build>/`, which git ignores. Use `--only` to pick from `textures`, `sprites`
(logos, menus, fonts and other images built from several textures), `models`, `previews` (a PNG of
every model), `audio` and `text`.

To disassemble a ROM and check the result, put it in `roms/` and install GNU binutils for MIPS
(`binutils-mips-linux-gnu` on Debian and Ubuntu):

```bash
python3 -m cbfd.disasm roms/your-rom.z64
```

```bash
python3 -m cbfd.verify roms/your-rom.z64
```

## E3 2000 reconstruction

This script turns your own ECTS prototype ROM into something close to the demo shown at E3 in May 2000:

```bash
python3 reconstruct.py path/to/your-ects-rom.z64
```

It writes `build/e3-2000.z64`. This is a reconstruction based on footage, not the lost build. [E3 2000](docs/e3-2000.md) lists
every change, its evidence and what could not be done. No Twelve Tales material is used.

## Wiki

The wiki has a page for each character, chapter, item and multiplayer mode, plus the prototypes and the game's
development. Every page exists in both formats:

- [GitHub Markdown](wiki/github/Home.md), the source
- [MediaWiki](wiki/mediawiki/), made from it by `python3 tools/build_wiki.py` (needs pandoc)

## Documentation

- [Supported builds](docs/builds.md)
- [ROM layout and memory map](docs/memory-map.md)
- [Functions](docs/functions.md)
- [Game systems](docs/game-systems.md)
- [Textures and skies](docs/textures.md)
- [Sprites and assembled images](docs/sprites.md)
- [Models](docs/models.md)
- [Audio](docs/audio.md)
- [Audio microcode](docs/audio-microcode.md)
- [Graphics: microcode commands, lights and drawing](docs/graphics.md)
- [GameCube hardware checklist](docs/gamecube-hardware-checklist.md), for any GameCube project
- [Text and dialogue](docs/text.md)
- [E3 2000 reconstruction](docs/e3-2000.md)
- [Unused and cut content](docs/unused-content.md)
- [Twelve Tales research](docs/twelve-tales.md)

## License

The tools and documentation are released under [CC0](LICENSE). The game itself belongs to its owners, and
CC0 covers none of its content. This project is not affiliated with Rare, Nintendo or Microsoft.
