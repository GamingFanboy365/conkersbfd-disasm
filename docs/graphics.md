# Graphics

How the game's display lists work: which microcodes it uses, what each command means and how pictures move between memory and the screen. Addresses are for the USA
build. The knowledge comes from the code that builds the lists, from the microcodes' own instructions and from 234 display lists saved from the running game. The
vertex and lighting parts were checked by running the microcode on saved lists and comparing every vertex. Things that were only read from code are marked.

## Microcodes

The table at `0x80084078` has eight entries of four words: start and end of the text, start and end of the data. Add `0x2D4B0` for the place in the ROM. All call
themselves "fifo 2.08" and are F3DEX2 with changes by the developer.

| Entry | Name in the data | |
| --- | --- | --- |
| 0 | F3DEX.NoN | normal |
| 1 | F3DEXBS.NoN | other light mixing |
| 2, 3 | F3DEX, F3DEXBS | the same with near clipping |
| 4 | F3DEXBG.NoN | for level geometry |
| 5 | F3DEXBGBS.NoN | |
| 6, 7 | F3DEXBG, F3DEXBGBS | the same with near clipping |

`gfx_load_microcode` picks two entries by level header byte +0x2B. A value of 2 or more stands for entry value - 2 only. If `0x800BEB98` is 1, 2 is added, which
gives the versions with near clipping. The chosen entry is the normal microcode; the one 4 further is the BG microcode. The byte is 1 in levels 14, 38 and 52, 2 in level 58
and 0 in all others.

A task starts with the BG microcode. The list changes to the normal one after the level geometry with `E1` (address of the data) and `DD` (address of the text), and
can change back. The versions with and without near clipping differ only in which sides of the view are clipped.

## Vertices

A vertex is 16 bytes:

| Offset | Meaning |
| --- | --- |
| 0, 2, 4 | x, y, z |
| 6 | flag; negative (high bit set) means the vertex keeps its colour when lighting is on |
| 7 | z of the normal, signed byte (the same halfword as the flag) |
| 8, 10 | texture position s, t in 1/32 texel |
| 12 to 15 | red, green, blue, alpha |

Unlike in the standard format a vertex can have a colour and a normal. x and y of the normals are in a table of their own, two signed bytes for each place in the
vertex buffer, which command `DC38000E` loads. The BG microcodes take the normal for reflections from the colour bytes.

## Commands

`w0` is the first word, `w1` the second. Addresses are segmented: bits 24 to 27 choose one of 16 bases.

| Command | Meaning |
| --- | --- |
| `01` | load vertices: count in bits 12 to 19, bits 1 to 7 the number after the last place written, address in w1. The buffer has 32 places that `1n` can name; no list uses more |
| `02` | change one vertex; only `0214` is used, which sets s and t |
| `03` | leave this list if vertices a to b are all outside one side of the view; known from the microcode, in no saved list |
| `05`, `06` | one or two triangles, vertex numbers times 2 in bytes |
| `10` to `1F` | four triangles, see below |
| `D7` | texture on or off, first tile (bits 8 to 10), number of mipmap levels less one (bits 11 to 13), scale of s and t |
| `D8` | drop matrices: bytes / 64 |
| `D9` | geometry mode = (mode and w0) or w1 |
| `DA` | matrix, see below |
| `DB` | set a word, see below |
| `DC` | set a block, see below |
| `DD`, `E1`, `F1` | load a microcode; `E1` and `F1` also carry the texture position of a rectangle |
| `DE`, `DF` | call or jump to a list (bits 16 to 23 not 0: jump), end |
| `E2`, `E3`, `EF` | other mode: some bits of the low word, of the high word, both words |
| `E4` | textured rectangle |
| `E6` to `E9` | wait commands |
| `EC` | colour conversion constants, only K4 and K5 matter |
| `ED` | scissor |
| `EE` | depth for rectangles and flat drawing |
| `F0`, `F3`, `F4` | load a palette, a block, a tile |
| `F2`, `F5` | size of a tile, format of a tile |
| `F6` | filled rectangle |
| `F7` to `FC` | fill, fog, blend, primitive and environment colour, combiner |
| `FD`, `FE`, `FF` | texture, depth and colour image |

`04`, `07`, `E5` and `08` are in no saved list.

### Four triangles

The low 60 bits of a command `10` to `1F` hold twelve vertex numbers of 5 bits, the highest first. The third number of the first triangle is split: three
bits at the end of the first group in w0, two at the top of w1.

| Triangle | w0 bits | w1 bits |
| --- | --- | --- |
| 1 | 23-27, 18-22, 15-17 (upper three bits of the third) | 30-31 (lower two bits) |
| 2 | 10-14, 5-9, 0-4 | |
| 3 | | 25-29, 20-24, 15-19 |
| 4 | | 10-14, 5-9, 0-4 |

A triangle that names the same vertex twice is not drawn. The game uses this to fill up a command.

### Matrices

The low byte of w0: bit 0 clear = push first, bit 1 set = load (else multiply), bit 2 set = projection. The game uses `DA380003` (load), `DA380007` (load the
projection) and `DA380005` (multiply the projection). The camera is part of the projection matrix, so vertices are never in eye space until the microcode
works that out for the lights.

### Words (`DB`)

Bits 16 to 23 choose what, the low halfword where.

| | Meaning |
| --- | --- |
| `DB02` | number of lights times `0x30`, without the ambient light |
| `DB04` | clip ratio |
| `DB06` | segment base, segment times 4 |
| `DB08` | fog: factor and offset, two halfwords |
| `DB0E` | scale for the perspective division |
| `DB10` | twelve words to get from clip space back to eye space, only in this game |

`DB10` fills `0x30` bytes: whole parts, fractions and offsets, four halfwords each and each four twice. For x, y and z: eye = (clip + offset) * scale.

### Blocks (`DC`)

Bits 19 to 23 give the length (times 8, plus 8), bits 8 to 15 the place (times 8), the low byte what.

| | Meaning |
| --- | --- |
| `08` | viewport: four halfwords scale, four halfwords place, x and y in quarter pixels |
| `0A` | lights, `0x30` bytes each: place 0 and `0x30` the two vectors for reflections, from `0x60` the lights, after the last one the ambient light |
| `0E` | x and y of the normals, 64 bytes |

The z part of the viewport is not the same everywhere: 511 is normal, and 507 or 504 moves flat things such as shadows closer to the camera, so they win
against the floor they lie on.

## Lights

| Offset | Meaning |
| --- | --- |
| +0 | red, green, blue |
| +4 | the same again |
| +8 | direction, three signed bytes |
| +0xC | strength of a point light |
| +0x20 | place in eye space, three halfwords |

The last light before the ambient one is a direction light. The others are point lights. A point light with strength b at distance d adds its colour times
min(1, 2048 * b / d²). With geometry mode bit `0x400000` that is also multiplied by the cosine between the normal and the light's direction bytes.

| Microcode | Colour of a vertex |
| --- | --- |
| normal | (ambient + direction light + point lights) * vertex colour |
| BG | (ambient + point lights) * vertex colour; no direction light |
| BS | (ambient + direction light) * vertex colour + point lights; with bit `0x400000` as normal |
| BGBS | ambient * vertex colour + point lights |

The sum in brackets is cut at 255 before it is multiplied, so light never makes a vertex brighter than its own colour in the first two. Alpha is the vertex alpha, or the
fog value when fog is on. Directions are turned with whole numbers only, so with a very small matrix the direction light and reflections fade out.

## Geometry mode

| Bit | Meaning |
| --- | --- |
| `1` | depth |
| `4` | shading |
| `0x200`, `0x400` | leave out front, back sides |
| `0x10000` | fog in the vertex alpha |
| `0x20000` | lighting |
| `0x40000`, `0x80000` | reflections, the second with the other curve |
| `0x200000` | smooth shading |
| `0x400000` | point lights look at their direction bytes, only in this game |

## Drawing modes

- **Tint**: in many modes the first blender cycle mixes the pixel with the fog colour by the fog colour's alpha, the same for the whole picture. It is not
  distance fog.
- **Cut-out textures** use "coverage times alpha" and not the alpha compare.
- **Mipmaps**: the combiner mixes two levels as (T1 - T0) * level + T0.
- **Detail texture**: texture detail mode 2 with `D7002002` or similar. The first tile is a finer texture for close views. Its share gets smaller with
  distance; the primitive colour command's minimum level (`0x12`) sets the least share of the normal texture.

## Colour images

| Address | Size | Use |
| --- | --- | --- |
| `0x803D6300`, `0x803B7600` | 292 by 216, 16 bits | the two pictures, table `0x8002AAE8`, current one `0x800BE9C0` |
| `0x800E9D80` | 292 by 216, 16 bits | depth, pointer `0x800BE9C4`; cleared by filling it as a colour image with `FFFCFFFC` |
| `0x800DE080` | 64 by 64, 8 bits | shadow of a character |
| on the heap | 292 by 1, 16 bits | copied depth |
| on the heap | 292 by 216, 16 bits | old picture for the motion blur |

- **Shadows**: the image is filled with `FF`, the character is drawn in black, then two rectangles read the same image to blur it. After that it is a texture on a mesh
  of the floor and the walls around. The next character uses the image again.
- **Depth row**: `gfx_copy_depth_row` copies one row of the depth image to the heap with a rectangle in copy mode, where the processor reads it. With four players there is one
  for each camera, `0x260` bytes apart. `gfx_copy_pixel_colour_depth` copies 4 by 1 pixels of colour and depth (read from code).
- **Motion blur**: `motion_blur_draw` draws the kept picture over the new one with an alpha, four lines at a time, then copies the result back to the heap in tiles of 128 by
  16.
- **Pause**: the first paused frame copies the picture that was shown last into the memory of the depth image. For four frames `frame_blur_step` blurs it with the processor. Until
  the pause ends it is drawn from there, so depth is not used on the pause screen.
- **Textures that are not loaded yet**: segment 8 then points to `0x800832C0`, a list that sets one drawing mode and ends, so no texture is loaded and the
  triangles use what is left in texture memory. Seen in the first frame after a jump to level 5.
- **Effects by the processor**: some effects read and write the finished picture in memory just before it is shown, for example `framebuffer_grey_effect`.

`display_list_clip_side` and the functions after it copy level geometry lists and leave out triangles that are not seen. They keep whole 8-byte commands in one
register, so a conversion of this code to 32 bits must keep both halves.
