"""Textures: format discovery from display lists, decoding, PNG output and sky stitching.

See docs/textures.md for the formats."""
import json
import struct
from collections import Counter, defaultdict, namedtuple

import numpy as np

from .png import write_png

RGBA, YUV, CI, IA, I, RGBA_MASK = range(6)       # 5 is the game's own: RGBA16 image, then an I4 alpha mask
FMT = ("RGBA", "YUV", "CI", "IA", "I", "RGBA+A4")
PAL256, PAL16 = 0x40, 0x80        # high half of a SETTIMG address: palette at the end of texture N
Use = namedtuple("Use", "fmt siz width height swizzled pal_index pal_ia refs")
IMAGE_TYPES = (0x10, 0x18, 0x50, 0x70, 0x90)
DRAW = {0x05, 0x06, 0x07, 0xDE, 0xDF, *range(0x10, 0x20)}      # 1x packs four triangles
KNOWN_OPS = np.zeros(256, bool)
KNOWN_OPS[[1, 2, 3, *DRAW, *range(0xD6, 0xE5), 0xE6, 0xE7, 0xE8, *range(0xED, 0x100)]] = True


# -- decoding ---------------------------------------------------------------
def rgba16(b):
    p = np.frombuffer(bytes(b), ">u2").astype(np.uint32)
    c = np.stack([p >> 11 & 31, p >> 6 & 31, p >> 1 & 31, (p & 1) * 31], -1)
    return (c << 3 | c >> 2).astype(np.uint8)


def ia16(b):
    p = np.frombuffer(bytes(b), np.uint8).reshape(-1, 2)
    return p[:, [0, 0, 0, 1]].copy()


def stride(siz, width):
    """Bytes per row; rows are padded to 8 bytes (16 for 32-bit)."""
    n = (width << siz) + 1 >> 1
    pad = 15 if siz == 3 else 7
    return n + pad & ~pad


def unswizzle(rows, siz):
    """Undo the odd-row word swap that TMEM expects (32-bit texels swap 8-byte halves)."""
    unit = 8 if siz == 3 else 4
    odd = rows[1::2]
    rows[1::2] = odd.reshape(len(odd), -1, 2, unit)[:, :, ::-1].reshape(odd.shape)
    return rows


def decode(data, fmt, siz, width, height, palette=None, swizzled=True):
    """Decode to RGBA8888 bytes, rows in stored order (the game stores images bottom row first).

    fmt/siz are the RDP codes. Missing data decodes as zero. `palette` is an (n, 4) uint8 array;
    without one, 4/8-bit colour-indexed data is shown as grey."""
    if fmt == RGBA_MASK:
        split = stride(2, width) * height
        out = np.frombuffer(decode(data, RGBA, 2, width, height, None, swizzled), np.uint8).reshape(-1, 4).copy()
        out[:, 3] = np.frombuffer(decode(data[split:], I, 0, width, height, None, swizzled), np.uint8)[::4]
        return out.tobytes()
    rb = stride(siz, width)
    raw = np.frombuffer(bytes(data[:rb * height]).ljust(rb * height, b"\0"), np.uint8)
    rows = raw.reshape(height, rb).copy()
    if swizzled:
        unswizzle(rows, siz)
    if siz == 3:
        out = rows.reshape(height, -1, 4)
    elif siz == 2:
        out = (ia16 if fmt == IA else rgba16)(rows.tobytes()).reshape(height, -1, 4)
    else:
        v = np.stack([rows >> 4, rows & 15], -1).reshape(height, -1) if siz == 0 else rows
        if fmt in (RGBA, CI) and palette is not None:
            pal = np.zeros((256, 4), np.uint8)
            pal[:len(palette)] = palette[:256]
            out = pal[v]
        elif fmt == IA:
            i, a = (v >> 1, v & 1) if siz == 0 else (v >> 4, v & 15)
            i = (i << 5 | i << 2 | i >> 1) if siz == 0 else i * 17
            out = np.stack([i, i, i, a * (255 if siz == 0 else 17)], -1)
        else:                                       # intensity: grey, opaque
            g = v * 17 if siz == 0 else v
            out = np.stack([g, g, g, np.full_like(g, 255)], -1)
    return out[:, :width].astype(np.uint8).tobytes()


def flip(rgba, width):
    """Reverse the row order."""
    return np.frombuffer(bytes(rgba), np.uint8).reshape(-1, width * 4)[::-1].tobytes()


def palette_of(rom, index, colours=256, ia=False):
    """Palette stored at the end of texture `index`."""
    data = rom.texture(index)
    n = colours * 2
    return (ia16 if ia else rgba16)(data[-n:]) if data and len(data) >= n else None


# -- display lists ----------------------------------------------------------
def _scan(data, count, votes, lengths):
    """Follow texture loads in one block of data and vote for (index -> tile format)."""
    n = len(data) // 8
    if not n:
        return
    a = np.frombuffer(data, np.uint8, n * 8).reshape(n, 8)
    hi, idx = a[:, 4].astype(int) << 8 | a[:, 5], a[:, 6].astype(int) << 8 | a[:, 7]
    seg = (a[:, 4] >= 4) & (a[:, 4] <= 7)
    hit = ((a[:, 0] == 0xFD) & np.isin(a[:, 1], IMAGE_TYPES) & (a[:, 2] == 0) & (a[:, 3] == 0)
           & (np.isin(hi, (0, PAL256, PAL16)) & (idx < count) | seg))
    if not hit.any():
        return
    # keep whole runs of plausible commands that contain a texture load
    known = KNOWN_OPS[a[:, 0]]
    run = np.cumsum(~known)
    near = known & np.isin(run, run[hit])
    words = np.frombuffer(data, ">u4", n * 2).reshape(n, 2)
    last, state = -2, None
    for i in np.nonzero(near)[0]:
        if i != last + 1:
            state = {"img": None, "tiles": {}, "loads": {}, "pal": None, "ia": False, "new": False}
        last = i
        w0, w1 = int(words[i, 0]), int(words[i, 1])
        op = w0 >> 24
        if op == 0xFD:
            state["img"] = (w1 >> 16, w1 & 0xFFFF, i) if hit[i] else None
        elif op == 0xF5:
            t = w1 >> 24 & 7
            old = state["tiles"].get(t)
            state["tiles"][t] = [w0 >> 21 & 7, w0 >> 19 & 3, w0 >> 9 & 0x1FF, w0 & 0x1FF,
                                 w1 >> 4 & 15, w1 >> 14 & 15, old and old[6]]
        elif op == 0xF2:
            t = state["tiles"].get(w1 >> 24 & 7)
            if t:
                t[6] = (((w1 >> 12 & 0xFFF) - (w0 >> 12 & 0xFFF) >> 2) + 1,
                        ((w1 & 0xFFF) - (w0 & 0xFFF) >> 2) + 1)
        elif op == 0xF3 and state["img"]:
            t = state["tiles"].get(w1 >> 24 & 7)
            state["loads"][t[3] if t else 0] = (state["img"], not w1 & 0xFFF)
            state["new"] = True
        elif op == 0xF0 and state["img"]:
            state["pal"] = state["img"]
        elif op == 0xEF:
            state["ia"] = (w0 >> 14 & 3) == 3
        elif op == 0xE3 and w0 & 0xFFFF == 0x1001:
            state["ia"] = (w1 >> 14 & 3) == 3
        elif op in DRAW:
            if state["new"]:
                _vote(state, votes, lengths)
                state["new"] = False
            if op == 0xDF:
                state["loads"] = {}


def _vote(state, votes, lengths):
    for t, (fmt, siz, line, tmem, ms, mt, size) in state["tiles"].items():
        load = state["loads"].get(tmem)
        if t == 7 or not load or not size or not line:
            continue
        (hi, index, _), swizzled = load
        w = min(size[0], 1 << ms) if ms else size[0]
        h = min(size[1], 1 << mt) if mt else size[1]
        if hi:
            continue
        pal, room = None, lengths(index)
        if siz < 2 and fmt in (RGBA, CI):
            fmt = CI
            pal = state["pal"][1] if state["pal"] and state["pal"][0] in (PAL16, PAL256) else index
        rb = line * 8 * (2 if siz == 3 else 1)
        full = rb * 2 >> siz
        if full & full - 1 == 0 and stride(siz, w) == rb:       # half-texel tile insets
            w = full
        if w < 1 or h < 1 or stride(siz, w) != rb or rb * h > room:
            votes[index, "bad"][fmt, siz, w, h] += 1
            continue
        votes[index][fmt, siz, w, h, swizzled, pal, state["ia"] and fmt == CI] += 1


Sprite = namedtuple("Sprite", "address frames width height fmt siz")


def image_size(fmt, siz, width, height):
    """Bytes for one image, with its palette or mask."""
    n = stride(siz, width) * height
    return n + (32 << 4 * siz if fmt == CI else stride(0, width) * height if fmt == RGBA_MASK else 0)


def sprite_table(rom):
    """12-byte sprite descriptors in the game data: [Sprite] (cached on rom).

    u32 texture index, or pointer to a list of them; u8 frames; u8 0; u16 width; u16 height; u8 fmt; u8 siz."""
    if hasattr(rom, "_sprites"):
        return rom._sprites
    g, base, count, out = rom.gdata, rom.info["game_data_ram"], rom.info["textures"], []
    formats = {(RGBA, 2), (RGBA, 3), (CI, 0), (CI, 1), (IA, 0), (IA, 1), (IA, 2), (I, 0), (I, 1), (RGBA_MASK, 2)}
    for o in range(0, len(g) - 11, 4):
        word, n, zero, w, h, fmt, siz = struct.unpack_from(">I2B2H2B", g, o)
        if zero or n > 64 or (fmt, siz) not in formats or not (4 <= w <= 256 and 4 <= h <= 256) or w & 3:
            continue
        n = max(n, 1)
        if word < count and n == 1:
            frames = [word]
        elif base <= word < base + len(g) - 4 * n and not word & 3:
            frames = list(struct.unpack_from(f">{n}I", g, word - base))
        else:
            continue
        need = image_size(fmt, siz, w, h)
        if all(0 < i < count and need <= len(rom.texture(i) or b"") for i in frames):
            out.append(Sprite(base + o, tuple(frames), w, h, fmt, siz))
    rom._sprites = out
    return out


def usage(rom):
    """{index: Use} for textures whose format is stated by a display list, the sprite table or a
    screen-drawing table (cached on rom). refs counts display list uses, so 0 means "tables only"."""
    if hasattr(rom, "_texture_usage"):
        return rom._texture_usage
    votes, sizes = defaultdict(Counter), {}
    count = rom.info["textures"]

    def length(i):
        if i not in sizes:
            sizes[i] = len(rom.texture(i) or b"")
        return sizes[i]

    _scan(rom.gdata, count, votes, length)
    for _, _, _, _, data in rom.walk():
        _scan(data, count, votes, length)
    rom._texture_votes = votes
    rom._texture_usage = {}
    for i, v in votes.items():
        if isinstance(i, int):
            rom._texture_usage[i] = Use(*_elect(rom, i, v), sum(v.values()))
    from . import sprites
    tables = [({i: sp[4:] + (sp.width, sp.height) for i in sp.frames}) for sp in sprite_table(rom)]
    for i, (fmt, siz, w, h) in (x for t in (*tables, sprites.screen_tiles(rom)) for x in t.items()):
        if image_size(fmt, siz, w, h) * 2 >= len(rom.texture(i)):
            rom._texture_usage.setdefault(i, Use(fmt, siz, w, h, True, i if fmt == CI else None, False, 0))
    return rom._texture_usage


def _elect(rom, index, votes):
    """Settle on one format: a full fit first, then smoothness, then how often it is used."""
    if len(votes) == 1:
        return next(iter(votes))
    data = rom.texture(index)

    def key(item):
        u, n = item
        rest = len(data) - stride(u[1], u[2]) * u[3] - (32 << 4 * u[1] if u[0] == CI else 0)
        pal = palette_of(rom, u[5], 16 << 4 * u[1], u[6]) if u[0] == CI else None
        return rest < 0, rest > len(data) // 2, _noise(data, u, pal) - .1 * np.log2(n), u
    return min(votes.items(), key=key)[0]


def _noise(data, use, pal):
    """Roughness relative to contrast; low when the format and width are right."""
    im = np.frombuffer(decode(data, use[0], use[1], use[2], use[3], pal, use[4]), np.uint8)
    im = im.reshape(use[3], use[2], 4).astype(int)
    if min(use[2:4]) < 2:
        return 9
    v = np.sort(im.reshape(-1, 4), 0)
    n = len(v)
    spread = (v * (2 * np.arange(n) - n + 1)[:, None]).sum() * 2 / n / n    # mean difference of random pairs
    if spread < .5:                             # flat: right only if the data is flat too
        return 0 if len(set(data)) == 1 else 2
    return (np.abs(np.diff(im, axis=0)).mean((0, 1)) + np.abs(np.diff(im, axis=1)).mean((0, 1))).sum() / spread


def _generic(n):
    """Plausible formats for n bytes when no display list uses that size."""
    for fmt, siz, body in ((CI, 1, n - 512), (CI, 0, n - 32), (RGBA, 2, n), (RGBA, 3, n), (I, 1, n),
                           (I, 0, n), (IA, 0, n), (IA, 1, n), (IA, 2, n)):
        for w in (8, 16, 24, 32, 40, 44, 48, 64, 128):
            h = (body << 1 >> siz) // w if body > 0 else 0
            if 4 <= h <= 128 and .125 <= w / h <= 8 and stride(siz, w) * h == body:
                yield fmt, siz, w, h, True


def _guess(rom, index):
    """Choose a format for a texture that no display list names.

    Candidates are the formats that known textures of the same size have. Ones used by nearby
    indices are favoured (animation frames and image tiles are stored together)."""
    data, known = rom.texture(index), usage(rom)
    if not hasattr(rom, "_texture_sizes"):
        rom._texture_sizes = defaultdict(list)
        for i, u in known.items():
            rom._texture_sizes[len(rom.texture(i))].append((i, u[:5]))
    seen = [x for x in rom._texture_sizes.get(len(data), []) if x[0] != index]
    total, near = Counter(u for _, u in seen), Counter(u for i, u in seen if abs(i - index) <= 12)
    best = None
    for u in {*total, *_generic(len(data))}:
        pal = palette_of(rom, index, 16 << 4 * u[1]) if u[0] == CI else None
        score = _noise(data, u, pal) - .1 * min(near[u], 3) - .15 * total[u] / max(len(seen), 1)
        score += .1 * (u not in total) + .05 * (u[2] & u[2] - 1 > 0) + .05 * (u[3] & u[3] - 1 > 0)
        if best is None or (score, u) < best:
            best = score, u
    return best and best[1]


def describe(rom, index):
    """(Use, confidence): 'display list', 'table', 'guess', or (None, 'unknown')."""
    use = usage(rom).get(index)
    if use:
        return use, "display list" if use.refs else "table"
    best = _guess(rom, index) if rom.texture(index) else None
    if not best:
        return None, "unknown"
    return Use(*best, index if best[0] == CI else None, False, 0), "guess"


def texture_image(rom, index):
    """(width, height, rgba top row first, confidence) or None if it cannot be decoded."""
    use, confidence = describe(rom, index)
    if not use:
        return None
    pal = palette_of(rom, use.pal_index, 16 << 4 * use.siz, use.pal_ia) if use.fmt == CI else None
    px = decode(rom.texture(index), use.fmt, use.siz, use.width, use.height, pal, use.swizzled)
    from . import sprites
    return use.width, use.height, px if index in sprites.screen_tiles(rom) else flip(px, use.width), confidence


# -- skies ------------------------------------------------------------------
FACES = ("side0", "side1", "side2", "side3", "top")
SKY_COLUMNS, SKY_ROWS, SKY_TILE = 6, 12, (64, 32)


def skies(rom):
    """[(first texture of each of the five faces)] from the sky pointer table."""
    g, n = rom.gdata, rom.info["skies"]
    table = struct.unpack_from(f">{n}I", g, rom.gdata_offset(rom.info["sky_table"]))
    return [struct.unpack_from(">5I", g, rom.gdata_offset(p)) for p in table]


def sky_tile(rom, index):
    """One 64x32 sky tile: CI8 (0xA00 bytes) or CI4 (0x420 bytes). None if the slot is empty."""
    data, (w, h) = rom.texture(index), SKY_TILE
    if not data:
        return None
    siz = {image_size(CI, 1, w, h): 1, image_size(CI, 0, w, h): 0}.get(len(data))
    if siz is None:
        raise ValueError(f"sky texture {index} has an unexpected size {len(data):#x}")
    px = decode(data, CI, siz, w, h, rgba16(data[-(32 << 4 * siz):]))
    return np.frombuffer(px, np.uint8).reshape(h, w, 4)[::-1]


def sky_face(rom, first):
    """(image array, empty tiles) for one face: 6 columns of 12 tiles, column by column."""
    w, h = SKY_TILE
    out, empty = np.zeros((SKY_ROWS * h, SKY_COLUMNS * w, 4), np.uint8), 0
    for k in range(SKY_COLUMNS * SKY_ROWS):
        t, x, y = sky_tile(rom, first + k), k // SKY_ROWS * w, k % SKY_ROWS * h
        if t is None:
            empty += 1
        else:
            out[y:y + h, x:x + w] = t
    return out, empty


def spare_faces(rom):
    """First textures of whole faces no sky uses: runs of 72 tiles of 32x32 CI8, stored top row first."""
    n, tiles = rom.info["textures"], SKY_COLUMNS * SKY_ROWS
    used = {f + k for s in skies(rom) for f in s for k in range(tiles)}
    out, run = [], 0
    for i in range(n + 1):
        if i < n and i not in used and len(rom.texture(i) or b"") == 0x600:
            run += 1
        else:
            out += [i - run] * (run == tiles)
            run = 0
    return out


# -- output -----------------------------------------------------------------
def extract(rom, out):
    counts, index, errors = Counter(failed=0), {}, []
    tex, sky = out / "textures", out / "skies"
    tex.mkdir(parents=True, exist_ok=True)
    sky.mkdir(parents=True, exist_ok=True)
    in_sky = {f + k for s in skies(rom) for f in s for k in range(SKY_COLUMNS * SKY_ROWS)}
    from . import sprites
    screen = sprites.screen_tiles(rom)
    for i, (offset, stored) in enumerate(rom.texture_offsets()):
        entry = index[i] = {"rom": hex(offset), "stored": stored}
        try:
            data = rom.texture(i)
            if not data:
                counts["empty"] += 1
                continue
            entry["bytes"] = len(data)
            if i in in_sky and len(data) in (0xA00, 0x420):
                px, siz = sky_tile(rom, i), int(len(data) == 0xA00)
                (w, h), px, how, fmt = SKY_TILE, px.tobytes(), "table", (CI, siz)
            else:
                im = texture_image(rom, i)
                if not im:
                    raise ValueError(f"no plausible format for {len(data):#x} bytes")
                w, h, px, how = im
                use = describe(rom, i)[0]
                fmt = use.fmt, use.siz
            write_png(tex / f"{i:04}.png", w, h, px)
        except (ValueError, IndexError) as e:
            counts["failed"] += 1
            errors.append(f"texture {i}: {e}")
            entry["error"] = str(e)
            continue
        use = usage(rom).get(i)
        entry.update(format=FMT[fmt[0]] + str(4 << fmt[1]) if fmt[0] < RGBA_MASK else FMT[RGBA_MASK], width=w, height=h,
                     source=how, display_list_uses=use.refs if use else 0, stored_top_first=i in screen, sky=i in in_sky)
        counts["textures"] += 1
        counts["format from " + how if how != "guess" else "format guessed"] += 1
    for n, faces in enumerate(skies(rom)):
        for name, first in zip(FACES, faces):
            try:
                face, empty = sky_face(rom, first)
                write_png(sky / f"{n}_{name}.png", face.shape[1], face.shape[0], face.tobytes())
                counts["sky faces"] += 1
                counts["empty sky tiles"] += empty
            except (ValueError, IndexError) as e:
                counts["failed"] += 1
                errors.append(f"sky {n} {name}: {e}")
    for first in spare_faces(rom):              # each is the right half of a face of the daytime sky
        rows = [[sprites.tile(rom, first + c * SKY_ROWS + r, (CI, 1, 32, 32), True) for c in range(SKY_COLUMNS)]
                for r in range(SKY_ROWS)]
        face = sprites.join(rows)
        write_png(sky / f"spare_{first}.png", face.shape[1], face.shape[0], face.tobytes())
        counts["spare half faces"] += 1
    (tex / "index.json").write_text(json.dumps({"textures": index, "errors": errors}, indent=1))
    return dict(counts)
