/* Game code in which the processor reads or changes pictures. On the N64 they are plain memory; here the renderer keeps them
 * in the graphics chip, so it is asked for them first. Pictures: two frame buffers of 292 by 216 pixels at 0x8002AAE8 and the
 * depth buffer at 0x800BE9C4, 16 bits a pixel. */
#include "rt.h"

#define FRAME_BUFFERS 0x8002AAE8u
#define DEPTH_BUFFER  W32(0x800BE9C4)
#define WIDTH         ((s32)W32(0x800BE620))
#define HEIGHT        ((s32)W32(0x800BE624))
#define PICTURE_SIZE  0x1ECC0u

static u16 depth_at(s32 x, s32 y)
{
    u32 a = DEPTH_BUFFER + (y * WIDTH + x) * 2;
    gfx_sync_to_ram(a, 2);
    return *(volatile u16 *)N64_PTR(a);
}

/* list 0x800DDD64: position +0xC and +0x10, depth to +0x2A, next +0x24 */
void hle_lens_flares_read_depth(void)
{
    for (u32 p = W32(0x800DDD64); p; p = W32(p + 0x24)) {
        f32 x = *(f32 *)N64_PTR(p + 0xC), y = *(f32 *)N64_PTR(p + 0x10);
        if (x >= 0 && x < (f32)WIDTH && y >= 0 && y < (f32)HEIGHT) *(u16 *)N64_PTR(p + 0x2A) = depth_at((s32)x, (s32)y);
    }
}

/* effects of the four types listed at 0x800A5168: one sample for each view */
void hle_glare_effects_read_depth(void)
{
    s32 last = W32(0x80082FA0);         /* number of views - 1 */
    for (u32 lists = 0x800DCE50; lists != 0x800DD190; lists += 0x1A0)
        for (int k = 0; k < 4; k++)
            for (u32 e = W32(lists + 4 * W32(0x800A5168 + 4 * k)); e; e = W32(e + 8)) {
                u32 flags = W32(e + 0x58);
                if (!(flags & 0x2000)) continue;
                W32(e + 0x15C) = W32(e + 0x160) = 0;
                if (!(flags & 0x10)) continue;
                for (s32 v = 0; v <= last; v++) {
                    s32 x = W32(e + 0x134 + 4 * v), y = W32(e + 0x144 + 4 * v);
                    int in = x >= 0 && x < WIDTH && y >= 0 && y < HEIGHT;
                    *(u16 *)N64_PTR(e + 0x15C + 2 * v) = in ? depth_at(x, y) : 0x7FFF;
                }
            }
}

/* effects that change the finished picture just before it is shown: a1 is the frame buffer */
void hook_pixelate_area_draw(u32 a0, u32 fb, u32 a2, u32 a3)      { (void)a0; (void)a2; (void)a3; gfx_sync_to_ram(fb, PICTURE_SIZE); }
void hook_aim_lens_copy(u32 a0, u32 fb, u32 a2, u32 a3)           { (void)a0; (void)a2; (void)a3; gfx_sync_to_ram(fb, PICTURE_SIZE); }
void hook_framebuffer_grey_effect(u32 a0, u32 fb, u32 a2, u32 a3) { (void)a0; (void)a2; (void)a3; gfx_sync_to_ram(fb, PICTURE_SIZE); }
