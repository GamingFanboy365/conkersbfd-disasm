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

*Bad Fur Day* itself is a different matter. A script that rebuilds the E3 2000 version from your own ROM, as
far as the evidence allows, is planned. It will not use anything suspected to come from Twelve Tales.

Findings are in [Twelve Tales research](docs/twelve-tales.md).

## Progress

<!-- progress:start -->
| Build | Functions named | Functions found | Code bytes disassembled | Verified against ROM |
| --- | --- | --- | --- | --- |
| Retail, USA | **388** (6.5%) | 5952 | 2,243,740 | 2,243,740 (100%) |
| Retail, Europe | **388** (6.5%) | 5954 | 2,246,516 | 2,246,516 (100%) |
| Debug prototype | **372** (6.3%) | 5911 | 2,220,192 | 2,220,192 (100%) |
| ECTS prototype | **350** (6.3%) | 5577 | 2,081,052 | 2,081,052 (100%) |
<!-- progress:end -->

## Setup

You need your own ROM. No ROMs, extracted assets or generated assembly are in this repository.

```bash
pip install -r requirements.txt
```

```bash
python3 extract.py path/to/your-rom.z64
```

The `textures` and `sprites` parts are still being written. Until they land, run:

```bash
python3 extract.py path/to/your-rom.z64 --only models previews audio text
```

Assets go to `assets/<build>/`, which git ignores. Use `--only` to pick from `textures`, `sprites`,
`models`, `previews` (a PNG of every model), `audio` and `text`.

## Documentation

- [Supported builds](docs/builds.md)
- [ROM layout and memory map](docs/memory-map.md)
- [Models](docs/models.md)
- [Audio](docs/audio.md)
- [Text and dialogue](docs/text.md)
- [Unused and cut content](docs/unused-content.md)
- [Twelve Tales research](docs/twelve-tales.md)

## License

The tools and documentation are released under [CC0](LICENSE). The game itself belongs to its owners, and
CC0 covers none of its content. This project is not affiliated with Rare, Nintendo or Microsoft.
