/* Walks a display list and hands each command to the part that does it */
#include "gfx_int.h"

#define DEPTH 18

static inline void other_mode(u32 *word, u32 w0, u32 w1)
{
    u32 len = (w0 & 0xFF) + 1, shift = 32 - (w0 >> 8 & 0xFF) - len;
    if (len > 32 || shift > 31) return;
    u32 mask = (len == 32 ? 0xFFFFFFFFu : (1u << len) - 1) << shift;
    u32 v = (*word & ~mask) | (w1 & mask);
    if (v != *word) { *word = v; g.dirty |= D_MODE | D_COMBINE | D_TEX; }
}

static void move_word(u32 w0, u32 w1)
{
    u32 off = w0 & 0xFFFF;
    switch (w0 >> 16 & 0xFF) {
    case 0x02: vtx_light_count(w1 & 0xFFFF); break;
    case 0x04: break;                                   /* clip ratio: the chip clips by itself */
    case 0x06: g.seg[off >> 2 & 15] = w1 & 0xFFFFFF; break;
    case 0x08: vtx_settle(); vtx_fog_mul = (s16)(w1 >> 16); vtx_fog_add = (s16)w1; break;
    case 0x0E: break;                                   /* perspective scale: only matters for the N64's fixed point */
    case 0x10: vtx_eye_word(off, w1); break;
    default: gfx_log_once(0xDB00 | (w0 >> 16 & 0xFF), "gfx: move word %08X %08X", w0, w1);
    }
}

static void move_mem(u32 w0, u32 w1)
{
    u32 phys = seg_addr(w1), len = ((w0 >> 16 & 0xF8) + 8), off = (w0 >> 8 & 0xFF) * 8;
    if (!ram_ok(phys, len)) { gfx_log_once(0xDC00, "gfx: bad address %08X %08X", w0, w1); return; }
    switch (w0 & 0xFF) {
    case 0x08: {
        const s16 *v = N64_PTR(phys | 0x80000000);
        for (int i = 0; i < 4; i++) { g.view_scale[i] = v[i]; g.view_trans[i] = v[i + 4]; }
        g.dirty |= D_VIEW | D_PROJ;
        break; }
    case 0x0A: vtx_light_load(off, phys, len); break;
    case 0x0E: vtx_normals = phys; break;
    default: gfx_log_once(0xDC00 | (w0 & 0xFF), "gfx: move memory %08X %08X", w0, w1);
    }
}

static inline void colour(u32 *reg, u32 v)
{
    if (*reg != v) { *reg = v; g.dirty |= D_COLOUR; }
}

static void set_tile(u32 w0, u32 w1)
{
    Tile *t = &g.tile[w1 >> 24 & 7];
    t->fmt = w0 >> 21 & 7; t->siz = w0 >> 19 & 3; t->line = w0 >> 9 & 0x1FF; t->tmem = w0 & 0x1FF;
    t->pal = w1 >> 20 & 15;
    t->cmt = w1 >> 18 & 3; t->maskt = w1 >> 14 & 15; t->shiftt = w1 >> 10 & 15;
    t->cms = w1 >> 8 & 3; t->masks = w1 >> 4 & 15; t->shifts = w1 & 15;
    g.dirty |= D_TEX;
}

/* starts to fetch the next matrix or vertices while the last ones are worked on. Any address will do: a touch never fails */
static inline void touch(u32 phys)
{
    const u8 *p = N64_PTR(phys | 0x80000000);
    __builtin_prefetch(p);
    __builtin_prefetch(p + 32);
}

void gfx_walk(u32 list)
{
    u32 stack[DEPTH], depth = 0, half1 = 0, budget = 100000;
    const u32 *pc = N64_PTR(list | 0x80000000);
#define RAM_END ((const u32 *)N64_PTR(0x803FFFF8))
    while (budget--) {
        if (__builtin_expect(pc > RAM_END, 0)) { gfx_log_once(1, "gfx: list runs out of memory %08X", (u32)(uintptr_t)pc, 0); return; }
        u32 w0 = pc[0], w1 = pc[1], op = w0 >> 24;
        __builtin_prefetch(pc + 16);
        gfx_stats.cmds++;
        pc += 2;
        switch (op) {
        case 0x00: case 0xE0: case 0xE6: case 0xE7: case 0xE8: case 0xE9: break;     /* nothing, syncs */
        case 0x01: {
            u32 n = w0 >> 12 & 0xFF, end = w0 >> 1 & 0x7F, phys = seg_addr(w1);
            if (n > end || end > 64 || !ram_ok(phys, n * 16) || phys & 7) { gfx_log_once(0x0100, "gfx: bad vertices %08X %08X", w0, w1); break; }
            for (u32 i = 0; i < 8; i += 2) if (pc[i] >> 24 == 0xDA) { touch(seg_addr(pc[i + 1])); break; }
            vtx_load(phys, end - n, n);
            break; }
        case 0x02: vtx_modify(w0, w1); break;
        case 0x05: case 0x06: case 0x07:
        case 0x10: case 0x11: case 0x12: case 0x13: case 0x14: case 0x15: case 0x16: case 0x17:
        case 0x18: case 0x19: case 0x1A: case 0x1B: case 0x1C: case 0x1D: case 0x1E: case 0x1F:
            pc += 2 * (tri_run(pc - 2) - 1);
            break;
        case 0x03: {                                    /* leave the list when all these vertices are outside one side */
            u32 a = w0 >> 1 & 0x3F, b = w1 >> 1 & 0x3F, c = ~0u;
            for (; a <= b; a++) c &= vtx_slot[a].clip;
            if (c) goto end_list;
            break; }
        case 0xD7:
            if (g.geo & GEO_TEXGEN) vtx_settle();
            g.tex_on = w0 >> 1 & 0x7F; g.tex_tile = w0 >> 8 & 7; g.tex_level = w0 >> 11 & 7;
            g.tex_s = w1 >> 16; g.tex_t = w1;
            g.dirty |= D_TEX;
            break;
        case 0xD8: vtx_pop(w1 >> 6); break;
        case 0xD9: {
            u32 v = (g.geo & w0) | w1;
            v &= 0xFFFFFF;
            if (v != g.geo) {
                if ((v ^ g.geo) & (GEO_TEXGEN | GEO_TEXGEN_LINEAR | GEO_LIGHT | GEO_LIGHT_DIR | GEO_FOG)) vtx_lights_changed();
                g.geo = v; g.dirty |= D_GEO | D_MODE; }
            break; }
        case 0xDA:
            if (pc[0] >> 24 == 1) touch(seg_addr(pc[1]));
            vtx_matrix(w0, seg_addr(w1));
            break;
        case 0xDB: move_word(w0, w1); break;
        case 0xDC: move_mem(w0, w1); break;
        case 0xDD: vtx_set_microcode(half1 & 0xFFFFFF); break;
        case 0xDE: {
            u32 a = seg_addr(w1);
            if (!ram_ok(a, 8) || a & 7) { gfx_log_once(0xDE00, "gfx: bad list address %08X %08X", w0, w1); break; }
            if (!(w0 & 0xFF0000)) {
                if (depth == DEPTH) { gfx_log_once(0xDE01, "gfx: lists too deep", 0, 0); break; }
                stack[depth++] = (u32)(uintptr_t)pc;
            }
            pc = N64_PTR(a | 0x80000000);
            break; }
        case 0xDF: end_list:
            if (!depth) return;
            pc = N64_PTR(stack[--depth]);
            break;
        case 0xE1: half1 = w1; break;
        case 0xF1: break;
        case 0xE2: other_mode(&g.om_l, w0, w1); break;
        case 0xE3: other_mode(&g.om_h, w0, w1); break;
        case 0xE4: case 0xE5: {                         /* two more commands carry the texture position */
            u32 st = pc[1], d = pc[3];
            pc += 4;
            rect_tex(w0, w1, st, d, op == 0xE5);
            break; }
        case 0xEC: g.col.k4 = w1 >> 9 & 0xFF; g.col.k5 = w1 & 0x100 ? 0xFF : w1 & 0xFF; g.dirty |= D_COLOUR; break;
        case 0xED:
            g.sc[0] = w0 >> 12 & 0xFFF; g.sc[1] = w0 & 0xFFF; g.sc[2] = w1 >> 12 & 0xFFF; g.sc[3] = w1 & 0xFFF;
            g.dirty |= D_SCISSOR;
            break;
        case 0xEE: g.col.prim_z = w1 >> 16; if (g.om_l & OM_ZPRIM) g.dirty |= D_PROJ; break;
        case 0xEF:
            if (g.om_h != (w0 & 0xFFFFFF) || g.om_l != w1) {
                g.om_h = w0 & 0xFFFFFF; g.om_l = w1; g.dirty |= D_MODE | D_COMBINE | D_TEX;
            }
            break;
        case 0xF0: tex_load_palette(w0, w1); break;
        case 0xF2: {
            Tile *t = &g.tile[w1 >> 24 & 7];
            t->uls = w0 >> 12 & 0xFFF; t->ult = w0 & 0xFFF; t->lrs = w1 >> 12 & 0xFFF; t->lrt = w1 & 0xFFF;
            g.dirty |= D_TEX;
            break; }
        case 0xF3: tex_load_block(w0, w1); break;
        case 0xF4: tex_load_tile(w0, w1); break;
        case 0xF5: set_tile(w0, w1); break;
        case 0xF6: rect_fill(w0, w1); break;
        case 0xF7: g.col.fill = w1; break;
        case 0xF8: colour(&g.col.fog, w1); break;
        case 0xF9: colour(&g.col.blend, w1); break;
        case 0xFA: g.col.prim_lod = w0; g.col.min_level = w0 >> 8 & 31; colour(&g.col.prim, w1); break;
        case 0xFB: colour(&g.col.env, w1); break;
        case 0xFC:
            if (g.cc_h != (w0 & 0xFFFFFF) || g.cc_l != w1) { g.cc_h = w0 & 0xFFFFFF; g.cc_l = w1; g.dirty |= D_COMBINE | D_TEX; }
            break;
        case 0xFD: g.timg = seg_addr(w1); g.timg_w = (w0 & 0xFFF) + 1; g.timg_siz = w0 >> 19 & 3; break;
        case 0xFE: g.zimg = seg_addr(w1); break;
        case 0xFF: fb_set_target(w0, seg_addr(w1)); break;
        default: gfx_log_once(op << 8, "gfx: unknown command %08X %08X", w0, w1);
        }
    }
    gfx_log_once(2, "gfx: list too long", 0, 0);
}
