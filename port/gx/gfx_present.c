/* Video buffers and showing them */
#include "gfx_int.h"

GXRModeObj *scr_video_mode(int ask_progressive);        /* port/platform/screen.c */

static GXRModeObj *vm;
static u32 *xfb[2];
static u32 xfb_size;
static u8 in_ram[2];                    /* N64 memory has the newest version of the picture */
static volatile s8 drawing = -1, wanted = -1;           /* number of the buffer being drawn / to be shown as soon as it is drawn */
static u8 shown;
static u8 *ram_tex;                     /* a picture from N64 memory as a texture */
static u32 top_lines;

static int number(u32 phys) { return phys == fb_picture(0) ? 0 : phys == fb_picture(1) ? 1 : -1; }

void present_init(void)
{
    if (!vm) {
        vm = scr_video_mode(0);
        xfb_size = VIDEO_PadFramebufferWidth(vm->fbWidth) * vm->xfbHeight * 2;
        for (int i = 0; i < 2; i++) {
            u32 *p = memalign(32, xfb_size);
            if (!p) plat_fatal("gfx: no memory for the screen");
            for (u32 k = 0; k < xfb_size / 4; k++) p[k] = 0x10801080;
            DCFlushRange(p, xfb_size);
            xfb[i] = p;
        }
        ram_tex = memalign(32, conv_size(GX_TF_RGB5A3, PIC_W, PIC_H));
        if (!ram_tex) plat_fatal("gfx: no memory for the screen");
    }
    drawing = wanted = -1;
}

static void show(int i)
{
    VIDEO_SetNextFramebuffer(xfb[i]);
    if (!shown) {
        shown = 1;
        VIDEO_Configure(vm);
        VIDEO_SetNextFramebuffer(xfb[i]);
        VIDEO_SetBlack(FALSE);
    }
    VIDEO_Flush();
}

/* The drawing area is 464 lines high; it goes into the middle of the video picture with black lines around it */
static void copy_to(int i)
{
    u32 lines, stride = VIDEO_PadFramebufferWidth(vm->fbWidth) * 2;
    f32 scale = (f32)vm->xfbHeight / 480;
    /* do not write into the buffer the beam is reading */
    if (shown && VIDEO_GetCurrentFramebuffer() == (void *)xfb[i]) {
        u64 t0 = plat_ticks_us();
        while (VIDEO_GetCurrentFramebuffer() == (void *)xfb[i] && VIDEO_GetNextFramebuffer() != (void *)xfb[i])
            if (plat_ticks_us() - t0 > 40000) break;
    }
    GX_SetCopyFilter(vm->aa, vm->sample_pattern, GX_TRUE, vm->vfilter);
    GX_SetDispCopySrc(0, 0, EFB_W, EFB_H);
    GX_SetDispCopyYScale(scale);
    lines = (EFB_H - 1) * 256 / (u32)(256 / scale) + 1; /* what the chip makes of it */
    if (lines > vm->xfbHeight) lines = vm->xfbHeight;
    GX_SetDispCopyDst(vm->fbWidth, lines);
    top_lines = (vm->xfbHeight - lines) / 2 & ~1u;
    GX_SetDispCopyGamma(GX_GM_1_0);
    GX_CopyDisp((u8 *)xfb[i] + top_lines * stride, GX_FALSE);
}

void present_copy(u32 phys)
{
    int i = number(phys);
    if (i < 0) { gfx_log_once(18, "gfx: %08X is not a frame buffer", phys, 0); return; }
    copy_to(i);
    in_ram[i] = 0;
    drawing = i;
}

void present_drawn(void)
{
    int i = drawing;
    drawing = -1;
    if (i >= 0 && wanted == i) { wanted = -1; show(i); }
}

void present_ram(u32 phys)
{
    int i = number(phys);
    if (i >= 0) in_ram[i] = 1;
}

void gfx_present(u32 framebuffer)
{
    u32 phys = framebuffer & 0x1FFFFFFF;
    int i = number(phys);
    if (i < 0) { gfx_log_once(19, "gfx: %08X is not a frame buffer", phys, 0); return; }
    if (in_ram[i]) {
        gpu_wait();
        gfx_draw_picture(phys, ram_tex);
        copy_to(i);
        in_ram[i] = 0;
        drawing = i;
        gpu_finish_later();
    }
    u32 level = IRQ_Disable();
    if (drawing == i) wanted = i;
    else { wanted = -1; show(i); }
    IRQ_Restore(level);
}

/* tables for present_read: brightness, colour differences, and 8 bits with overflow to the bits of a pixel */
static s16 t_y[256], t_rv[256], t_gu[256], t_gv[256], t_bu[256];
static u16 t_r[1024], t_g[1024], t_b[1024];

static void make_tables(void)
{
    for (int i = 0; i < 256; i++) {
        t_y[i] = ((i - 16) * 298 + 128) >> 8;
        t_rv[i] = ((i - 128) * 409) >> 8; t_bu[i] = ((i - 128) * 516) >> 8;
        t_gu[i] = -((i - 128) * 100) >> 8; t_gv[i] = -((i - 128) * 208) >> 8;
    }
    for (int i = 0; i < 1024; i++) {
        int v = i - 384, c = v < 0 ? 0 : v > 255 ? 31 : v >> 3;
        t_r[i] = c << 11 | 1; t_g[i] = c << 6; t_b[i] = c << 1;
    }
}

/* The finished picture from the video buffer (Y Cb Y Cr) as 16-bit N64 pixels. The chip has finished writing it. */
void present_read(u32 phys, u16 *out)
{
    int i = number(phys);
    u32 stride = VIDEO_PadFramebufferWidth(vm->fbWidth), lines = vm->xfbHeight - 2 * top_lines;
    static struct { u16 y, c; } step[PIC_W];            /* byte offsets in a line */
    const u16 *red = t_r + 384, *green = t_g + 384, *blue = t_b + 384;
    if (i < 0) return;
    if (drawing == i) gpu_wait();
    if (in_ram[i]) { u16 *p = N64_PTR(0x80000000 | phys); if (p != out) memcpy(out, p, PIC_W * PIC_H * 2); return; }
    if (!t_r[1023]) make_tables();
    for (int x = 0; x < PIC_W; x++) { int e = (2 * x + 1) * EFB_W / (2 * PIC_W); step[x].y = e * 2; step[x].c = (e & ~1) * 2 + 1; }
    DCInvalidateRange(xfb[i], xfb_size);
    for (int y = 0; y < PIC_H; y++) {
        const u8 *row = (const u8 *)xfb[i] + (top_lines + (2 * y + 1) * lines / (2 * PIC_H)) * stride * 2;
        for (int x = 0; x < PIC_W; x++) {
            const u8 *c = row + step[x].c;
            s32 lum = t_y[row[step[x].y]], cb = c[0], cr = c[2];
            *out++ = red[lum + t_rv[cr]] | green[lum + t_gu[cb] + t_gv[cr]] | blue[lum + t_bu[cb]];
        }
    }
}
