/* Filled and textured rectangles */
#include "gfx_int.h"

static void corner(f32 x, f32 y, f32 z, u32 rgba, f32 s, f32 t)
{
    wgPipe->F32 = x; wgPipe->F32 = y; wgPipe->F32 = z;
    wgPipe->U32 = rgba;
    wgPipe->S16 = s < -32768 ? -32768 : s > 32767 ? 32767 : (s16)s;
    wgPipe->S16 = t < -32768 ? -32768 : t > 32767 ? 32767 : (s16)t;
    VERTEX_SENT();
}

void rect_draw(f32 x0, f32 y0, f32 x1, f32 y1, f32 z, u32 rgba, f32 s0, f32 t0, f32 s1, f32 t1, int flip)
{
    gfx_stats.rects++; gfx_stats.begins++;
    draw_begin(GX_QUADS, 4);
    corner(x0, y0, z, rgba, s0, t0);
    corner(x1, y0, z, rgba, flip ? s0 : s1, flip ? t1 : t0);
    corner(x1, y1, z, rgba, s1, t1);
    corner(x0, y1, z, rgba, flip ? s1 : s0, flip ? t0 : t1);
    draw_end();
}

static f32 rect_depth(f32 z)                            /* same scale as the triangles, see gfx_state.c */
{
    if (z > 0.9999f) z = 0.9999f;                       /* not exactly at the far end, where the chip may drop it */
    return g.no_near ? 0.875f + 0.125f * z : z;
}

static u32 colour16(u32 v)
{
    u32 r = v >> 11 & 31, gr = v >> 6 & 31, b = v >> 1 & 31;
    return (r << 3 | r >> 2) << 24 | (gr << 3 | gr >> 2) << 16 | (b << 3 | b >> 2) << 8 | 255;
}

/* The depth buffer is the target and is filled: clear the chip's depth, colours stay. Drawing a rectangle at the far end of the depth
 * range does this in an emulator. Screenshots from a real console look as if the old depths stayed there, so the chip's own clear is
 * used: it clears when it copies. */
static void clear_depth(f32 x0, f32 y0, f32 x1, f32 y1)
{
    f32 l = g.sc[0] * 0.25f, t = g.sc[1] * 0.25f, r = g.sc[2] * 0.25f, b = g.sc[3] * 0.25f;
    if (x0 < l) x0 = l;
    if (y0 < t) y0 = t;
    if (x1 > r) x1 = r;
    if (y1 > b) y1 = b;
    fb_clear((int)(x0 * SCALE_X + 0.5f), (int)(y0 * SCALE_Y + 0.5f), (int)(x1 * SCALE_X + 0.5f), (int)(y1 * SCALE_Y + 0.5f), 0);
    g.dirty |= D_MODE;
}

void rect_fill(u32 w0, u32 w1)
{
    u32 cyc = g.om_h >> 20 & 3;
    f32 x1 = (w0 >> 12 & 0xFFF) * 0.25f, y1 = (w0 & 0xFFF) * 0.25f, x0 = (w1 >> 12 & 0xFFF) * 0.25f, y0 = (w1 & 0xFFF) * 0.25f, z = 0;
    if (cyc >= 2) { x1 += 1; y1 += 1; }
    if (g.target.kind == T_DEPTH) { clear_depth(x0, y0, x1, y1); return; }
    if (g.target.kind == T_COPY) { gfx_log_once(14, "gfx: fill of %08X", g.target.addr, 0); return; }
    if (cyc == 3) {
        state_rect(0, 0, 1);
        rect_draw(x0, y0, x1, y1, 0, g.target.siz == 1 || g.target.siz == 0 ? (g.col.fill >> 24) * 0x01010100u | 255 : colour16(g.col.fill), 0, 0, 0, 0, 0);
        return;
    }
    if (g.om_l & OM_ZPRIM) z = g.col.prim_z * (1 / 32768.0f);
    state_rect(0, cyc == 2, 0);
    rect_draw(x0, y0, x1, y1, rect_depth(z), 0, 0, 0, 0, 0, 0);
}

void rect_tex(u32 w0, u32 w1, u32 st, u32 d, int flip)
{
    u32 cyc = g.om_h >> 20 & 3;
    f32 x1 = (w0 >> 12 & 0xFFF) * 0.25f, y1 = (w0 & 0xFFF) * 0.25f, x0 = (w1 >> 12 & 0xFFF) * 0.25f, y0 = (w1 & 0xFFF) * 0.25f, z = 0;
    f32 s0 = (s16)(st >> 16), t0 = (s16)st, dx = (s16)(d >> 16) * (1 / 32.0f), dy = (s16)d * (1 / 32.0f);
    u8 tile = g.tex_tile, copy = cyc == 2;
    if (cyc >= 2) { x1 += 1; y1 += 1; }
    if (copy) dx *= 0.25f;                              /* four pixels at a time */
    if (x1 <= x0 || y1 <= y0) return;
    g.tex_tile = w1 >> 24 & 7;
    if (g.tex_tile != tile) g.dirty |= D_TEX;
    if (fb_copy_rect(x0, y0, x1, y1, g.tex_tile, s0 / 32, t0 / 32)) { g.tex_tile = tile; return; }
    if (g.target.kind == T_DEPTH || g.target.kind == T_COPY) {
        gfx_log_once(15, "gfx: picture drawn into %08X", g.target.addr, 0);
        g.tex_tile = tile; return;
    }
    if (g.om_l & OM_ZPRIM) z = g.col.prim_z * (1 / 32768.0f);
    state_rect(1, copy, 0);
    f32 w = flip ? y1 - y0 : x1 - x0, h = flip ? x1 - x0 : y1 - y0;
    rect_draw(x0, y0, x1, y1, rect_depth(z), 0, s0, t0, s0 + w * dx, t0 + h * dy, flip);
    if (g.tex_tile != tile) { g.tex_tile = tile; }
    g.dirty |= D_TEX;
}
