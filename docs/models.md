# Models

Offsets are for the US retail ROM unless a build is named. EU has the same models as US. Every ECTS
archive section below is one higher (characters 2, props 4, levels 5, objects 10).
Tools: `python3 -m cbfd.models ROM OUT` writes OBJ+MTL, `python3 -m cbfd.render ROM OUT` writes previews.

| Section | Kind (output folder) | Contents |
|---|---|---|
| 1 | `characters` | Jointed models: characters, vehicles and anything animated |
| 3 | `props` | Weapons, crates, doors, scenery pieces |
| 4 | `levels` | Level geometry, one entry per level number |
| 9 | `objects` | Held items, body parts, debris, letter blocks; also some point data |

Every container starts with a list of (u32 offset, u32 size) pairs. Bit 31 of a size marks the last pair.
Vertices are standard 16-byte N64 vertices, except that the low byte of the unused halfword is the normal's Z.

## Characters (section 1)

Seven chunks, then the vertices at `0x38`.

| Chunk | Contents |
|---|---|
| 0 | Up to 3 u32, vertex numbers near the end of the vertex list. Meaning unknown; only 8 models have it |
| 1 | Display list pointers, 1 to 15. Each is one part that the game can hide (mask at actor `+0x94`) |
| 2 | Skeleton, 16 bytes a bone |
| 3 | Texture records, 12 bytes: u32 texture, u32 texture, u16 width, u16 height |
| 4 | Normals, X and Y as s8 pairs, one 0x40-byte block per vertex batch |
| 5 | Second set of display list pointers (31 models): one or two untextured materials, same triangles where compared |
| 6 | One u16, unknown (`0FFF` for the player model) |

A bone is `u8 parent` (`FF` = root), `u8 index`, `u8 index`, `u8 0`, then three floats: the position relative
to the parent. There is no stored rotation. Adding the offsets down the tree gives the pose the models were
built in, and all of them stand assembled in it. One model (116) stores its bones out of index order.
Vertices are local to one bone; a triangle that spans a joint uses vertices loaded under two matrices.
Matrix `n` is at `0x03000000 + n * 0x40`.

Models 11 and 72 are empty slots: one bone and a list with only an end command.

### Textures chosen at run time

Lists refer to segments 6, 7, A and B for images that change: 6 and 7 are the eyes, or the eyelid shapes on
models that have separate pupils; A and B are the pupils. The first chunk of the character's entry in
section 17 gives the starting texture record of each: byte `+8` (segment 6), `+0xB` (7), `+0x3B` (A) and `+0x3C` (B).
`+8` and `+0xB` start two runs of three, for open to closed. See US `0x1502F01C` and `0x1507E5C8`.
When the named record does not fit the palette offset in the list, the tool takes the first fitting record
that no list names directly. That is a guess, but it gives sensible results (for example the weasel's shirt).

## Props and objects (sections 3 and 9)

Three layouts, told apart by the number of chunks:

| Chunks | Layout |
|---|---|
| 5 | Display list, normals, one u32 per triangle (values such as 1 and 5; probably surface types), two that are always empty. Vertices at `0x28` |
| 3 | Display list pointers, skeleton, normals. Vertices at `0x18` |
| 4 | Birds, butterflies and fish: two identical vertex copies, a material list, a triangle list |

Two four-chunk entries (US 174 and 182) have no triangle list, and 174 no material list either. The tool uses the
lists of the nearest earlier entry with as many vertices. This is inferred, but the bird and fish come out right.

US 432 to 452, debug 430 to 450 and ECTS 377 to 391 are not models. They look like 16-byte (type, x, y, z) points.
The tool counts them as `not_models`.

## Levels (section 4)

The outer list has 4 fixed chunks (0 is the main geometry; 1 to 3 are optional) and then one chunk for each loose piece
of scenery. Each chunk has the five-chunk layout above, with vertices already in level coordinates, so the tool merges
them into one mesh. Levels 5, 8, 32 and 37 are the same small striped floor, used where only a cutscene is staged.

## Display lists

F3DEX2 commands with these differences:

| Command | Meaning |
|---|---|
| `10` to `1F` | Four triangles in 60 bits, twelve 5-bit vertex numbers, from the high bits down. For triangle 1 the third number is split over the two words. Unused ones repeat a vertex |
| `DC38000E` | Address of the normals for the vertex slots, X and Y as s8 pairs indexed by slot. So a vertex has both a colour and a normal |
| `FDxxxxxx` | Low 16 bits of the address are a texture number, unless the top byte names a segment. Nonzero bits 16-23 mean the palette at the end of that texture |
| `DE` to segment 8 | Render-mode presets, below |
| `D7`, level > 0 | Mipmapped texture. The tool always uses the largest level |

Segment 8 points to a table in game data (US `0x80082FC0` translucent, `0x80083140` opaque, more for other passes).
Offset / `0x40` picks the cycle type and palette mode; bits 4-5 pick opaque, cutout, decal or a second opaque mode.

The neutral colour registers (US `0x1502D388`) are primitive 0,0,0,0 and environment 0,0,0,255. Many
combiners are (shade - environment) * texture + primitive, so other defaults give washed out or black models.

Image loads mostly have a line step of 0, so odd rows are stored with their 32-bit halves swapped. The tool loads a
4 KB texture memory the way the hardware does, which covers mipmaps, palettes and 32-bit textures alike.

A few lists do not match the texture they name. Prop 38 (windmill sails) loads 16-bit pixels from a texture that is now 8-bit with a
palette, in all four builds; the tool reads it as 8-bit. Object 167 has the same problem and still shows noise on one side.

## Exported files

`models/<kind>/<id>/<id>.obj` and `.mtl`, with shared images in `models/textures/` named `<texture number>-<checksum>.png`.

- The combiner is applied to the image with white shade, and mirrored tiles are unfolded, so names can repeat a texture number.
- `v` lines carry the vertex colour as three extra values. Not every program reads them; without them models look flat.
- Sphere-mapped (shiny) surfaces get fixed coordinates from the normals.
- A tile clamped on one axis only is exported as repeating.
- `models/index.json` lists triangles, bones, texture records and notes for each model. A "run-time texture segment" note marks a
  surface whose image the game picks in code, mostly water and screens; it is drawn plain.

Previews use a simple light on models that enable lighting. Levels are seen from above with back faces removed.

## Counts

| Build | Characters | Props | Levels | Objects | Not models |
|---|---|---|---|---|---|
| US, EU | 181 + 2 empty | 77 | 59 | 462 | 21 |
| Debug | 182 + 2 empty | 84 | 60 | 460 | 21 |
| ECTS | 181 + 1 empty | 75 | 69 | 407 | 15 |

## Characters in each level (section 14)

Section 14 (15 in ECTS) has one list for each level, made of 48-byte records. In all four builds every list is a
whole number of records, and every model number is either valid or 255.

| Byte | Meaning |
|---|---|
| 4 | Character model number; 255 for none |
| 6 to 11 | Position, three 16-bit values. Only the height, at byte 8, was tested by changing it |
| 40 | Actor number that cutscenes use for this character |

Actor 1 is always the player. Byte 40 is our reading: it fits the dialogue in every scene checked. The
other bytes have not been worked out. The US and EU lists place the same models.

[Character Models](../wiki/github/Character-Models.md) uses these lists to say what each number is and where it appears.

## Models only in the prototypes

Found by comparing vertex positions, not textures. Numbers are the prototype's own. The level names come from the debug build,
which marks removed levels with a double underscore.

| Kind | Build | Number | What it shows |
|---|---|---|---|
| Characters | ECTS | 11 | Blue mouse. The slot is empty in the debug and retail builds. Model 179 has most of the same shape |
| | ECTS | 42 | Green imp from model 41, out of its armour |
| | ECTS | 47 | Biplane with a pilot, no textures. Retail uses 47 for a bone crossbow |
| | ECTS | 67 | Dogfish-like head in a pink bonnet with a dummy. Retail uses 67 for a gust of air |
| | ECTS | 85, 98 | Winch with a grab; purple hoverboard |
| | ECTS, debug | 104 | Caveman body without a head |
| | ECTS | 9 | Mossy version of the round lid |
| Props | ECTS, debug | 28 to 35 | Eight jungle plants |
| | ECTS | 80 | Gas canister with two hoses |
| Objects | ECTS | 25, 26, 27, 35 | Blue and orange carton, two blue lumps, green bottle |
| | ECTS | 64, 89, 90, 257 | Canister with hoses, two flags, hanging platform |
| Levels | ECTS | 3, 9, 13, 15 | `W2_MOLEHOLE`, `HITS_TEST`, `W2_WARZONE`, `W2_MISSILE_SILO`: rough shapes or a plain floor |
| | ECTS | 17, 21, 22, 31 | `W1_DOG_FISH_NURSERY`, `W3_ED_TEST`, `MARK_TEST`, `PRESENT_CUTSCENE`: a maze, a stone hall, two plain floors |
| | ECTS | 62 | `WMP_HAUNTED_HOUSE`, a full level close to 60 |
| | ECTS, debug | 42 | `WMP_ARENA`, an eight-sided room |

Section 1 in ECTS ends at 181, so retail 182 to 186 (the band, among others) came later.
