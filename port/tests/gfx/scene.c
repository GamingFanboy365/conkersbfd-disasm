/* Draws one captured graphics task: N64 memory and the OSTask are linked in (scene.S). For Dolphin and the console. */
#include <gccore.h>
#include <ogc/lwp_watchdog.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include "../../gx/gfx_int.h"

extern const u8 scene_ram[], scene_task[];

void plat_log(const char *f, ...)
{
    char s[256];
    va_list a;
    va_start(a, f); vsnprintf(s, sizeof s, f, a); va_end(a);
    SYS_Report("%s", s);
}
void plat_fatal(const char *f, ...)
{
    char s[256];
    va_list a;
    va_start(a, f); vsnprintf(s, sizeof s, f, a); va_end(a);
    SYS_Report("FATAL %s\n", s);
    for (;;) VIDEO_WaitVSync();
}
u64 plat_ticks_us(void) { return ticks_to_microsecs(gettime()); }

#ifndef FRAMES
#define FRAMES 3
#endif

#ifdef TEST_PAUSE
/* The first frame of the pause screen: the finished picture goes to the memory of the depth buffer and is drawn from there */
static u32 *copy_picture(u32 *p, u32 from)
{
    *p++ = 0xEF000CFF; *p++ = 0x0F0A4000;
    *p++ = 0xFCFFFFFF; *p++ = 0xFFFCF279;
    *p++ = 0xD7000002; *p++ = 0xFFFFFFFF;
    for (u32 y = 0; y < PIC_H; y += 16)
        for (u32 x = 0; x < PIC_W; x += 128) {
            u32 r = x + 127 < PIC_W ? x + 127 : PIC_W - 1, b = y + 15 < PIC_H ? y + 15 : PIC_H - 1;
            *p++ = 0xFD100123; *p++ = from;
            *p++ = 0xF5104000; *p++ = 0x07000000;
            *p++ = 0xF4000000 | x << 14 | y << 2; *p++ = 0x07000000 | r << 14 | b << 2;
            *p++ = 0xF5104000; *p++ = 0;
            *p++ = 0xF2000000 | x << 14 | y << 2; *p++ = r << 14 | b << 2;
            *p++ = 0xE4000000 | (r + 1) << 14 | (b + 1) << 2; *p++ = x << 14 | y << 2;
            *p++ = 0xE1000000; *p++ = x << 21 | y << 5;
            *p++ = 0xF1000000; *p++ = 0x04000400;
        }
    return p;
}
static void pause_frame(N64Task task, u32 from, u32 to)
{
    u32 *p = N64_PTR(0x80300000), z = *(u32 *)0x800BE9C4;
    *p++ = 0xFF100123; *p++ = z;
    *p++ = 0xED000000; *p++ = PIC_W << 14 | PIC_H << 2;
    p = copy_picture(p, 0x80000000 | from);
    *p++ = 0xFF100123; *p++ = 0x80000000 | to;
    p = copy_picture(p, z);
    *p++ = 0xDF000000; *p++ = 0;
    task.data_ptr = 0x80300000;
    gfx_run_task(&task);
}
#endif

int main(void)
{
    N64Task task;
    u32 fb = 0;
    VIDEO_Init();
    memcpy(&task, scene_task, sizeof task);
    gfx_init();
    for (int i = 0; i < FRAMES; i++) {
        memcpy((void *)0x80003100, scene_ram + 0x3100, 0x400000 - 0x3100);
        u64 t0 = plat_ticks_us(), t1, t2;
        gfx_run_task(&task);
        t1 = plat_ticks_us();
        gpu_wait();
        t2 = plat_ticks_us();
        const GfxStats *s = &gfx_stats;
        plat_log("frame %d: cpu %u us, all %u us, cmds %u tris %u sent %u verts %u lit %u rects %u begins %u state %u stages %u binds %u decodes %u (%u bytes) shaders %u copies %u evicted %u pool %u\n",
                 i, (u32)(t1 - t0), (u32)(t2 - t0), s->cmds, s->tris, s->tris_sent, s->verts, s->lit, s->rects, s->begins, s->state, s->stages, s->binds, s->decodes, s->decode_bytes, s->shaders,
                 s->snaps, s->evictions, tex_pool_used);
        fb = g.main_addr ? g.main_addr : fb_picture(0);
#ifdef TEST_SYNC
        /* what the game's picture effects do: read and change the finished picture in N64 memory */
        u64 t = plat_ticks_us();
        gfx_sync_to_ram(0x80000000 | fb, PIC_W * PIC_H * 2);
        plat_log("picture to memory: %u us\n", (u32)(plat_ticks_us() - t));
        u16 *p = N64_PTR(0x80000000 | fb);
        for (int y = 60; y < 150; y++) for (int x = 80; x < 200; x++) {
            u32 v = p[y * PIC_W + x], m = ((v >> 11) + (v >> 6 & 31) + (v >> 1 & 31)) / 3;
            p[y * PIC_W + x] = m << 11 | m << 6 | m << 1 | 1;
        }
#endif
#ifdef TEST_DEPTH
        u32 z = *(u32 *)0x800BE9C4;
        for (int y = 10; y < PIC_H; y += 40) {
            u32 v[6];
            u64 t = plat_ticks_us();
            for (int x = 0; x < 6; x++) { u32 a = z + (y * PIC_W + 20 + x * 50) * 2; gfx_sync_to_ram(a, 2); v[x] = *(u16 *)N64_PTR(a); }
            plat_log("depth row %d: %04X %04X %04X %04X %04X %04X in %u us\n", y, v[0], v[1], v[2], v[3], v[4], v[5], (u32)(plat_ticks_us() - t));
        }
#endif
#ifdef TEST_PAUSE
        {
            u32 other = fb == fb_picture(0) ? fb_picture(1) : fb_picture(0);
            u64 t = plat_ticks_us();
            pause_frame(task, fb, other);
            plat_log("pause picture: %u us\n", (u32)(plat_ticks_us() - t));
            fb = other;
        }
#endif
#ifdef ROW_ADDRESS
        /* a depth row that the display list copied, next to the same pixels read one by one */
        for (int x = 4; x < PIC_W; x += 40) {
            u32 a = *(u32 *)0x800BE9C4 + (ROW_Y * PIC_W + x) * 2;
            gfx_sync_to_ram(a, 2);
            plat_log("depth x %d: copied %04X, single %04X\n", x, ((u16 *)ROW_ADDRESS)[x], *(u16 *)N64_PTR(a));
        }
#endif
        gfx_present(0x80000000 | fb);
#ifdef TEST_HANG
        /* as if the chip never answered: the next task has to notice, reset it and go on */
        if (i == 0) { GX_SetDrawDoneCallback(0); gfx_run_task(&task); }
#endif
        VIDEO_WaitVSync(); VIDEO_WaitVSync();
    }
    plat_log("SCENE DONE\n");
    for (;;) VIDEO_WaitVSync();
}
