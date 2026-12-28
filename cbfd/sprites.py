"""Images the game builds from several textures: menu lettering, logos, animations, plants, fonts.

See docs/sprites.md for the structures and for which layouts are hand-made."""
import json
import struct
import zlib
from collections import Counter, defaultdict

import numpy as np

from . import textures as T
from .png import write_png

FONT_CHARS = b"0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"
DEBUG_FONT = (64, 120)

# Hand-made layouts, keyed by US texture index: rows of tiles from top to bottom. No table was found for
# these; most are placed by level geometry. Other builds are matched by the CRC-32 of each tile's data.
R = range
LAYOUTS = {
    "count_conkula_slab": [[237, 238]],
    "federal_reserve": [[2229, 2230], [2231, 2232]],
    "blackboard": [R(131, 135), R(135, 139), R(139, 143)],
    "blueprint_1": [[1058, 1059], [1060, 1061]],
    "blueprint_2": [[1062, 1063], [1064, 1065]],
    "map_1": [[3592, 3593], [3594, 3595]],
    "map_2": [[3596, 3597], [3598, 3599]],
    "newspaper": [[3403, 3404], [3405, 3406], [3407, 3408]],
    "users_guide_cover": [[7741, 7742], [7743, 7744]],
    "users_guide_pages": [[7738, 7739, 7740], [7745, 7746, 7747]],
    "plate_painting": [[415, 416], [417, 418]],
    "paris_backdrop": [[2638, 2639, 2640]],
    "torpedo": [R(2618, 2622)],
    "clamp": [R(2839, 2842)],
    "bath_edge": [R(2810, 2814)],
    "keyhole": [[3476, 3477], [3478, 3479]],
    "screen_frame": [[4010, 4011], [4012, 4013]],
    "floor_ring": [[4792, 4793], [4794, 4795]],
    "camouflage": [R(3498, 3502)],
    "dollar": [[3450, 3451]],
    "paw_light": [[3067, 3068]],
    "runway": [[4800, 4801]],
    "red_cross_1": [[3220, 3221]],
    "red_cross_2": [[3222, 3223]],
    "red_cross_3": [[3227, 3228]],
    "clipboard": [[3229, 3230]],
    "hexagon_door": [[3515, 3516]],
    "taped_cross": [[4226, 4227]],
}
# Drawn on the screen, so stored top row first: name -> (first texture, columns, rows), column-major.
SCREENS = {
    # 32x64 RGBA16 tiles; the sizes in the code that shows them match these grids (docs/sprites.md)
    "nintendo_presents": (2530, 9, 2), "a_rareware_game": (2568, 9, 2), "starring_conker_and_berri": (2586, 8, 3),
    # 32x32 RGBA32 tiles from here on; no user was found for the first two
    "conker_64_face": (2442, 4, 4), "conker_64_title": (2458, 8, 3),
    # headings: the game keeps a list of their first textures but not their widths
    "bats": (1974, 3, 1), "beach": (1977, 3, 1), "chapters": (1994, 3, 1), "game_1": (2011, 3, 1),
    "game_2": (2014, 3, 1), "game_3": (2017, 3, 1), "hay": (2020, 3, 1), "options": (2035, 3, 1),
    "race": (2056, 3, 1), "raptor": (2059, 3, 1), "ug": (2080, 2, 1), "war_1": (2082, 3, 1),
    "war_2": (2089, 3, 1), "windy": (2092, 3, 1), "back": (2097, 2, 1), "heist": (2180, 3, 1),
    "skull": (1980, 2, 2), "nintendo_logo": (2141, 3, 1),       # the logo is 64x64 I8
    "multi": (2188, 3, 1), "paused": (2193, 3, 1), "tank": (2212, 3, 1),
}
SCREEN_TILES = {**dict.fromkeys(("nintendo_presents", "a_rareware_game", "starring_conker_and_berri"),
                                (T.RGBA, 2, 32, 64)), "nintendo_logo": (T.I, 1, 64, 64)}
DIGITS = (2226, 2192, 2219, 2216, 2178, 2177, 2210, 2209, 2176, 2191)
WEASEL = (*R(3163, 3172), 3173, 3174)
# other single images seen to be stored top row first: format -> textures
SINGLE = {
    (T.RGBA, 3, 32, 32): (*DIGITS, *R(2023, 2029), 2038, 2115, 2164, 2165, 2168, 2169, 2183, 2184, 2206, 2207),
    (T.RGBA, 2, 32, 32): WEASEL,
    (T.IA, 1, 64, 32): (2170, 2173, 2174, 2175, 2179, 2200, 2217, 2221, 2223),      # boss and level names
    (T.IA, 1, 32, 32): (2201,), (T.I, 0, 128, 16): (4435,), (T.I, 0, 64, 16): (4498,),
}
TOP_FIRST_SPRITES = {("ects", 2159)}            # descriptors whose frames are top row first
# Frame sequences without a frame count next to their list: name -> frames, each a list of rows
SEQUENCES = {
    "lava": [[[i]] for i in R(333, 340)],
    "tilting_horizon": [[[i]] for i in R(3250, 3259)],
    "steamboat": [[[i]] for i in R(2644, 2647)],
    "conker_sign": [[[i]] for i in (*R(4697, 4703), 4704, 4706, 4708, 4710)],
    "dangling_arms": [[[i]] for i in R(4711, 4714)],
    "round_lamp": [[[i, i + 1]] for i in (2968, 2970, 2973, 2975, 2977, 2979)],
    "wireframe_monitor": [[[i + 1, i + 3], [i, i + 2]] for i in R(4436, 4496, 4)],
    "digits": [[[i]] for i in DIGITS],
    "weasel": [[[i]] for i in WEASEL],
}
# The monitor picture is an 88x88 I8 image cut into four tiles
MONITOR = (((64, 64), (24, 64)), ((64, 24), (24, 24)))
# CRC-32 of the tiles above, as runs: first US index, then one value per texture
CRC = {}
for _line in """
131 8fe2c277 c40d10f6 962e26d1 d3357bc2 5e177886 6d0d6dd2 7e61cd9f dbec7ff5 21401764 70a5303c b5cd06c4 ce02001d
237 0e1c12bc c247e553
333 b2e37704 dac46142 5c672686 c4f9db6f da8afa94 0b2ff4fb 9439dbbf
415 e777070b 3138535c f98e9bcc 6b8cafad
1058 698fb89b 957d78a0 26241f8d 55b57618 2ab4e5e5 e42c1eb4 8c77fa92 491e242a
1974 e5abdde9 2252118d 5213a07c 5b865c18 1ba3b427 cc404732 ca5d78e2 87b257fd 62a8da26 f7cb9382
1994 9252084a 37519290 f84755d9
2011 77dc56d0 770bfc36 ecf12931 c4860f80 d4616008 ff32f8ff b7cec82e 5e2165c5 3d8bc378 97a11f39 793f0b2a 244bb12c \
  8606bb0f 85a9e085 0555b270 d67e82b3 2d5263a4 a4b29997
2035 5a9aa4df 2273e507 3e8f2f66 aaa3a53f
2056 4ac8372d a288dfcf 77c2a4b0 a8ef0393 a2f730a3 a0f533cc
2080 0927d7dc 1a7d4ae7 00f336b4 d9b1a418 c21a5d0f
2089 6cbd9cfd 00a8c86d ce518bd4 19e863d3 1e21837c 47bf583f
2097 81799843 c296737d
2115 9ccded9d
2141 c41a7323 3a439178 541bedc8
2164 a6d09dca 95bd6296
2168 dcf19ebf 48284200 d267599b
2173 aaa8a87b a7732fcb 316a5410 419ba85f 6ec6fe3b ae8f5248 b44f0bf1 52b4c0ba 14e24263 c0c87bdb 5d115ca9 28f02555
2188 ef7067ca c9bd5fb0 a75ede22 e5aa7677 55672a79 041be138 3088ae79 120c0080
2200 09bc179c 422f445a
2206 e5b95864 3a6c433b
2209 ed333f16 62a09ffa
2212 4e8af2b3 284e41d9 7b22e0a3
2216 01d3ee3e 8c6526f6
2219 d914c2f5
2221 dd73cf3e
2223 e691dab6
2226 537acbf6
2229 96dbf6be 37a385e4 32fc8012 7f33ab90
2442 a117df7f c2f57010 d2674718 cd5ca8a7 ef9d8c99 1b97b00b 5ba1303a 498e612f 657474db 44052a3e 22fa1752 41db7d1c \
  cd440d70 610fa19b e11f3c14 0fe6eda2 b3ae69eb 6c7f3867 2eb7e7b4 29070376 defcedfb 99c53cf6 d52c1617 7ff22c27 \
  018258dd b6ba1ce1 9a0df54b c63485c8 c71c0011 fb45284e 0a3c5c84 c71c0011 9045e56a 386b1734 f50da5ba 9e33fe86 \
  7c728d1d 570daf2e c02be881 7ad90d2d
2530 1db59c50 7c98735a 35cf4fef 4463fc54 e12b74a4 a08578fb 9662b8d4 4f06d3d5 baebb4c3 3649e902 1b3e9795 ac3912b9 \
  ebd797e2 b70245aa d35c6092 9a8049bf ea9032c7 9ae955b8
2568 fb0145af ed5a6bf9 6a8695c7 4bcb4b27 0687ca99 2a4c2ccd d6948aab 6a6e8b11 5e2723b3 58129f48 e5306ddc 804d96b6 \
  8a1904c1 6d1af5df 17bba013 058bb9cc 8e7cd30a cb0f2ec2 6ea1f60a 2c0a2008 ec247fb1 f6888ccb 10e63035 455fe58a \
  3c810923 a1a2f342 101fe215 47b03aa6 4a7bf0bf ab605032 70887772 748d4f1c 88dd2b3c 93a55b26 153246c4 d33959ec \
  4065e9ef 60909220 72f186ca 30b9f015 1a90af49 ec247fb1
2618 a945c8a1 9b55e8fc 0a602c2c 4500ccf1
2638 53e8a00e 67feeeb2 c2a4e4f9
2644 80f77190 c4f0d8d4 6537af37
2810 c06ca9d1 085a007e be28b127 11a38091
2839 0ddbbcf9 d3f9a962 a39e37e9
2968 1aa61003 da478044 e7660839 796ddbe5
2973 2b49dc3b 8b745a06 cada845d 1ff6a226 b81497e4 827aae39 3e5b005d f4e39660
3067 d6777191 7424bdbf
3163 59519e81 c748754b 35cae716 fff6e7c4 3dc6e5c7 2470426e 4e28f490 387b3b35 742d3925
3173 0179b635 9ec60d85
3220 d06f1e38 cd1f85ca 512ee86b b0192ec4
3227 d57af0d1 10a566d3 f1e60388 7acf933f
3250 07232887 4108224d 23281eac db2ffde4 d7f38831 93220eed 71071359 ee9e96ae 2293fe1c
3403 112821a9 0db6fb65 5ad39f3e 9918a531 febec5a8 a4061b0d
3450 4fcb27ec 9fd40a89
3476 2af2d1d2 764b15f0 b2283949 d4f6d1ef
3498 197a6c0f 502e5f78 9359899d d556b485
3515 0ee81d1b 63a44f25
3592 e2d0541a 8abe65f2 6a41b448 dbb1476f 43389f63 8dbb4c66 0a00def3 434f89ae
4010 ade303cd c53b730d 5206ec1f d54e46b2
4226 cdda9833 5d79d10b
4435 fea998fb c2ffeaa5 c1b7430c 9942193c 27924aa9 8f24eaae d8ea5759 9942193c 27924aa9 d8e3047f 609936e8 9942193c \
  27924aa9 0938be12 f92e8a0c 9942193c 27924aa9 8051210b 50035e0d 9942193c 27924aa9 52890e2c a231a934 9942193c \
  27924aa9 7bd0925a ab2d6a81 9942193c 27924aa9 aed0c96f 532e6376 9942193c 27924aa9 be2adb35 23ea9206 a89290a2 \
  ba17042c 5bf6cd7d 18839c70 afdf1ad2 5c2dc8c7 efe1bf0d a763aaba 5d4ace45 943cb06c 8a5cd30b 9620fd4f d5c1c7d9 \
  b86e5357 610977c2 504095be 75e2f54d d1528041 a723448a 86eab646 7d257423 d60c4e47 6cb103cd 7c4b145b 9942193c \
  27924aa9
4498 1f1ad141
4697 7d44e6ba 90e67fed 370859ed 0300d469 5c8d6e01 d682ccf4
4704 b39ac648
4706 d1c9aa2c
4708 4f454727
4710 9fb70572 11774545 f6579c60 74d16d80
4792 6fb9ebdc 03f59c89 b2046f6e 454f03cd
4800 28d15b0f 6f942b43
7738 941e5360 910f92ec da4b9519 4eedf543 b3224ab1 b5b595f7 b9d77d76 2b9f3c20 45f52551 4b73b131
""".strip().split("\n"):
    _first, *_values = _line.split()
    CRC.update((int(_first) + k, int(v, 16)) for k, v in enumerate(_values))


# -- structures in the game data ---------------------------------------------
def menu_tile(state):
    size = 16 if state == 2 else 32
    return T.RGBA, 3, size, size


def menu_table(rom):
    """[(address, columns, rows, alpha, state, first texture)]: 8-byte entries.

    Tiles are RGBA32, 32x32, or 16x16 when state is 2."""
    g, base, count = rom.gdata, rom.info["game_data_ram"], rom.info["textures"]
    best, run = [], []
    for start in (0, 4):
        run = []
        for o in range(start, len(g) - 7, 8):
            c, r, a, s, i = struct.unpack_from(">4BI", g, o)
            if 1 <= c <= 8 and 1 <= r <= 8 and s < 4 and 0 < i <= count - c * r and a:
                run.append((base + o, c, r, a, s, i))
            else:
                best, run = max(best, run, key=len), []
        best = max(best, run, key=len)
    return best if len(best) >= 20 else []


def screen_grids(rom):
    """{(sprite, columns, rows)} from the calls of the game's tiled-image routine.

    The routine is recognised by its arguments: a1 = sprite descriptor, a2/a3 = position,
    stack+0x10/0x14 = columns/rows."""
    if hasattr(rom, "_grids"):
        return rom._grids
    table = {s.address: s for s in T.sprite_table(rom)}
    words = np.frombuffer(rom.code, ">u4", len(rom.code) // 4)
    high = {(a + 0x8000) >> 16 for a in table}
    near = set()
    for i in np.nonzero((words & 0xFFE00000 == 0x3C000000) & np.isin(words & 0xFFFF, list(high)))[0]:
        near.update(range(i - 24, i + 48))
    found, reg, stack, last = defaultdict(set), {}, {}, -2
    for i in sorted(k for k in near if 0 <= k < len(words) - 1):
        if i != last + 1:
            reg, stack = {0: 0}, {}
        last = i
        w = int(words[i])
        if w >> 26 == 3:
            _step(int(words[i + 1]), reg, stack)
            s, c, r = table.get(reg.get(5)), stack.get(16), stack.get(20)
            if s and c and r and 0 < c <= 16 and 0 < r <= 16 and 0 < reg.get(6, 1) < 640:
                found[w].add((s, c, r))
            reg = {k: v for k, v in reg.items() if k == 0 or 16 <= k < 24}
        else:
            _step(w, reg, stack)
    calls = max(found.values(), key=len, default=set())
    # one descriptor is a template whose texture is patched in from the menu table: it has several shapes
    shapes = Counter(s for s, _, _ in calls)
    rom._grids = {g for g in calls if shapes[g[0]] == 1}
    return rom._grids


def _step(w, reg, stack):
    """Track constants through one MIPS instruction."""
    op, rs, rt, imm = w >> 26, w >> 21 & 31, w >> 16 & 31, (w & 0xFFFF ^ 0x8000) - 0x8000
    if op == 15:
        reg[rt] = (w & 0xFFFF) << 16
    elif op == 9 and rs in reg:
        reg[rt] = reg[rs] + imm & 0xFFFFFFFF
    elif op == 43 and rs == 29:
        stack[imm] = reg.get(rt)
    elif op == 0 and w & 63 in (0x21, 0x25) and w:
        a, b = reg.get(rs), reg.get(rt)
        reg[w >> 11 & 31] = a + b if a is not None and b is not None else None
        if reg[w >> 11 & 31] is None:
            del reg[w >> 11 & 31]
    elif op == 0:
        reg.pop(w >> 11 & 31, None)
    elif op in range(8, 15) or op >= 32 and op < 40:
        reg.pop(rt, None)
    reg[0] = 0


def surface_animations(rom):
    """[(address, frames)], one per frame list, from the table of animated level surfaces.

    12-byte records: pointer to u32 texture indices; u8 frames, level (255 = any?), surface, speed; u32 flag << 24."""
    g, base, count = rom.gdata, rom.info["game_data_ram"], rom.info["textures"]

    def record(o):
        p, n, level, surface, speed, flag = struct.unpack_from(">I4BI", g, o)
        if not (base <= p <= base + len(g) - 4 * n and not p & 3 and 2 <= n <= 64 and level and surface and speed):
            return None
        frames = struct.unpack_from(f">{n}I", g, p - base)
        return frames if flag in (0, 1 << 24) and all(0 < i < count for i in frames) else None

    best = []
    for start in range(0, 12, 4):
        run = []
        for o in range(start, len(g) - 11, 12):
            frames = record(o)
            run = run + [(base + o, frames)] if frames else []
            best = max(best, run, key=len)
    seen = {}
    for a, frames in best:
        seen.setdefault(frames, a)
    return [(a, frames) for frames, a in seen.items()] if len(best) > 4 else []


def screen_tiles(rom):
    """{texture index: (fmt, siz, width, height)} of tiles drawn on the screen (stored top row first)."""
    if hasattr(rom, "_screen_tiles"):
        return rom._screen_tiles
    out = {}
    for _, c, r, _, state, first in menu_table(rom):
        out.update(dict.fromkeys(range(first, first + c * r), menu_tile(state)))
    for s, c, r in screen_grids(rom):
        out.update(dict.fromkeys(range(s.frames[0], s.frames[0] + c * r), (s.fmt, s.siz, s.width, s.height)))
    plain = (T.RGBA, 3, 32, 32)
    groups = [(SCREEN_TILES.get(n, plain), range(f, f + c * r)) for n, (f, c, r) in SCREENS.items()]
    for fmt, indices in groups + [(fmt, [i]) for fmt, indices in SINGLE.items() for i in indices]:
        for row in match(rom, [indices]) or ():
            for i in row:
                out.setdefault(i, fmt)
    for s in T.sprite_table(rom):
        if (rom.build, s.frames[0]) in TOP_FIRST_SPRITES:
            out.update(dict.fromkeys(s.frames, s[4:] + (s.width, s.height)))
    for first in T.spare_faces(rom):
        out.update(dict.fromkeys(range(first, first + T.SKY_COLUMNS * T.SKY_ROWS), (T.CI, 1, 32, 32)))
    rom._screen_tiles = {i: f for i, f in out.items() if T.image_size(*f) <= len(rom.texture(i) or b"")}
    return rom._screen_tiles


# -- matching hand-made layouts to a build -----------------------------------
def match(rom, rows):
    """Translate rows of US texture indices to this build by content; None if a tile is missing."""
    if not hasattr(rom, "_by_crc"):
        rom._by_crc = defaultdict(list)
        for i in range(rom.info["textures"]):
            data = rom.texture(i)
            if data:
                rom._by_crc[zlib.crc32(data)].append(i)
    out, near = [], None
    for row in rows:
        new = []
        for i in row:
            found = rom._by_crc.get(CRC.get(i))
            if not found:
                return None
            near = min(found, key=lambda k: abs(k - (i if near is None else near + 1)))
            new.append(near)
        out.append(new)
    return out


# -- images -------------------------------------------------------------------
def tile(rom, index, fmt=None, top_down=False):
    """(h, w, 4) array, top row first."""
    if fmt is None:
        im = T.texture_image(rom, index)
        if not im:
            raise ValueError(f"texture {index} cannot be decoded")
        return np.frombuffer(im[2], np.uint8).reshape(im[1], im[0], 4)
    f, s, w, h = fmt
    data = rom.texture(index)
    if len(data) < T.image_size(f, s, w, h):
        raise ValueError(f"texture {index} is too small")
    pal = T.rgba16(data[-(32 << 4 * s):]) if f == T.CI else None
    a = np.frombuffer(T.decode(data, f, s, w, h, pal), np.uint8).reshape(h, w, 4)
    return a if top_down else a[::-1]


def join(rows, gap=0):
    """Join rows of arrays; smaller ones are padded with transparent pixels."""
    lines = []
    for row in rows:
        h = max(a.shape[0] for a in row)
        parts = [np.pad(a, ((0, h - a.shape[0]), (0, gap if k < len(row) - 1 else 0), (0, 0)))
                 for k, a in enumerate(row)]
        lines.append(np.concatenate(parts, 1))
    w = max(a.shape[1] for a in lines)
    return np.concatenate([np.pad(a, ((0, 0), (0, w - a.shape[1]), (0, 0))) for a in lines])


def grid(rom, first, cols, rows, fmt):
    """Column-major grid of consecutive screen tiles."""
    return join([[tile(rom, first + c * rows + r, fmt, True) for c in range(cols)] for r in range(rows)])


PLANT_SHAPES = {0xDC0: ((32, 44), (64, 22), (16, 88)), 0xA00: ((32, 32), (16, 64), (64, 16)),
                0xF00: ((48, 32), (32, 48), (64, 24), (24, 64))}


def plant_frame(data, w, h):
    """RGBA16 image then I4 mask, bottom row first. Both are loaded as one block with the image's line
    length, so the word swaps follow the image's lines (2w bytes) through the mask as well."""
    lines = np.frombuffer(data.ljust(-(-len(data) // (w * 2)) * w * 2, b"\0"), np.uint8).reshape(-1, w * 2).copy()
    px = T.decode(T.unswizzle(lines, 2).tobytes(), T.RGBA_MASK, 2, w, h)
    return np.frombuffer(px, np.uint8).reshape(h, w, 4)[::-1]


def plants(rom):
    """Yield (entry, [frames]) for section 0: animated plants, rocks and other ground cover.

    The shape is not in the data; of the shapes that fit the frame size, the smoothest is used."""
    def rough(im):
        a = im.astype(int)
        return np.abs(np.diff(a, axis=0)).mean() + np.abs(np.diff(a, axis=1)).mean()

    for path, _, _, _, data in rom.walk(1 if rom.build == "ects" else 0):
        size = next((n for n in PLANT_SHAPES if len(data) % n == 0), None)
        if size is None:
            yield path[1:], None
            continue
        w, h = min(PLANT_SHAPES[size], key=lambda s: rough(plant_frame(data[:size], *s)))
        yield path[1:], [plant_frame(data[o:o + size], w, h) for o in range(0, len(data), size)]


def font(rom):
    """[(char, x offset, y offset, glyph)] of the game font.

    The first pair of ROM addresses in the game data bounds it. Glyph: u8 width, height, extra advance,
    y offset; u32 record size; then runs: high nibble = intensity, low nibble + 1 = length."""
    g, d = rom.gdata, rom.data
    for o in range(0, 0x1000, 4):
        a, end = struct.unpack_from(">2I", g, o)
        if not 0x1000 < a < end < min(len(d), a + 0x8000):
            continue
        out = []
        while a + 16 <= end:
            w, h, x, y, size = struct.unpack_from(">4BI", d, a)
            px = b"".join(bytes([b & 0xF0]) * ((b & 15) + 1) for b in d[a + 8:a + size])
            if not (0 < w < 64 and 0 < h < 64 and 8 < size < 0x800) or not 0 <= len(px) - w * h < 16:
                out = []
                break
            v = np.frombuffer(px[:w * h], np.uint8).reshape(h, w)
            out.append((x, y, np.stack([np.full_like(v, 255)] * 3 + [v | v >> 4], -1)))
            a += size
        if len(out) > 20:
            t = g.find(FONT_CHARS)
            chars = g[t:t + len(out)] if t >= 0 else b""
            return [(chars[k] if k < len(chars) else 0, *e) for k, e in enumerate(out)]
    return []


def debug_font(rom):
    """The 8x12 debug font: 64x120 I4 in the game data, found through the code that loads it."""
    w = np.frombuffer(rom.code, ">u4", len(rom.code) // 4)
    base = rom.info["game_data_ram"]
    for i in np.nonzero(w & 0xFFE0FFFF == 0x3C00FD90)[0]:
        ops = [int(x) for x in w[i:i + 6]]
        if not any(x >> 26 == 13 and x & 0xFFFF == 0x3F for x in ops):
            continue
        hi = [x for x in ops if x >> 26 == 15 and x & 0xFFF0 == 0x8000]
        lo = [x for x in ops if x >> 26 == 9]
        if hi and lo:
            o = ((hi[0] & 0xFFFF) << 16) + ((lo[0] & 0xFFFF ^ 0x8000) - 0x8000) - base
            if 0 <= o <= len(rom.gdata) - 3840:
                fw, fh = DEBUG_FONT
                return np.frombuffer(T.decode(rom.gdata[o:o + 3840], T.I, 0, fw, fh, None, False),
                                     np.uint8).reshape(fh, fw, 4)
    return None


# -- output ---------------------------------------------------------------------
def extract(rom, out):
    out = out / "sprites"
    counts, index, errors = Counter(), {}, []

    def save(kind, name, make, **info):
        try:
            a = make()
            path = out / kind / f"{name}.png"
            path.parent.mkdir(parents=True, exist_ok=True)
            write_png(path, a.shape[1], a.shape[0], a.tobytes())
            index[f"{kind}/{name}.png"] = info
            counts[kind] += 1
        except (ValueError, IndexError, struct.error) as e:
            counts["failed"] += 1
            errors.append(f"{kind}/{name}: {e}")

    done = set()
    for address, c, r, alpha, state, first in menu_table(rom):
        if (first, c, r) not in done:
            done.add((first, c, r))
            save("menu", f"{first:04}", lambda: grid(rom, first, c, r, menu_tile(state)),
                 table=hex(address), textures=[first, first + c * r - 1], columns=c, rows=r)
    for s, c, r in sorted(screen_grids(rom)):
        first = s.frames[0]
        if c * r > 1 and (first, c, r) not in done:
            save("screen", f"{first:04}", lambda: grid(rom, first, c, r, s[4:] + (s.width, s.height)),
                 descriptor=hex(s.address), textures=[first, first + c * r - 1], columns=c, rows=r)
    for name, (first, c, r) in SCREENS.items():
        t = match(rom, [range(first, first + c * r)])
        if t:
            save("screen", name, lambda: join([[tile(rom, t[0][x * r + y], screen_tiles(rom)[t[0][0]], True)
                                                for x in range(c)] for y in range(r)]), layout="hand-made", textures=t[0])
        else:
            counts["not in this build"] += 1
    done = set()
    for s in T.sprite_table(rom):
        if len(s.frames) > 1 and s[1:] not in done:
            done.add(s[1:])
            save("animation", f"{s.frames[0]:04}_{s.address & 0xFFFFFF:06x}",
                 lambda: join([[tile(rom, i, s[4:] + (s.width, s.height), (rom.build, s.frames[0]) in TOP_FIRST_SPRITES)
                                for i in s.frames]]),
                 descriptor=hex(s.address), textures=s.frames, frame=[s.width, s.height])

    for address, frames in surface_animations(rom):
        save("surface", f"{frames[0]:04}", lambda: join([[tile(rom, i) for i in frames]]),
             record=hex(address), textures=frames)

    def picture(rows, sizes=None):
        return join([[tile(rom, i, (T.I, 1, *sizes[y][x]) if sizes else None) for x, i in enumerate(row)]
                     for y, row in enumerate(rows)])

    for name, rows in LAYOUTS.items():
        t = match(rom, rows)
        if t:
            save("layout", name, lambda: picture(t), layout="hand-made", textures=t)
        else:
            counts["not in this build"] += 1
    for name, frames in SEQUENCES.items():
        t = [match(rom, f) for f in frames]
        if None not in t:
            save("sequence", name, lambda: join([[picture(f, MONITOR if name == "wireframe_monitor" else None) for f in t]]),
                 layout="hand-made", textures=t)
        else:
            counts["not in this build"] += 1
    for path, frames in plants(rom):
        name = "_".join(f"{p:02}" for p in path)
        if frames:
            save("plant", name, lambda: join([frames]), frames=len(frames), frame=[frames[0].shape[1], frames[0].shape[0]])
        else:
            counts["failed"] += 1
            errors.append(f"plant/{name}: unknown frame size")
    glyphs = font(rom)
    if glyphs:
        for k, (ch, x, y, a) in enumerate(glyphs):
            save("font", f"{k:02}_{ch:02x}", lambda: a, character=ch, extra_advance=x, y=y)
        cells = [np.pad(a, ((y, 1), (0, 1), (0, 0))) for _, _, y, a in glyphs]
        save("font", "sheet", lambda: join([cells[k:k + 16] for k in range(0, len(cells), 16)]))
    sheet = debug_font(rom)
    if sheet is not None:
        save("font", "debug", lambda: sheet)
    for what, ok in (("menu table", counts["menu"]), ("surface animations", counts["surface"]), ("game font", glyphs), ("debug font", sheet is not None)):
        if not ok:
            counts["failed"] += 1
            errors.append(f"{what} not found")
    out.mkdir(parents=True, exist_ok=True)
    (out / "index.json").write_text(json.dumps({"images": index, "errors": errors}, indent=1))
    return {"failed": 0, **counts}
