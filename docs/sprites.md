# Sprites and assembled images

Offsets are for the US retail ROM unless a build is named. The tool finds the tables in each build by their shape.
Tool: `python3 extract.py ROM --only sprites`; writes `sprites/<kind>/` and `sprites/index.json`, which lists the textures behind each image.

| Folder | Contents | Layout from |
|---|---|---|
| `menu` | Menu buttons, headings, icons | menu table |
| `screen` | Logos, GAME OVER, PRESS START, headings | code (`NNNN.png`) or by hand (named files) |
| `animation` | Frame strips | sprite descriptors |
| `surface` | Animated level surfaces | surface table |
| `plant` | Plants, rocks and other ground cover | archive section 0 |
| `font` | Game font, its sheet, debug font | game data |
| `layout`, `sequence` | Blueprints, maps, newspaper, lava, digits and more | by hand |

## Sprite descriptors

12 bytes each, `0x80090060` to `0x80091948`: 314 in us, eu and debug, 323 in ects.

`u32 texture number, or pointer to a u32 list; u8 frames; u8 0; u16 width; u16 height; u8 format; u8 size`

Format and size use the N64 codes. Format 5 is the game's own: RGBA16 pixels followed by a 4-bit alpha mask.
A first word of 0 is filled in at run time; `0x8009013C` is one, for the chapter thumbnails (textures 2998 to 3042).
Those are whole pictures, one texture each, so they are in `textures/` only.

## Menu table

`0x800859E0`, 8 bytes an entry; 92 entries in us and debug, 94 in eu, 51 in ects.

`u8 columns; u8 rows; u8 alpha (a guess); u8 state; u32 first texture`

Tiles are RGBA32, 32x32, or 16x16 when the state is 2. They run down each column, then on to the next.

## Tiled images

`0x151ED430` draws a grid of tiles from a descriptor: a1 is the descriptor, a2 and a3 the position, then columns and
rows on the stack. The tool reads the constant arguments of its calls.

| First texture | Grid | Image |
|---|---|---|
| 1755 | 2x1 | Dolby Surround |
| 2412 | 5x6 | Game logo |
| 2482, 2506 | 8x3 | GAME OVER glow and letters |
| 2548, 2558 | 5x2 | PRESS START glow and letters |

`0x150F5420` shows the opening titles through the descriptors at `0x80091930`, `0x8009193C` and `0x80091948`:
2530 (NINTENDO PRESENTS) and 2568 (A RAREWARE GAME) at 270x124, 2586 (STARRING CONKER & BERRI) at 240x186.
The tiles are 32x64 RGBA16; the 9x2 and 8x3 grids were chosen to fit those sizes.

A "CONKER 64" logo (2458, 8x3) and a Conker face (2442, 4x4) sit between them. No code that uses them was found.

## Number lists

Near `0x80090074` are u32 lists: the digits 0 to 9 (2226, 2192, 2219, 2216, 2178, 2177, 2210, 2209, 2176, 2191),
then the first textures of the headings (MULTI, OPTIONS, CHAPTERS, GAME1 and so on). The widths are not
in the list, so those are set by hand.

## Animated surfaces

Table at `0x80089324`, 12 bytes a record:

`u32 pointer to a u32 texture list; u8 frames; u8 level; u8 surface; u8 speed; u8 flag; 3 zero bytes`

The field names after `frames` are guesses. The lists are 15 frames of water (7188, 7195 to 7202, 7189 to 7194) and two
of 3 frames (255 to 257, 258 to 260). ects has only the first two.

The lava list at `0x800917B8` and the 3250 list at `0x80090274` are used by code directly. Both are listed by hand.

## Section 0 plants

Section 1 in ects. Each entry is a row of frames with no header. A frame is RGBA16 pixels, then a 4-bit mask, bottom
row first. Both parts load as one block, so the swapped 32-bit words follow the line length of the *image* all
the way through the mask.

| Frame bytes | Shapes seen |
|---|---|
| `0xDC0` | 32x44, 64x22 |
| `0xA00` | 32x32, 16x64 |
| `0xF00` | 48x32 (one entry, 62) |

The shape is not stored with the data. The tool takes the smoothest one. The code that sets it was not found.

## Fonts

The game font is bounded by two ROM addresses at `0x80082F80`: `0x40F10` to `0x42450`, 95 glyphs (ects has 94).

`u8 width; u8 height; u8 extra advance; u8 y offset; u32 record size; then runs`

In a run byte the high four bits are the brightness and the low four bits the length minus 1. `0x15015A38` decodes
it. The characters are listed in order at `0x80085930`.

The debug font is at `0x80084930`: 64x120, 4-bit, rows not swapped, 8x12 cells. `0x150412C0` loads it.

## Layouts made by hand

No table was found for these; level geometry probably places most of them. They are keyed by us texture number,
and other builds are matched by the CRC-32 of each tile. `index.json` marks them `hand-made`.

- The order of the `users_guide_pages` tiles is uncertain.
- `wireframe_monitor` is 15 frames of 88x88, each cut into 64x64, 24x64, 64x24 and 24x24 tiles.
- Missing from debug: the Nintendo logo and the COUNT CONKULA slab. Missing from ects: those two, the first WAR heading,
  BACK, PAUSED and `round_lamp`. A tile that was only redrawn also counts as missing.
