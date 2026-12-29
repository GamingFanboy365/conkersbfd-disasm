/* Brings the chip's state up to date before something is drawn */
#include "gfx_int.h"

/* The microcodes without near clipping let the game see things closer than its near plane; the N64 clamps their depth. Depth
 * is squeezed towards the far end so that the chip's near plane is 8 times closer. */
#define NEAR_KEEP 0.125f
static u8 squeezed;                     /* for depth read back later */

int state_squeezed(void) { return squeezed; }

void state_reset(void)
{
    g.dirty = D_ALL;
    g.rect_mode = 0; g.after_rects = 0;
}

static void viewport(f32 x, f32 y, f32 w, f32 h)
{
    if (g.target.kind == T_SMALL) GX_SetViewport(x, y + SIDE_Y, w, h, 0, 1);
    else GX_SetViewport(x * SCALE_X, y * SCALE_Y, w * SCALE_X, h * SCALE_Y, 0, 1);
}

static void projection(void)
{
    Mtx44 m;
    f32 keep = g.no_near ? NEAR_KEEP : 1, sz = g.view_scale[2] / 1024 * keep, tz = g.view_trans[2] / 1024 * keep - keep;
    f32 a = g.depth_a, b = g.depth_b;
    int decal = (g.om_l & 0xC00) == 0xC00;
    memset(m, 0, sizeof m);
    squeezed = g.no_near;
    /* what reaches the chip must be plain numbers in a sensible range */
    if (!(a > -1e6f && a < 1e6f)) a = 1;
    if (!(b > -1e9f && b < 1e9f)) b = 0;
    m[0][0] = m[1][1] = 1;
    if (g.ortho) {
        m[2][2] = sz; m[2][3] = tz - (decal ? 0.0005f : 0); m[3][3] = 1;
        GX_LoadProjectionMtx(m, GX_ORTHOGRAPHIC);
    } else {
        if (decal) b *= 1.004f;                         /* as if a little closer to the eye */
        m[2][2] = -(a * sz + tz); m[2][3] = b * sz; m[3][2] = -1;
        GX_LoadProjectionMtx(m, GX_PERSPECTIVE);
    }
    viewport((g.view_trans[0] - g.view_scale[0]) / 4, (g.view_trans[1] - g.view_scale[1]) / 4, g.view_scale[0] / 2, g.view_scale[1] / 2);
}

static void scissor(void)
{
    f32 sx = SCALE_X / 4, sy = SCALE_Y / 4;
    int lim_x = PIC_W * 4, lim_y = PIC_H * 4, top = 0, x0, y0, x1, y1;
    if (g.target.kind == T_SMALL) { sx = sy = 0.25f; lim_x = lim_y = SIDE_H * 4; top = SIDE_Y; }
    x0 = g.sc[0]; y0 = g.sc[1]; x1 = g.sc[2]; y1 = g.sc[3];
    if (x1 > lim_x) x1 = lim_x;
    if (y1 > lim_y) y1 = lim_y;
    if (x0 > x1) x0 = x1;
    if (y0 > y1) y0 = y1;
    x0 = x0 * sx + 0.5f; x1 = x1 * sx + 0.5f; y0 = y0 * sy + 0.5f; y1 = y1 * sy + 0.5f;
    if (x1 > x0 && y1 > y0) GX_SetScissor(x0, y0 + top, x1 - x0, y1 - y0);
    else GX_SetScissor(EFB_W - 1, 527, 1, 1);           /* nothing: a pixel nobody looks at */
}

/* rect: 0 triangles, 1 rectangle, 2 rectangle in copy or fill mode */
static void mode(int rect)
{
    u32 l = g.om_l, cut = l & OM_CVG_X_ALPHA, two = (g.om_h >> 20 & 3) == 1;
    u32 f = two ? l << 2 : l;                           /* the blender's last cycle */
    int blend = rect < 2 && l & OM_FORCE_BL && (f & 0x00C00000) == 0x00400000 && (f & 0x000C0000) == 0;
    int zcmp = l & OM_ZCMP && (rect || g.geo & GEO_Z) && rect < 2, zupd = l & OM_ZUPD && (rect || g.geo & GEO_Z) && rect < 2, test = 0;
    if (g.target.kind != T_MAIN) zcmp = zupd = 0;
    GX_SetZMode(zcmp || zupd ? GX_TRUE : GX_FALSE, zcmp ? GX_LEQUAL : GX_ALWAYS, zupd ? GX_TRUE : GX_FALSE);
    if (blend) GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
    else GX_SetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_CLEAR);
    if (blend && (f >> 26 & 3) == 1) gfx_log_once(13, "gfx: blend with fog alpha %08X", l, 0);
    if (l & OM_ACOMP) test = rect == 2 ? 128 : (g.col.blend & 255) + (cut != 0);
    else if (cut && rect < 2) test = blend ? 8 : 0x60;  /* pixels without coverage are not written; edges are not smoothed */
    if (test > 255) test = 255;
    GX_SetAlphaCompare(test ? GX_GEQUAL : GX_ALWAYS, test, GX_AOP_AND, GX_ALWAYS, 0);
    GX_SetZCompLoc(test ? GX_FALSE : GX_TRUE);
}

static void textures(int uses)
{
    if (uses & USE_LEVELS) {
        if (uses & USE_DETAIL) {                        /* the first tile is a finer texture for close views */
            tex_bind(0, g.tex_tile, 1);
            tex_bind(1, g.tex_tile + 1, g.tex_level);
            if (tex_lost(0)) tex_bind(0, g.tex_tile, 1);
            tex_share(g.col.min_level);
            tex_sync();
            return;
        }
        tex_bind(0, g.tex_tile, g.tex_level + 1);
    } else if (uses & USE_T0) tex_bind(0, g.tex_tile, 1);
    if (uses & USE_T1) {
        tex_bind(1, g.tex_tile + 1, 1);
        if (uses & USE_LEVELS && tex_lost(0)) tex_bind(0, g.tex_tile, g.tex_level + 1);
        else if (uses & USE_T0 && tex_lost(0)) tex_bind(0, g.tex_tile, 1);
    }
    tex_sync();
}

void state_triangles(void)
{
    static int uses;
    u32 d = g.dirty;
    if (g.rect_mode) { d |= g.after_rects | D_PROJ | D_VIEW | D_GEO | D_MODE | D_COMBINE | D_TEX; g.rect_mode = 0; g.after_rects = 0; }
    fb_drawn_into();
    if (!d) return;
    gfx_stats.state++;
    if (d & D_MODE) {
        static u8 was_decal;
        u8 decal = (g.om_l & 0xC00) == 0xC00;
        if (decal != was_decal) { was_decal = decal; d |= D_PROJ; }
        mode(0);
    }
    if (d & (D_PROJ | D_VIEW)) projection();
    if (d & D_SCISSOR) scissor();
    if (d & D_GEO) {
        u32 c = g.geo & (GEO_CULL_FRONT | GEO_CULL_BACK);       /* the chip calls the other side the front */
        GX_SetCullMode(!c ? GX_CULL_NONE : c == GEO_CULL_BACK ? GX_CULL_FRONT : c == GEO_CULL_FRONT ? GX_CULL_BACK : GX_CULL_ALL);
    }
    if (d & D_COLOUR) comb_colours();
    if (d & (D_COMBINE | D_COLOUR | D_MODE)) uses = comb_apply(COMB_GAME);
    if (d & (D_TEX | D_COMBINE | D_MODE | D_COLOUR)) textures(uses);
    g.dirty = 0;
}

void state_rect(int textured, int copy, int fill)
{
    int kind = fill ? COMB_SHADE : copy ? COMB_COPY : COMB_GAME;
    fb_drawn_into();
    if (g.rect_mode == kind + 1 && !textured) {         /* many rectangles in a row: often only a colour changes */
        if (!g.dirty) return;
        if (g.dirty == D_COLOUR) {
            comb_colours();
            if (kind != COMB_GAME || !comb_apply(kind)) { g.dirty = 0; g.after_rects |= D_COLOUR; return; }
        }
    }
    if (!g.rect_mode || g.dirty & D_VIEW) {
        Mtx44 m;
        int small = g.target.kind == T_SMALL;
        memset(m, 0, sizeof m);
        m[0][0] = 2.0f / (small ? SIDE_H : PIC_W); m[0][3] = -1;
        m[1][1] = -2.0f / (small ? SIDE_H : PIC_H); m[1][3] = 1;
        m[2][2] = 1; m[2][3] = -1; m[3][3] = 1;         /* depth 0 near, 1 far */
        GX_LoadProjectionMtx(m, GX_ORTHOGRAPHIC);
        viewport(0, 0, small ? SIDE_H : PIC_W, small ? SIDE_H : PIC_H);
        GX_SetCullMode(GX_CULL_NONE);
    }
    gfx_stats.state++;
    mode(copy || fill ? 2 : 1);
    if (g.dirty & D_SCISSOR) scissor();
    if (g.dirty & D_COLOUR) comb_colours();
    kind = comb_apply(kind);
    if (textured >= 0 && !fill) textures(kind);              /* -1: the caller sets the texture */
    g.after_rects |= g.dirty & ~D_SCISSOR;
    g.dirty = 0;
    g.rect_mode = (fill ? COMB_SHADE : copy ? COMB_COPY : COMB_GAME) + 1;
}
