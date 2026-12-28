/* GameCube test of the audio code. With a capture (built in through CAPTURE, never part of the repository) it measures every
 * task with the time base, compares the sound with the reference and then plays the capture at the game's pace. Without one
 * it only plays the tones of audio_hwtest. Results go to SYS_Report and to the screen. */
#include "../../audio/audio_int.h"
#include <gccore.h>
#include <ogc/lwp_watchdog.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef CAPTURE
__asm__(".section .rodata\n.balign 32\ncap_start: .incbin \"" CAPTURE "\"\ncap_end: .text\n");
extern const u8 cap_start[], cap_end[];
#endif

#define SAY(...) do { SYS_Report(__VA_ARGS__); printf(__VA_ARGS__); } while (0)

static void screen(void)
{
    VIDEO_Init();
    GXRModeObj *m = VIDEO_GetPreferredMode(NULL);
    void *fb = MEM_K0_TO_K1(SYS_AllocateFramebuffer(m));
    console_init(fb, 20, 20, m->fbWidth, m->xfbHeight, m->fbWidth * VI_DISPLAY_PIX_SZ);
    VIDEO_Configure(m); VIDEO_SetNextFramebuffer(fb); VIDEO_SetBlack(FALSE); VIDEO_Flush(); VIDEO_WaitVSync(); VIDEO_WaitVSync();
}

#ifdef CAPTURE
static u32 rd(const u8 **p) { u32 v; memcpy(&v, *p, 4); *p += 4; return v; }

static void tasks(int play)
{
    static s16 pcm[4 * SUBFRAME * 2];
    const u8 *p = cap_start;
    u32 n = 0, us_max = 0, samples = 0, wrong = 0, worst = 0, other = 0, other_worst = 0, late = 0, short_frames = 0; u64 total = 0;
    while (p + 72 <= cap_end) {
        N64Task t;
        if (rd(&p) != 0x5441534B) { SAY("bad capture\n"); return; }
        rd(&p); memcpy(&t, p, 64); p += 64;
        while (*p == 'R') {
            u32 k = rd(&p) & 0xFFFFFF, a = rd(&p);
            memcpy(N64_PHYS(a), p, k); p += k;
            /* On the console the N64 memory a task reads is mostly not in the cache. */
            DCFlushRange(N64_PHYS(a & ~31u), (k + 63) & ~31u);
        }
        u64 t0 = gettime();
        audio_run_task(&t);
        u32 us = ticks_to_nanosecs(gettime() - t0) / 1000;
        total += us; if (us > us_max) us_max = us;
        const u32 *l = N64_PHYS(t.data_ptr); u32 frames = 0;
        for (u32 i = 0; i + 3 < t.data_size / 4; i += 2)
            if (l[i] >> 24 == 0xD && frames < 4 * SUBFRAME) {
                memcpy(pcm + frames * 2, N64_PHYS(l[i + 3]), SUBFRAME * 4); frames += SUBFRAME; samples += SUBFRAME * 2;
            }
        while (*p == 'W') {
            u32 k = rd(&p) & 0xFFFFFF, a = rd(&p);
            for (u32 j = 0; !play && j < k; j += 2) {
                s32 d = *(s16 *)N64_PHYS(a + j) - (s16)(p[j] << 8 | p[j + 1]);
                int sound = 0, unused = 0;
                if (!d) continue;
                for (u32 i = 0; i + 3 < t.data_size / 4; i += 2) {
                    if (l[i] >> 24 == 0xD && a + j - (l[i + 3] & 0x3FFFFF) < SUBFRAME * 4) sound = 1;
                    if (l[i] >> 24 == 5 && a + j - (l[i] & 0x3FFFF8) - 10 < 6) unused = 1;     /* rest of a resampler state */
                }
                if (unused) continue;
                u32 q = (u32)abs(d);
                if (sound) { wrong++; if (q > worst) worst = q; } else { other++; if (q > other_worst) other_worst = q; }
            }
            p += k;
        }
        rd(&p); rd(&p); n++;
        if (play && frames) {
            u32 vs = 0;
            while (ring_push(pcm, frames)) VIDEO_WaitVSync();
            while (ring_frames_left() > 248) { VIDEO_WaitVSync(); vs++; }
            if (!vs) late++;
            if (frames < 736) short_frames++;
        }
    }
    if (play) SAY("played %u tasks, %u short, %u without a wait, %u underruns\n", n, short_frames, late, ring_underruns);
    else SAY("%u tasks: average %u us, longest %u us; %u samples, %u differ, largest %u; states: %u differ, largest %u\n", n,
             (u32)(total / n), us_max, samples, wrong, worst, other, other_worst);
}
#endif

int main(void)
{
    screen();
    audio_init();
    SAY("audio test\n");
#ifdef CAPTURE
    tasks(0);
    tasks(1);
#endif
    u64 t0 = gettime();
    audio_hwtest();
    SAY("tones: %u ms, %u underruns\n", (u32)ticks_to_millisecs(gettime() - t0), ring_underruns);
    /* Late frames: nothing is queued for a while, then the sound goes on. */
    for (int i = 0; i < 30; i++) VIDEO_WaitVSync();
    SAY("after a pause: %u underruns\n", ring_underruns);
    audio_hwtest();
    audio_stop();
    SAY("audio test done\n");
    for (;;) VIDEO_WaitVSync();
}
