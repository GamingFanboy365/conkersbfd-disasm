# ROM layout and memory map

All offsets below were worked out from the ROMs. The exact values per build are in
[`config/builds.json`](../config/builds.json); the examples here are the US retail build.

## Segments

| Segment | Linked at | US ROM | Notes |
|---|---|---|---|
| Boot | `0x80001000` | `0x1000` to `0x2D4B0` | ROM offset + `0x80000000`. libultra, pager, inflate |
| Game code | `0x15000000` | pages after `0x42450` | Virtual memory, see below |
| Game data | `0x80082B20` | `0x188328` | One compressed block |
| Debugger | `0x16000000` | `0x19EA88` | Uncompressed, present in every build |
| Textures | none | `0x1A37E0` | 7,762 indexed entries |
| Asset archive | none | `0xAB1950` | Nested tables |

The entry code also maps the boot segment at `0x10000000` with a TLB entry and jumps to `0x10001050`.

## Demand-paged game code

About 2 MB of game code runs from a virtual address range backed by a small pool of RAM pages.

1. Code is split into 4 KB pages, each compressed separately.
2. Touching a page that is not resident raises a TLB miss (US handler `0x80005C2C`).
3. The handler takes a free page, finds the compressed page in ROM, copies it in, inflates it, flushes
   the caches and writes the TLB entry.

The page table (US ROM `0x42450`, 507 pages) starts with the offset of the compressed game data. The
other entries are page offsets relative to the table, XORed with `0x8039CCCA`. Retail and debug builds all
work this way. The ECTS build stores its game code uncompressed and unpaged at ROM `0x21A30`.

## Compression

Every compressed block is a big-endian `u32` uncompressed size, then a raw deflate stream with no zlib
header.

## Textures

Texture data has no per-entry pointer. The game data holds a `u16` table of stored sizes, and a texture's
ROM address is the base plus the sum of all sizes before it (US function `0x1510D374`).

## Asset archive

A table is a list of `(u32 offset, u32 size | flags)` pairs. Offsets are relative to the table, and the
first offset also gives the table's length.

| Flag | Meaning |
|---|---|
| `0x10000000` | Compressed |
| `0x80000000` | Last entry |

Entries can be tables themselves. The top level has 30 sections in retail, 31 in debug and 32 in ECTS.

## Skies

An array of pointers (US `0x800891BC`, 7 skies) leads to five `u32` texture indices per sky: four sides and
the top. Each face is 72 consecutive 64x32 textures, stored as 6 columns of 12. A level's header has its
sky mode in byte 8 (4 = cube sky) and its sky number in byte 9.
