/* Sound output that does not depend on the hardware. The game hands over buffers at its own rate (22,047 Hz). They are copied
 * at once, brought to the DMA rate with an 8-tap filter and cut into blocks for the DMA.
 *
 * The N64 has at most two buffers waiting and the game keeps the queue short by looking at AI_LEN. Here a reserve is kept in
 * addition and not shown to the game, so the sound goes on when the audio thread runs late. The video and the audio clock of
 * a console are never exactly in step: the resampler follows the fill level by up to 0.4 %, which cannot be heard. */
#include "audio_int.h"
#include <math.h>
#include <string.h>

#define PHASES 128
#define TAPS 8
#define MAX_PUSH 1024             /* the game's buffers have up to 820 frames */
#define FADE 128                  /* frames of fade-in after silence */

static u32 blocks[AI_BLOCKS][AI_BLOCK] __attribute__((aligned(32)));
static u32 fade_block[AI_BLOCK] __attribute__((aligned(32)));
static u32 silent_block[AI_BLOCK] __attribute__((aligned(32)));
static volatile u32 head, tail;   /* blocks finished, blocks given to the hardware */
static volatile u32 last_frame;   /* last frame of the newest block the hardware has */
static volatile u32 dry;          /* set by the interrupt when it found no block */
volatile u32 ring_underruns;

static f32 filter[PHASES][TAPS] __attribute__((aligned(32)));
static u32 input[TAPS + MAX_PUSH] __attribute__((aligned(32)));     /* TAPS frames from before, then the new ones */
static u32 out_rate, in_rate, step, step_now, pos;
static u32 filled;                /* frames in the block being filled */
static u32 fade_left;
static s32 drift;                 /* smoothed fill level error, times 16 */

#ifdef AUDIO_GC
u32 ps_fir(u32 *out, const u32 *in, const f32 *table, u32 pos, u32 step, u32 count);
#else
static s32 round_clip(f32 v) { v += v >= 0 ? 0.5f : -0.5f; return v >= 32767.0f ? 32767 : v <= -32768.0f ? -32768 : (s32)v; }

/* Frames are left << 16 | right in memory order; the DMA wants the right channel first. */
static u32 ps_fir(u32 *out, const u32 *in, const f32 *table, u32 p, u32 st, u32 count)
{
    while (count--) {
        const u32 *x = in + (p >> 16);
        const f32 *c = table + (p >> 9 & (PHASES - 1)) * TAPS;
        f32 l = 0, r = 0;
        for (int i = 0; i < TAPS; i++) { l += (s16)(x[i] >> 16) * c[i]; r += (s16)x[i] * c[i]; }
        *out++ = (u32)round_clip(r) << 16 | (u16)round_clip(l);
        p += st;
    }
    return p;
}
#endif

static f32 bessel(f32 x)
{
    f32 sum = 1, term = 1;
    for (int k = 1; k < 16; k++) { term *= (x / 2 / (f32)k) * (x / 2 / (f32)k); sum += term; }
    return sum;
}

/* Sinc with a Kaiser window: 0.2 dB down at 8 kHz, 1 dB at 9 kHz, more than 45 dB down above 16 kHz */
static void make_filter(void)
{
    for (int p = 0; p < PHASES; p++) {
        f32 sum = 0;
        for (int i = 0; i < TAPS; i++) {
            const f32 x = (f32)(i - (TAPS / 2 - 1)) - ((f32)p + 0.5f) / PHASES, w = x / (TAPS / 2), a = 3.14159265f * x;
            filter[p][i] = sinf(a) / a * bessel(4 * sqrtf(1 - w * w)) / bessel(4);     /* x is never 0 */
            sum += filter[p][i];
        }
        for (int i = 0; i < TAPS; i++) filter[p][i] /= sum;
    }
}

void ring_init(u32 out_hz)
{
    memset(blocks, 0, sizeof blocks);
    memset(fade_block, 0, sizeof fade_block);
    memset(silent_block, 0, sizeof silent_block);
    memset(input, 0, sizeof input);
    ai_hw_flush(silent_block, sizeof silent_block);
    head = tail = filled = 0; last_frame = 0; pos = 0; drift = 0; ring_underruns = 0; dry = 1; fade_left = FADE;
    out_rate = out_hz;
    make_filter();
    ring_set_input_rate(22047);
}

void ring_set_input_rate(u32 hz)
{
    in_rate = hz;
    step = step_now = (u32)(((u64)hz << 16) / out_rate);
}

/* Room in frames of the DMA rate. The hardware may still read the two blocks before tail. */
static u32 room(void) { return (AI_BLOCKS - 3 - (head - tail)) * AI_BLOCK - filled; }

int ring_is_full(void) { return room() < (u32)(((u64)820 << 16) / step) + 2; }

static u32 level(void)
{
    u32 frames = (head - tail) * AI_BLOCK + filled + ai_hw_frames();
    return (u32)(((u64)frames * step) >> 16);
}

u32 ring_frames_left(void)
{
    u32 n = level();
    return n > AI_RESERVE ? n - AI_RESERVE : 0;
}

static void block_done(void)
{
    ai_hw_flush(blocks[head % AI_BLOCKS], sizeof blocks[0]);
    __asm__ volatile("" ::: "memory");
    head++;
    filled = 0;
}

static void silence(u32 frames)
{
    while (frames) {
        u32 n = AI_BLOCK - filled;
        if (n > frames) n = frames;
        memset(&blocks[head % AI_BLOCKS][filled], 0, n * 4);
        filled += n; frames -= n;
        if (filled == AI_BLOCK) block_done();
    }
}

int ring_push(const s16 *stereo, u32 frames)
{
    if (frames > MAX_PUSH) frames = MAX_PUSH;
    if (!frames) return 0;
    u32 now = level();
    if (dry) {
        /* Start, or the queue ran out: fill the reserve with silence again. What is left of an unfinished block belongs to
         * sound that was faded out, so it goes. */
        filled = 0;
        now = level();
        u32 want = now < AI_RESERVE + AI_NORMAL ? (u32)(((u64)(AI_RESERVE + AI_NORMAL - now) << 16) / step) : 0, r = room();
        silence(want < r ? want : r);
        now = AI_RESERVE + AI_NORMAL; drift = 0; fade_left = FADE;
        memset(input, 0, TAPS * 4);
        dry = 0;
    }
    if (room() < (u32)(((u64)frames << 16) / step) + 2) return -1;
    drift += (s32)(now - AI_RESERVE - AI_NORMAL) - drift / 16;
    s32 d = drift / 16;
    d = d > 250 ? 250 : d < -250 ? -250 : d;
    step_now = step + (s32)(step * d) / 62500;

    memcpy(input + TAPS, stereo, frames * 4);
    const u32 end = frames << 16;
    while (pos < end) {
        u32 n = (end - pos + step_now - 1) / step_now, r = AI_BLOCK - filled;
        u32 *o = &blocks[head % AI_BLOCKS][filled];
        if (n > r) n = r;
        pos = ps_fir(o, input, filter[0], pos, step_now, n);
        for (u32 i = 0; fade_left && i < n; i++, fade_left--) {
            s32 k = FADE - fade_left;
            o[i] = (u32)((s16)(o[i] >> 16) * k / FADE) << 16 | (u16)((s16)o[i] * k / FADE);
        }
        filled += n;
        if (filled == AI_BLOCK) block_done();
    }
    pos -= end;
    for (int i = 0; i < TAPS; i++) input[i] = input[frames + i];
    return 0;
}

const u32 *ring_next_block(void)
{
    if (head != tail) {
        const u32 *b = blocks[tail % AI_BLOCKS];
        last_frame = b[AI_BLOCK - 1];
        tail++;
        return b;
    }
    dry = 1;
    if (!last_frame) return silent_block;
    /* Nothing is ready: go down to silence from the last value instead of a step. */
    s32 a = (s16)(last_frame >> 16) * 128, b = (s16)last_frame * 128;
    const s32 da = a / (AI_BLOCK - 1), db = b / (AI_BLOCK - 1);
    for (int i = 0; i < AI_BLOCK; i++) {
        a -= da; b -= db;
        fade_block[i] = i == AI_BLOCK - 1 ? 0 : (u32)(a >> 7) << 16 | (u16)(b >> 7);
    }
    ai_hw_flush(fade_block, sizeof fade_block);
    last_frame = 0;
    ring_underruns++;
    return fade_block;
}
