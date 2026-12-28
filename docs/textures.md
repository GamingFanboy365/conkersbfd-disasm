# Textures

Offsets are for the US retail ROM unless a build is named.
Tool: `python3 extract.py ROM --only textures`; writes `textures/NNNN.png`, `textures/index.json` and `skies/`.

| Build | Slots | Empty | Used by a display list |
|---|---|---|---|
| us | 7762 | 7 | 3149 |
| eu | 7764 | 7 | 3149 |
| debug | 7810 | 7 | 3155 |
| ects | 8429 | 12 | 3178 |

A texture is only pixels, with the palette (if any) at its end. It has no header: format and size are stated
by whatever draws it. The game loads one by number with `0x1510D0EC`; `0x1510D374` gives its ROM address.

## Where the format comes from

`index.json` gives a `source` for each texture:

- `display list`: read from the display lists in the archive and in the game data.
- `table`: from the sprite descriptors, menu table, sky table or screen layouts in [sprites.md](sprites.md).
  A few of those layouts are hand-made.
- `guess`: nothing states it. The format and size that fit the data and look smoothest are used, with a
  preference for formats already seen at that size. 1168 textures in us and eu, 1213 in debug, 1070 in ects.

Test of the guess: for 1345 us textures whose format is known, the guess was made without using that knowledge
of the texture itself. The format was right for 98% and format, width and height together for 96%. Almost flat
images are the weak spot. `display_list_uses` is 0 when no display list names the texture; code can still use it.

## Display lists

The microcode follows F3DEX2 for the texture commands.

- `FD` set image: the low 16 bits of the second word are the texture number. The upper half picks what to load:
  `0000` the image, `0040` a 256-colour palette (last 512 bytes), `0080` a 16-colour palette (last 32 bytes).
  Segments `04` to `07` mean a texture chosen at run time.
- `F3` load block always has a line step of 0, so the odd rows are stored already swapped: the two 32-bit halves of
  each 8 bytes, or the two 8-byte halves of each 16 bytes for RGBA32.
- `F0` loads the palette. Palettes are RGBA5551. An RGBA tile of 4 or 8 bits is colour-indexed.
- `F5` and `F2` give the format, line length and size. They can come before the image and stay in force.
- `10` to `1F` draw four triangles in one command, and are not standard.

106 us textures are drawn in more than one way. The tool keeps the fullest, then the smoothest, then the most
used. Texture 2793 uses the palette of texture 3790. Bytes after the base image are mostly smaller mip levels.

Textures placed in the world are stored bottom row first; those drawn on the screen are top row first. The
PNGs are all upright where this is known (`stored_top_first`).

## Skies

The game data has a table of pointers, one per sky, each to five u32 texture numbers: four sides and the top.
us, eu and debug have 7 skies, ects has 9.

A face is 72 textures in a row: 6 columns of 12 tiles, column by column from the top. A tile is 64x32, bottom row
first, CI8 (`0xA00` bytes) or CI4 (`0x420` bytes). A face is 384x384.

Two more runs of 72 textures belong to no sky, in every build (us 5315 and 5459). They are 32x32 CI8 tiles, top
row first, and hold the right halves of the first two sides of the daytime sky (us sky 4). They are written as
`skies/spare_NNNN.png`. No code that uses them was found.
