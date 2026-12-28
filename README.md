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
The disassembler and its byte-for-byte check are being written. No percentage is given until it is measured.
<!-- progress:end -->

## Setup

You need your own ROM. No ROMs, extracted assets or generated assembly are in this repository.

```bash
pip install -r requirements.txt
```

```bash
python3 extract.py path/to/your-rom.z64
```

The extractor is still being written, so the command above does not work yet.

Once it lands, assets will go to `assets/<build>/`, which git ignores. Use `--only` to pick from `textures`, `sprites`,
`models`, `audio` and `text`.

## Documentation

- [Supported builds](docs/builds.md)
- [ROM layout and memory map](docs/memory-map.md)
- [Unused and cut content](docs/unused-content.md)
- [Twelve Tales research](docs/twelve-tales.md)

## License

The tools and documentation are released under [CC0](LICENSE). The game itself belongs to its owners, and
CC0 covers none of its content. This project is not affiliated with Rare, Nintendo or Microsoft.
