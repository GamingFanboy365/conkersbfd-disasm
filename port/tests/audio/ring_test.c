/* Runs the sound queue (ai_ring.c) against a simulated DMA and a simulated game loop. Checks that the queue never runs dry or
 * over, that clock differences are followed, and that no step is heard at start, pause and restart. */
#include "../../audio/audio_int.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static f64 now, block_end, dma_hz;         /* seconds */
static const u32 *playing, *next_block;
static s16 *rec; static u32 rec_n, rec_max;

void ai_hw_flush(const void *p, u32 n) { if ((uintptr_t)p & 31 || n & 31) { printf("unaligned flush\n"); exit(1); } }
u32 ai_hw_frames(void) { return (u32)((block_end - now) * dma_hz) + AI_BLOCK; }

/* The hardware reads a block while it plays, so it is copied at the end of its time. */
static void run_until(f64 t)
{
    while (block_end <= t) {
        now = block_end;
        for (int i = 0; i < AI_BLOCK && rec_n < rec_max; i++) { rec[rec_n * 2] = (s16)playing[i]; rec[rec_n++ * 2 + 1] = (s16)(playing[i] >> 16); }
        playing = next_block; next_block = ring_next_block();
        block_end += AI_BLOCK / dma_hz;
    }
    now = t;
}

static int run(const char *name, f64 hz, f64 fps, f64 seconds, f64 jitter, f64 stall_at, f64 stall, u32 allowed)
{
    static s16 pcm[1024 * 2];
    f64 phase = 0, t = 0;
    u32 pushes = 0, refused = 0, shorts = 0, lo = ~0u, hi = 0, step = 0;
    dma_hz = hz; now = 0; rec_max = (u32)(seconds * hz); rec_n = 0; rec = malloc(rec_max * 4);
    ring_init(48043); ring_set_input_rate(22047);
    playing = ring_next_block(); next_block = ring_next_block(); block_end = AI_BLOCK / hz;
    u32 frames = 736;
    srand(1);
    for (int f = 0; t < seconds; f++) {
        f64 late = jitter * rand() / RAND_MAX;
        t = f / fps + late;
        if (stall && t >= stall_at && t < stall_at + stall) continue;
        run_until(t);
        /* as the game: look at the length, hand over the buffer, choose the size of the next one */
        u32 left = ring_frames_left();
        if (f > 60) { if (left < lo) lo = left; if (left > hi) hi = left; }
        for (u32 i = 0; i < frames; i++) {
            phase += 440.0 / 22047; if (phase >= 1) phase -= 1;
            pcm[i * 2] = (s16)lrint(16000 * sin(6.283185307 * phase)); pcm[i * 2 + 1] = (s16)-pcm[i * 2];
        }
        if (ring_push(pcm, frames)) refused++; else pushes++;
        frames = left >= 249 ? 552 : 736; shorts += frames == 552;
    }
    /* 16000 at 440 Hz moves by 921 a sample at most; the filter overshoots a little at the start */
    s32 worst_ch = 0; u32 wrong = 0;
    for (u32 i = 1; i < rec_n; i++) {
        u32 d = (u32)abs(rec[i * 2] - rec[i * 2 - 2]); if (d > step) step = d;
        s32 x = abs(rec[i * 2] + rec[i * 2 + 1]); if (x > worst_ch) worst_ch = x;
        if (x > 1) wrong++;
    }
    int ok = ring_underruns <= allowed && !refused && step <= 1000 && !wrong;
    printf("%-34s pushes %u (%u short) refused %u, underruns %u, length seen %u to %u, largest step %u: %s\n", name, (unsigned)pushes,
           (unsigned)shorts, (unsigned)refused, (unsigned)ring_underruns, (unsigned)lo, (unsigned)hi, (unsigned)step, ok ? "ok" : "BAD");
    free(rec);
    return !ok;
}

int main(void)
{
    int bad = 0;
    bad |= run("even frames", 48043, 59.94 / 2, 300, 0, 0, 0, 0);
    bad |= run("DMA 0.1 % fast", 48043 * 1.001, 59.94 / 2, 300, 0, 0, 0, 0);
    bad |= run("DMA 0.1 % slow", 48043 * 0.999, 59.94 / 2, 300, 0, 0, 0, 0);
    bad |= run("frames up to 30 ms late", 48043, 59.94 / 2, 300, 0.030, 0, 0, 0);
    bad |= run("one frame missing", 48043, 59.94 / 2, 20, 0, 10, 0.030, 0);
    bad |= run("pause of 2 s, then on", 48043, 59.94 / 2, 20, 0, 10, 2, 1);
    bad |= run("game at 24 frames/s (too slow)", 48043, 24, 60, 0, 0, 0, ~0u);
    bad |= run("game at 50/2 frames/s", 48043, 25, 60, 0, 0, 0, ~0u);
    return bad;
}
