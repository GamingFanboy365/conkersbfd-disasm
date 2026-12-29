/* N64 texture formats to the chip's tiled formats */
#include "gfx_int.h"

enum { F_RGBA, F_YUV, F_CI, F_IA, F_I };

u32 conv_format(int fmt, int siz, int ia_pal)
{
    switch (fmt) {
    case F_RGBA: return siz == 3 ? GX_TF_RGBA8 : GX_TF_RGB5A3;
    case F_CI:   return ia_pal ? GX_TF_IA8 : GX_TF_RGB5A3;
    case F_IA:   return siz == 2 ? GX_TF_IA8 : GX_TF_IA4;
    default:     return siz == 0 ? GX_TF_I4 : GX_TF_I8;
    }
}

u32 conv_size(u32 f, u32 w, u32 h)
{
    if (f == GX_TF_I4) return ((w + 7) & ~7) * ((h + 7) & ~7) / 2;
    if (f == GX_TF_I8 || f == GX_TF_IA4) return ((w + 7) & ~7) * ((h + 3) & ~3);
    return ((w + 3) & ~3) * ((h + 3) & ~3) * (f == GX_TF_RGBA8 ? 4 : 2);
}

/* 5551 to the chip's format: opaque 1555, transparent 0 aaa 4444 */
static inline u32 px5551(u32 v)
{
    return v & 1 ? 0x8000 | v >> 1 : (v >> 4 & 0xF00) | (v >> 3 & 0xF0) | (v >> 2 & 0xF);
}

/* where column x or row y comes from, with repeats and mirrors folded back */
static inline u32 fold(u32 x, u32 mask, u32 mirror)
{
    if (!mask) return x;
    if (mirror && x & mask) return mask - 1 - (x & (mask - 1));
    return x & (mask - 1);
}

static u16 pal16[256];                  /* the palette in the chip's format */

/* one texel in the chip's format. kind = fmt * 4 + siz is a constant in every copy of the loop below */
static inline __attribute__((always_inline)) u32 texel(int kind, const u8 *row, u32 x)
{
    u32 v;
    switch (kind & 3) {
    case 0: v = row[x >> 1]; v = x & 1 ? v & 15 : v >> 4; break;
    case 1: v = row[x]; break;
    default: v = ((const u16 *)row)[x];
    }
    switch (kind) {
    case F_CI * 4: case F_CI * 4 + 1: return pal16[v];
    case F_RGBA * 4 + 2: return px5551(v);
    case F_IA * 4 + 2: return (v << 8 | v >> 8) & 0xFFFF;
    case F_IA * 4 + 1: return (v << 4 | v >> 4) & 0xFF;
    case F_IA * 4: return (v & 1 ? 0xF0 : 0) | (v & 14) | v >> 3;       /* three bits of grey, one of alpha */
    }
    return v;
}

#define MAX_SIDE 1024
static u16 col[MAX_SIDE + 8];

/* fills blocks of tw by th texels; bits: size of a texel in the result */
static inline __attribute__((always_inline)) void blocks(const TexSource *s, u8 *out, u32 pw, int kind, u32 tw, u32 th, int bits)
{
    /* the halves of a 64-bit word are swapped in odd rows of data loaded in one block without a row count */
    u32 flip = !s->swap ? 0 : (kind & 3) == 0 ? 8 : (kind & 3) == 1 ? 4 : 2;
    const u8 *row[8];
    u32 odd[8];
    for (u32 y = 0; y < s->h; y += th) {
        for (u32 j = 0; j < th; j++) {
            u32 sy = fold(y + j < s->h ? y + j : s->h - 1u, s->mask_t, s->mir_t);
            row[j] = s->src + sy * s->stride;
            odd[j] = sy & 1 ? flip : 0;
        }
        for (u32 x = 0; x < pw; x += tw) {
            const u16 *c = col + x;
            __asm__ volatile("dcbz 0,%0" : : "r"(out) : "memory");      /* every byte is written: no need to read the old ones */
            if (bits == 32) __asm__ volatile("dcbz 0,%0" : : "r"(out + 32) : "memory");
            if (bits == 32) {
                u16 *o = (u16 *)out;
                for (u32 j = 0; j < 4; j++) for (u32 i = 0; i < 4; i++, o++) {
                    u32 v = ((const u32 *)row[j])[c[i] ^ odd[j]];
                    o[0] = v << 8 | v >> 24;
                    o[16] = v >> 8;
                }
                out += 64;
            } else for (u32 j = 0; j < th; j++) {
                const u8 *r = row[j];
                u32 k = odd[j];
                if (bits == 16) {
                    u16 *o = (u16 *)out;
                    o[0] = texel(kind, r, c[0] ^ k); o[1] = texel(kind, r, c[1] ^ k);
                    o[2] = texel(kind, r, c[2] ^ k); o[3] = texel(kind, r, c[3] ^ k);
                    out += 8;
                } else if (bits == 8) {
                    for (u32 i = 0; i < 8; i++) *out++ = texel(kind, r, c[i] ^ k);
                } else for (u32 i = 0; i < 8; i += 2) *out++ = texel(kind, r, c[i] ^ k) << 4 | texel(kind, r, c[i + 1] ^ k);
            }
        }
    }
}

void conv_level(const TexSource *s, u8 *out)
{
    u32 f = conv_format(s->fmt, s->siz, s->ia_pal), w = s->w, pw = (w + 7) & ~7u;
    int kind = (s->fmt == F_YUV || s->fmt > F_I ? F_I : s->fmt) * 4 + s->siz;
    for (u32 x = 0; x < pw; x++) col[x] = fold(x < w ? x : w - 1, s->mask_s, s->mir_s);
    gfx_stats.decodes++;
    gfx_stats.decode_bytes += conv_size(f, w, s->h);
    if (s->fmt == F_CI)
        for (u32 i = 0; i < (s->siz ? 256u : 16u); i++) { u32 v = s->pal[i]; pal16[i] = s->ia_pal ? v << 8 | v >> 8 : px5551(v); }
    if (f == GX_TF_RGB5A3 || f == GX_TF_IA8 || f == GX_TF_RGBA8) pw = (w + 3) & ~3u;
    switch (kind) {
    case F_CI * 4:       blocks(s, out, pw, F_CI * 4, 4, 4, 16); break;
    case F_CI * 4 + 1:   blocks(s, out, pw, F_CI * 4 + 1, 4, 4, 16); break;
    case F_RGBA * 4 + 2: blocks(s, out, pw, F_RGBA * 4 + 2, 4, 4, 16); break;
    case F_RGBA * 4 + 3: blocks(s, out, pw, F_RGBA * 4 + 3, 4, 4, 32); break;
    case F_IA * 4:       blocks(s, out, pw, F_IA * 4, 8, 4, 8); break;
    case F_IA * 4 + 1:   blocks(s, out, pw, F_IA * 4 + 1, 8, 4, 8); break;
    case F_IA * 4 + 2:   blocks(s, out, pw, F_IA * 4 + 2, 4, 4, 16); break;
    case F_I * 4:        blocks(s, out, pw, F_I * 4, 8, 8, 4); break;
    case F_I * 4 + 1:    blocks(s, out, pw, F_I * 4 + 1, 8, 4, 8); break;
    default:
        gfx_log_once(21, "gfx: texture format %u size %u", s->fmt, s->siz);
        memset(out, 0, conv_size(f, w, s->h));
    }
}
