"""Software renderer for model previews: z-buffer, perspective-correct texturing, no outside tools.

Usage: python3 -m cbfd.render ROM OUTDIR [kind ...]"""
import json
import sys
from pathlib import Path

import numpy as np

from . import models
from .png import write_png
from .rom import Rom

SIZE, SS = 512, 2
BATCH = 1 << 21                                         # edge tests per numpy batch


def camera(pos, yaw, pitch, size, fill=.93):
    """Project points; returns screen x, y and 1/w. The model is centred and scaled to fit."""
    cy, sy, cp, sp = np.cos(yaw), np.sin(yaw), np.cos(pitch), np.sin(pitch)
    rot = np.array([[1, 0, 0], [0, cp, -sp], [0, sp, cp]]) @ np.array([[cy, 0, -sy], [0, 1, 0], [sy, 0, cy]])
    p = pos @ rot.T
    lo, hi = p.min(0), p.max(0)
    p = p - (lo + hi) / 2
    dist = max(np.linalg.norm(p, axis=1).max(), 1e-6) * 3.2
    iw = dist / (dist - p[:, 2])
    x, y = p[:, 0] * iw, p[:, 1] * iw
    k = size * fill / max(np.ptp(x), np.ptp(y), 1e-6)
    x = (x - (x.min() + x.max()) / 2) * k + size / 2
    y = size / 2 - (y - (y.min() + y.max()) / 2) * k
    return np.stack([x, y, iw], 1), rot


def rasterise(p, tris, size, cull):
    """All covered pixels of all triangles: (pixel, triangle, bary (n, 3), 1/w)."""
    a, b, c = p[tris[:, 0]], p[tris[:, 1]], p[tris[:, 2]]
    area = (b[:, 0] - a[:, 0]) * (c[:, 1] - a[:, 1]) - (b[:, 1] - a[:, 1]) * (c[:, 0] - a[:, 0])
    keep = np.abs(area) > 1e-9                          # screen y points down: front faces are negative
    if cull & models.CULL_BACK:
        keep &= area < 0
    if cull & models.CULL_FRONT:
        keep &= area > 0
    x0 = np.floor(np.minimum(np.minimum(a[:, 0], b[:, 0]), c[:, 0])).clip(0, size - 1).astype(int)
    y0 = np.floor(np.minimum(np.minimum(a[:, 1], b[:, 1]), c[:, 1])).clip(0, size - 1).astype(int)
    x1 = np.ceil(np.maximum(np.maximum(a[:, 0], b[:, 0]), c[:, 0])).clip(0, size).astype(int)
    y1 = np.ceil(np.maximum(np.maximum(a[:, 1], b[:, 1]), c[:, 1])).clip(0, size).astype(int)
    w, h = np.maximum(x1 - x0, 1), np.maximum(y1 - y0, 1)
    side = 1 << np.ceil(np.log2(w)).astype(int), 1 << np.ceil(np.log2(h)).astype(int)
    out = []
    ids = np.nonzero(keep)[0]
    code = side[0] * 8192 + side[1]
    for q in np.unique(code[ids]):
        sel, sw, sh = ids[code[ids] == q], q // 8192, q % 8192
        gx, gy = np.arange(sw)[None, None, :], np.arange(sh)[None, :, None]
        step = max(1, BATCH // int(sw * sh))
        for i in range(0, len(sel), step):
            t = sel[i:i + step]
            px, py = x0[t][:, None, None] + gx, y0[t][:, None, None] + gy
            fx, fy, inv = px + .5, py + .5, 1 / area[t][:, None, None]
            A, B, C = (v[t][:, :2, None, None] for v in (a, b, c))
            u = ((B[:, 0] - fx) * (C[:, 1] - fy) - (B[:, 1] - fy) * (C[:, 0] - fx)) * inv
            v = ((C[:, 0] - fx) * (A[:, 1] - fy) - (C[:, 1] - fy) * (A[:, 0] - fx)) * inv
            r = 1 - u - v
            n, yy, xx = np.nonzero((u >= 0) & (v >= 0) & (r >= 0) & (px < size) & (py < size))
            tt = t[n]
            bary = np.stack([u[n, yy, xx], v[n, yy, xx], r[n, yy, xx]], 1)
            bary *= np.stack([a[tt, 2], b[tt, 2], c[tt, 2]], 1)
            iw = bary.sum(1)
            out.append(((y0[tt] + yy) * size + x0[tt] + xx, tt, bary / iw[:, None], iw))
    if not out:
        return None
    return [np.concatenate(v) for v in zip(*out)]


def sample(img, uv):
    """Bilinear lookup with the wrap already baked into the image size; clamped tiles clamp."""
    h, w = img.shape[:2]
    f = np.floor(uv)
    fx, fy = (uv - f).T
    x, y = f.astype(np.int64).T
    out = 0
    pix = img.reshape(-1, 4).astype(np.float64) / 255
    for dx, wx in ((0, 1 - fx), (1, fx)):
        for dy, wy in ((0, 1 - fy), (1, fy)):
            out = out + pix[(y + dy) % h * w + (x + dx) % w] * (wx * wy)[:, None]
    return out


def texel(tmem, mat, i, st, normals):
    tile = mat[i]
    if tile is None:
        return None
    img = tmem.image(tile[0], tile[1], models.tlut_mode(mat))
    if img is None:
        return None
    uv = models.tile_uv(tile, mat[8], st, normals if mat[7] & models.TEXGEN else None)
    for axis, cm, mask in ((0, 5, 6), (1, 7, 8)):
        if tile[1][cm] & 2 or not tile[1][mask]:
            uv[:, axis] = uv[:, axis].clip(0, img.shape[1 - axis] - 1)
    return sample(img, uv)


def render(mesh, tmem, yaw=.6, pitch=.3, size=SIZE, ss=SS):
    """Return a (size, size, 4) uint8 image, or None when nothing is visible."""
    if not mesh.tris:
        return None
    v = mesh.arrays()
    used = np.unique(np.concatenate([np.array(t).reshape(-1) for t in mesh.groups.values()]))
    n = size * ss
    p = np.zeros((len(v), 3))
    p[used], rot = camera(v[used, :3], yaw, pitch, n)
    normals = v[:, 9:12] @ rot.T
    lens = np.linalg.norm(normals, axis=1, keepdims=True)
    view = normals / np.maximum(lens, 1e-9)
    rgb, alpha, zbuf = np.zeros((n * n, 3)), np.zeros(n * n), np.zeros(n * n)
    late = []
    for mat, tris in mesh.groups.items():
        tris = np.array(tris)
        f = rasterise(p, tris, n, mat[7])
        if f is None:
            continue
        pix, t, bary, iw = f
        layer = 1.0005 if mat[4] & 0xC00 == 0xC00 else 1  # decals sit on the surface below
        near = iw * layer >= zbuf[pix]
        pix, t, bary, iw = pix[near], t[near], bary[near], iw[near] * layer
        if not len(pix):
            continue
        idx = tris[t]
        lit = models.shade(mat, v[:, 5:9] / 255, normals)
        attr = np.hstack([v[:, 3:5], lit, view])
        at = (attr[idx] * bary[:, :, None]).sum(1)
        t0, t1 = (texel(tmem, mat, i, at[:, :2], at[:, 6:9]) for i in (0, 1))
        col = models.combine(mat, t0, t1, at[:, 2:6])
        if models.is_translucent(mat):
            late.append((pix, iw, col))
            continue
        if models.is_cutout(mat):
            on = col[:, 3] >= .5
            pix, iw, col = pix[on], iw[on], col[on]
        order = np.argsort(iw, kind="stable")
        pix, iw, col = pix[order], iw[order], col[order]
        zbuf[pix] = iw                                  # nearest is written last
        rgb[pix], alpha[pix] = col[:, :3], 1
    if late:
        pix, iw, col = (np.concatenate(q) for q in zip(*late))
        on = (iw >= zbuf[pix]) & (col[:, 3] > 0)
        pix, iw, col = pix[on], iw[on], col[on]
        order = np.lexsort((iw, pix))
        pix, col = pix[order], col[order]
        if len(pix):
            start = np.r_[True, pix[1:] != pix[:-1]]
            rank = np.arange(len(pix)) - np.maximum.accumulate(np.where(start, np.arange(len(pix)), 0))
            for k in range(min(int(rank.max()) + 1, 24)):
                s = rank == k
                q, a = pix[s], col[s, 3:]
                before = alpha[q][:, None]
                after = a + before * (1 - a)
                rgb[q] = (col[s, :3] * a + rgb[q] * before * (1 - a)) / after
                alpha[q] = after[:, 0]
    if not alpha.any():
        return None
    a = alpha.reshape(size, ss, size, ss)
    c = (rgb * alpha[:, None]).reshape(size, ss, size, ss, 3).sum((1, 3))
    s = a.sum((1, 3))
    out = np.concatenate([c / np.maximum(s, 1e-9)[..., None], (s / ss ** 2)[..., None]], 2)
    return (out.clip(0, 1) * 255 + .5).astype(np.uint8)


VIEWS = {"levels": (.6, .7)}                            # look down into levels


def _preview(model, tmem, folder):
    yaw, pitch = VIEWS.get(folder.parent.name, (.6, .3))
    img = render(model.mesh, tmem, yaw, pitch)
    if img is None:                                     # one-sided and facing away
        img = render(model.mesh, tmem, yaw + np.pi, -pitch)
    if img is None:
        return "invisible"
    folder.mkdir(parents=True, exist_ok=True)
    write_png(folder / "preview.png", SIZE, SIZE, img.tobytes())


def extract(rom, out, kinds=None):
    """preview.png for every model under out/models/<kind>/<id>/."""
    counts, _, errors = models.batch(rom, out, _preview, kinds)
    return {**counts, "failed": sum(c["failed"] for c in counts.values()), "errors": errors}


if __name__ == "__main__":
    print(json.dumps(extract(Rom(sys.argv[1]), Path(sys.argv[2]), sys.argv[3:] or None), indent=1))
