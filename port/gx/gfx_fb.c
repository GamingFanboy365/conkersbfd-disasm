/* Colour images other than the picture itself, pictures used as textures, and pixels or depths the game reads back */
#include "gfx_int.h"

#define PICTURES 0x2AAE8u               /* the game's table of its two frame buffers */
#define DEPTH_PTR 0xBE9C4u
#define PIC_BYTES (PIC_W * PIC_H * 2)
#define SMALL_BYTES (SIDE_H * SIDE_H)
#define RING 8                          /* copies of the small picture (character shadows), used in turn */

static u8 *small_tex, *snap_tex, *read_buf, *waste;
static u32 small_addr, small_next;
static u8 small_new, small_have, main_new, main_any;
static u32 snap_addr;                   /* N64 address the copy of the picture stands for; 0 = none */
static u32 ram_copy;                    /* picture already converted to N64 memory in this task */

#define READ_SIZE (64 * 1024)
#define WASTE_BYTES (320 * 264 / 2)
#define READS 24
typedef struct { u32 dst, at, n; u16 x, left, width; u8 line, depth; } Read;
static Read rd[READS];
static u32 reads, read_at;
static volatile u16 token_seen;
static u16 token;

u32 fb_picture(int i) { return *(u32 *)N64_PTR(0x80000000 + PICTURES + 4 * i) & 0xFFFFFF; }
static u32 depth_buffer(void) { return *(u32 *)N64_PTR(0x80000000 + DEPTH_PTR) & 0xFFFFFF; }

static int in_picture(u32 a, int *x, int *y)        /* returns 1 or 2, or 0 */
{
    for (int i = 0; i < 2; i++) {
        u32 p = fb_picture(i);
        if (p && a >= p && a < p + PIC_BYTES) { *x = (a - p) / 2 % PIC_W; *y = (a - p) / 2 / PIC_W; return i + 1; }
    }
    return 0;
}

static void on_token(u16 t) { token_seen = t; }

void fb_reset(void)
{
    if (!small_tex) {
        small_tex = memalign(32, SMALL_BYTES * RING);
        snap_tex = memalign(32, SNAP_W * SNAP_H * 2);
        read_buf = memalign(32, READ_SIZE);
        waste = memalign(32, WASTE_BYTES);
        if (!small_tex || !snap_tex || !read_buf || !waste) plat_fatal("gfx: no memory for copies");
        memset(small_tex, 0, SMALL_BYTES * RING);
        memset(snap_tex, 0, SNAP_W * SNAP_H * 2);
        /* from now on only the chip writes here */
        DCFlushRange(small_tex, SMALL_BYTES * RING);
        DCFlushRange(snap_tex, SNAP_W * SNAP_H * 2);
        DCFlushRange(read_buf, READ_SIZE);
        DCFlushRange(waste, WASTE_BYTES);
    }
    reads = read_at = 0;
    snap_addr = 0; small_have = 0;
    GX_SetDrawSyncCallback(on_token);
}

void fb_begin(void)
{
    g.target = (Target){ 0, PIC_W, 2, T_MAIN };
    small_new = main_new = main_any = 0;
    g.main_addr = 0;
    ram_copy = 0;
    reads = read_at = 0;
}

void fb_set_target(u32 w0, u32 addr)
{
    Target t = { addr, (w0 & 0xFFF) + 1, w0 >> 19 & 3, T_COPY };
    int x, y;
    if (t.siz == 2 && in_picture(addr, &x, &y)) { t.kind = T_MAIN; g.main_addr = addr; }
    else if (addr == depth_buffer()) t.kind = T_DEPTH;
    else if (t.siz < 2 && t.width <= SIDE_H) {
        t.kind = T_SMALL;
        if (small_addr != addr) small_have = 0;
        small_addr = addr;
    }
    if (t.kind != g.target.kind) g.dirty |= D_VIEW | D_PROJ | D_SCISSOR | D_MODE;
    if (t.kind == T_MAIN && g.target.kind != T_MAIN) g.rect_mode = 0;
    g.dirty |= D_VIEW;
    g.target = t;
}

void fb_drawn_into(void)
{
    if (g.target.kind == T_SMALL) small_new = 1;
    else { main_new = main_any = 1; }
}

/* copies part of the drawing area into memory; the next texture fetch waits for it */
static void copy_out(void *dst, int x, int y, int w, int h, int dw, int dh, u32 format)
{
    GX_SetCopyFilter(GX_FALSE, 0, GX_FALSE, 0);
    GX_SetTexCopySrc(x, y, w, h);
    GX_SetTexCopyDst(dw, dh, format, dw != w);
    GX_CopyTex(dst, GX_FALSE);
    GX_PixModeSync();
    gfx_stats.snaps++;
}

/* The chip clears what it copies, so a copy in its smallest format is made that nobody looks at. Only depth is cleared when colours
 * are not to be written. Copies start and end at even pixels. */
void fb_clear(int x0, int y0, int x1, int y1, int colour)
{
    x0 &= ~1; y0 &= ~1; x1 = (x1 + 1) & ~1; y1 = (y1 + 1) & ~1;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > EFB_W) x1 = EFB_W;
    if (y1 > EFB_H + SIDE_H) y1 = EFB_H + SIDE_H;
    if (x1 <= x0 || y1 <= y0) return;
    GX_SetCopyClear((GXColor){ 0, 0, 0, 0 }, 0xFFFFFF);
    GX_SetColorUpdate(colour ? GX_TRUE : GX_FALSE);
    GX_SetZMode(GX_TRUE, GX_ALWAYS, GX_TRUE);
    GX_SetCopyFilter(GX_FALSE, 0, GX_FALSE, 0);
    GX_SetTexCopySrc(x0, y0, x1 - x0, y1 - y0);
    GX_SetTexCopyDst((x1 - x0) / 2, (y1 - y0) / 2, GX_TF_I4, GX_TRUE);
    GX_CopyTex(waste, GX_TRUE);
    GX_PixModeSync();
    GX_SetColorUpdate(GX_TRUE);
    g.dirty |= D_MODE;
}

static void take_picture(u32 stands_for)
{
    copy_out(snap_tex, 0, 0, EFB_W, EFB_H, SNAP_W, SNAP_H, GX_TF_RGB565);
    tex_changed();
    snap_addr = stands_for;
}

int fb_surface(u32 a, Surface *o)
{
    int x, y, i;
    if (small_addr && a >= small_addr && a < small_addr + SMALL_BYTES && (small_new || small_have)) {
        if (small_new) {
            small_next = (small_next + 1) % RING;
            copy_out(small_tex + small_next * SMALL_BYTES, 0, SIDE_Y, SIDE_H, SIDE_H, SIDE_H, SIDE_H, GX_CTF_R8);
            tex_changed();
            small_new = 0; small_have = 1;
        }
        a -= small_addr;
        *o = (Surface){ small_tex + small_next * SMALL_BYTES, SIDE_H, SIDE_H, GX_TF_I8, 1.0f / SIDE_H, (f32)(a % SIDE_H) / SIDE_H, 1.0f / SIDE_H, (f32)(a / SIDE_H) / SIDE_H };
        return 1;
    }
    i = in_picture(a, &x, &y);
    if (i && fb_picture(i - 1) == g.target.addr) {      /* the picture being drawn */
        if (main_new) { take_picture(g.target.addr); main_new = 0; }
        if (snap_addr != g.target.addr) return 0;
    } else if (i) {
        if (ram_copy != (u32)i) { present_read(fb_picture(i - 1), N64_PTR(0x80000000 | fb_picture(i - 1))); ram_copy = i; }
        return 0;
    } else if (snap_addr && a >= snap_addr && a < snap_addr + PIC_BYTES) { x = (a - snap_addr) / 2 % PIC_W; y = (a - snap_addr) / 2 / PIC_W; }
    else return 0;
    *o = (Surface){ snap_tex, SNAP_W, SNAP_H, GX_TF_RGB565, 1.0f / PIC_W, (f32)x / PIC_W, 1.0f / PIC_H, (f32)y / PIC_H };
    return 1;
}

/* asks the chip for n pixels of one row; fb_end stores them in N64 memory */
static void read_row(int x, int y, int n, u32 dst, int depth)
{
    int left = (int)(x * SCALE_X) & ~3, right = ((int)((x + n) * SCALE_X) + 3) & ~3, line = (int)((y + 0.5f) * SCALE_Y), top = line & ~3;
    u32 size;
    if (right > EFB_W) right = EFB_W;
    if (right - left < 16) { right = left + 16; if (right > EFB_W) { right = EFB_W; left = right - 16; } }
    size = (right - left) * 4 * (depth ? 4 : 2);
    if (reads == READS || read_at + size > READ_SIZE) { gfx_log_once(16, "gfx: too many pixels read back", 0, 0); return; }
    rd[reads++] = (Read){ dst, read_at, n, x, left, right - left, line & 3, depth };
    copy_out(read_buf + read_at, left, top, right - left, 4, right - left, 4, depth ? GX_TF_Z24X8 : GX_TF_RGB565);
    GX_SetDrawSync(++token);
    read_at += (size + 31) & ~31;
}

int fb_copy_rect(int x0, int y0, int x1, int y1, int tile, int s, int t)
{
    int x, y, i;
    u32 src, z, dst;
    if (g.target.kind != T_DEPTH && g.target.kind != T_COPY) return 0;
    src = tex_source(tile);
    if (!src) return 0;
    if (y1 > (g.sc[3] + 3) >> 2) y1 = (g.sc[3] + 3) >> 2;
    dst = g.target.addr + (((y0 * g.target.width + x0) << g.target.siz) >> 1);
    z = depth_buffer();
    if (src >= z && src < z + PIC_BYTES && g.target.kind == T_COPY) {
        x = (src - z) / 2 % PIC_W + s; y = (src - z) / 2 / PIC_W + t;
        for (i = y0; i < y1; i++, y++, dst += g.target.width * 2) read_row(x, y, x1 - x0 > PIC_W ? PIC_W : x1 - x0, dst, 1);
        return 1;
    }
    i = in_picture(src, &x, &y);
    if (!i) return 0;
    if ((x1 - x0) * (y1 - y0) <= 32) {
        for (; y0 < y1; y0++, y++, dst += g.target.width * 2) read_row(x + s, y + t, x1 - x0, dst, 0);
        return 1;
    }
    if (g.target.kind == T_COPY && main_any) {          /* the picture so far is kept for motion blur */
        if (main_new || snap_addr != g.target.addr) { take_picture(g.target.addr); main_new = 0; }
        return 1;
    }
    /* a finished picture is copied: the processor will work on it, so it goes to N64 memory */
    if (!ram_copy) { present_read(fb_picture(i - 1), N64_PTR(0x80000000 | g.target.addr)); ram_copy = i; }
    return 1;
}

/* N64 depth: 3 bits exponent, 11 bits mantissa, 2 bits slope (left zero) */
u16 fb_depth16(u32 z)
{
    u32 e = 0;
    if (state_squeezed()) z = z < 0xE00000 ? 0 : (z - 0xE00000) << 3;
    z >>= 6;
    while (e < 7 && z & (0x20000 >> e)) e++;
    return e << 13 | (z >> (e < 6 ? 6 - e : 0) & 0x7FF) << 2;
}

void fb_end(void)
{
    if (!reads) return;
    GX_Flush();
    u64 t0 = plat_ticks_us();
    while (token_seen != token)
        if (plat_ticks_us() - t0 > 200000) { plat_log("gfx: no answer for pixels read back\n"); reads = 0; return; }
    DCInvalidateRange(read_buf, (read_at + 31) & ~31);
    for (u32 i = 0; i < reads; i++) {
        const Read *r = &rd[i];
        for (u32 k = 0; k < r->n; k++) {
            int e = (int)((r->x + k + 0.5f) * SCALE_X) - r->left;
            if (e < 0) e = 0;
            if (e >= r->width) e = r->width - 1;
            const u8 *b = read_buf + r->at;
            u16 v;
            if (r->depth) {
                b += (e >> 2) * 64 + r->line * 8 + (e & 3) * 2;     /* 4x4 pixels: 32 bytes x and z high, 32 bytes z middle and low */
                v = fb_depth16(b[1] << 16 | b[32] << 8 | b[33]);
            } else {
                u32 c = *(const u16 *)(b + (e >> 2) * 32 + r->line * 8 + (e & 3) * 2);
                v = (c & 0xFFC0) | (c & 0x1F) << 1 | 1;
            }
            if (ram_ok(r->dst + k * 2, 2)) *(u16 *)N64_PTR(0x80000000 | (r->dst + k * 2)) = v;
        }
    }
    reads = 0;
}

void gfx_sync_to_ram(u32 address, u32 length)
{
    u32 a = address & 0x1FFFFFFF, z = depth_buffer(), last;
    int x, y, i;
    if (a >= z && a < z + PIC_BYTES) {
        a = (a - z) / 2;
        if (length > 64) { gfx_log_once(17, "gfx: depth buffer wanted, %u bytes", length, 0); return; }
        gpu_wait();
        for (last = a + (length + 1) / 2; a < last; a++) {
            u32 v;
            GX_PeekZ((a % PIC_W + 0.5f) * SCALE_X, (a / PIC_W + 0.5f) * SCALE_Y, &v);
            *(u16 *)N64_PTR(0x80000000 | (z + a * 2)) = fb_depth16(v & 0xFFFFFF);
        }
        return;
    }
    i = in_picture(a, &x, &y);
    if (!i) return;
    gpu_wait();
    a = fb_picture(i - 1);
    present_read(a, N64_PTR(0x80000000 | a));
    present_ram(a);
}
