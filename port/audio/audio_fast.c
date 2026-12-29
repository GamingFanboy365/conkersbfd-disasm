/* Faster forms of the most expensive commands with floating point, for paired singles (kernels_ps.S).
 *
 * What differs from the exact code in audio_task.c, always by very little:
 * - Envelope mixer: during a volume change the gain is not a whole number. At a constant volume it is right except where a
 *   product comes within 1/500 of an exact half. A voice without echo leaves the echo buses as they are.
 * - The resampler and the MP3 window can be one off where a product lies exactly between two values. The window's sums are
 *   limited once at the end.
 * - The mixer is one off in a few of a thousand loud samples.
 * - The one-pole filter works with 24-bit sums (GameCube only; the C test version is exact there).
 * ADPCM is exact, and so are the voice states in N64 memory. */
#include "audio_int.h"
#include <string.h>

#ifdef AUDIO_FAST

void audio_ps_begin(u32 *save);
void audio_ps_end(const u32 *save);
void ps_env4(const s16 *s, s16 *bus, const f32 *k, int pairs);
void ps_env4_flat(const s16 *s, s16 *bus, const f32 *k, int pairs);
void ps_env2_flat(const s16 *s, s16 *bus, const f32 *k, int pairs);
void ps_to_float(f32 *d, const s16 *s, int groups);
void ps_mix(s16 *d, const s16 *s, const f32 *k, int groups);
u32  ps_resample(s16 *d, const f32 *x, const f32 *table, u32 pos, u32 step, int pairs);
void ps_window(s32 *out, const s16 *bank, const f32 *c, int rows, int bank_step, const f32 *sign);

#ifndef AUDIO_GC
/* The same in C, for tests on Linux */
void audio_ps_begin(u32 *save) { save[0] = 0; }
void audio_ps_end(const u32 *save) { (void)save; }

static s16 store16(f32 v) { v += v >= 0 ? 0.5f : -0.5f; return v >= 32767.0f ? 32767 : v <= -32768.0f ? -32768 : (s16)v; }

static const f32 big = 12582912.0f;

static void env_c(const s16 *s, s16 *bus, const f32 *k, int pairs, int buses, int ramp)
{
    f32 g[8];
    memcpy(g, k, (size_t)buses * 8);
    for (int i = 0; i < pairs * 2; i++) {
        const f32 a = __builtin_fmaf(s[i], 32767.0f / 32768.0f, big) - big;
        for (int b = 0; b < buses; b++) {
            s16 *d = bus + b * SUBFRAME + i;
            f32 *v = g + b * 2 + (i & 1), e = __builtin_fmaf(a, *v, -(f32)*d);
            *d = sat16((s32)(__builtin_fmaf(e, 1.0f / 32768.0f, big) - big + *d));
            if (ramp) *v += k[8 + b * 2 + (i & 1)];
        }
    }
}

void ps_env4(const s16 *s, s16 *bus, const f32 *k, int pairs) { env_c(s, bus, k, pairs, 4, 1); }
void ps_env4_flat(const s16 *s, s16 *bus, const f32 *k, int pairs) { env_c(s, bus, k, pairs, 4, 0); }
void ps_env2_flat(const s16 *s, s16 *bus, const f32 *k, int pairs) { env_c(s, bus, k, pairs, 2, 0); }

void ps_to_float(f32 *d, const s16 *s, int groups) { for (int i = 0; i < groups * 8; i++) d[i] = s[i]; }
void ps_mix(s16 *d, const s16 *s, const f32 *k, int groups) { for (int i = 0; i < groups * 8; i++) d[i] = store16(d[i] * k[0] + s[i] * k[1]); }

u32 ps_resample(s16 *d, const f32 *x, const f32 *table, u32 pos, u32 step, int pairs)
{
    for (int i = 0; i < pairs * 2; i++, pos += step) {
        const f32 *p = x + (pos >> 16), *c = table + (pos >> 10 & 63) * 4;
        f32 a = __builtin_fmaf(p[2], c[2], __builtin_fmaf(p[0], c[0], big)) - big;
        f32 b = __builtin_fmaf(p[3], c[3], __builtin_fmaf(p[1], c[1], big)) - big;
        d[i] = sat16((s32)(a + b));
    }
    return pos;
}

void ps_window(s32 *out, const s16 *bank, const f32 *c, int rows, int bank_step, const f32 *sign)
{
    for (int r = 0; r < rows; r++, bank = (const s16 *)((const u8 *)bank + bank_step), c += 32) {
        f32 e = big, o = big;
        for (int i = 0; i < 16; i += 2) { e = __builtin_fmaf(bank[i], c[i], e); o = __builtin_fmaf(bank[i + 1], c[i + 1], o); }
        out[r] = (s32)((e - big) * sign[0] + (o - big) * sign[1]);
    }
}
#endif

/* --- envelope mixer --- */
/* One side of a voice: volume in units of 1/65536 at sample t is v + step * t up to the target. */
typedef struct { f32 v, step, target; int end; } Side;

static void side_init(Side *d, s64 first, s32 rate, s32 target)
{
    /* rate is the change over eight samples */
    const s64 t = (s64)target * 65536, left = rate >= 0 ? t - first : first - t;
    const u32 speed = rate >= 0 ? (u32)rate : 0u - (u32)rate;
    d->target = (f32)target;
    if (left <= 0) { d->end = 0; d->v = d->target; d->step = 0; return; }
    if (!speed) { d->end = SUBFRAME; d->v = (f32)(s32)(first >> 16); d->step = 0; return; }
    d->v = (f32)(s32)(first >> 8) * (1.0f / 256.0f);
    d->step = (f32)rate * (1.0f / (8.0f * 65536.0f));
    /* first sample at or past the target */
    u64 e = (((u64)left << 3) + speed - 1) / speed;
    d->end = e > SUBFRAME ? SUBFRAME : (int)e;
}

static inline f32 side_at(const Side *d, int t)
{
    if (t >= d->end) return d->target;
    f32 v = d->v + d->step * (f32)t;
    if (d->step >= 0 ? v > d->target : v < d->target) v = d->target;
    return d->step == 0 ? d->v : v;
}

static inline f32 gain_of(f32 volume, s32 level) { return (f32)sat16(((s32)volume * level + 0x4000) >> 15); }

/* left, right: volumes of the first sample (16.16). The first eight samples can have the cross-fade of a sign change. */
void fast_env(const s16 *s, s16 *bus, s64 left, s64 right, s32 rate_l, s32 rate_r, const EnvParam *p, const s16 *ramp)
{
    Side l, r;
    f32 k[16] __attribute__((aligned(8)));
    const f32 sl = p->dry & 1 ? -1.0f : 1.0f, sr = p->wet & 1 ? -1.0f : 1.0f;
    const int cross = (p->dry | p->wet) & 2 ? 8 : 0;
    side_init(&l, left, rate_l, p->target_l);
    side_init(&r, right, rate_r, p->target_r);
    for (int t = 0; t < SUBFRAME;) {
        f32 g[4];
        const f32 v[4] = { side_at(&l, t), side_at(&l, t + 1), side_at(&r, t), side_at(&r, t + 1) };
        int n = 1, flat = 1;
        if (t >= cross) {
            int el = t < l.end ? l.end : SUBFRAME, er = t < r.end ? r.end : SUBFRAME;
            n = ((el < er ? el : er) - t) >> 1;
            if (n < 1) n = 1;                       /* the pair in which a side arrives: separate volumes, no step */
            flat = n == 1 || ((t >= l.end || l.step == 0) && (t >= r.end || r.step == 0));
        }
        g[0] = sl; g[1] = sl; g[2] = sr; g[3] = sr;
        if (t < cross) {
            if (p->dry & 2) { g[0] *= (f32)ramp[t] * (1.0f / 32768.0f); g[1] *= (f32)ramp[t + 1] * (1.0f / 32768.0f); }
            if (p->wet & 2) { g[2] *= (f32)ramp[t] * (1.0f / 32768.0f); g[3] *= (f32)ramp[t + 1] * (1.0f / 32768.0f); }
        }
        if (flat) {
            for (int i = 0; i < 4; i++) { k[i] = gain_of(v[i], p->dry) * g[i]; k[4 + i] = gain_of(v[i], p->wet) * g[i]; }
            if (p->wet) ps_env4_flat(s + t, bus + t, k, n);
            else ps_env2_flat(s + t, bus + t, k, n);
        } else {
            /* The microcode cuts the fraction of the volume off: half a unit less on average */
            const f32 dry = (f32)p->dry * (1.0f / 32768.0f), wet = (f32)p->wet * (1.0f / 32768.0f);
            const f32 a = t < l.end ? l.step * 2 * sl : 0, b = t < r.end ? r.step * 2 * sr : 0;
            const f32 hl = a != 0 ? 0.5f : 0, hr = b != 0 ? 0.5f : 0;
            for (int i = 0; i < 4; i++) { const f32 x = (v[i] - (i < 2 ? hl : hr)) * g[i]; k[i] = x * dry; k[4 + i] = x * wet; }
            k[8] = k[9] = a * dry; k[10] = k[11] = b * dry; k[12] = k[13] = a * wet; k[14] = k[15] = b * wet;
            ps_env4(s + t, bus + t, k, n);
        }
        t += n * 2;
    }
}

void fast_mix(s16 *d, const s16 *s, s32 gain)
{
    const f32 k[2] __attribute__((aligned(8))) = { 32767.0f / 32768.0f, (f32)gain * (1.0f / 32768.0f) };
    ps_mix(d, s, k, SUBFRAME / 8);
}

u32 fast_resample(s16 *out, const s16 *in, const s16 *table, u32 pos, u32 step)
{
    static f32 taps[64 * 4] __attribute__((aligned(32)));
    static f32 x[SUBFRAME * 2 + 32] __attribute__((aligned(32)));
    static const s16 *taps_from;
    if (taps_from != table) {
        taps_from = table;
        for (int i = 0; i < 64 * 4; i++) taps[i] = (f32)table[i] * (1.0f / 32768.0f);
    }
    const u32 odd = ((uintptr_t)in & 2) >> 1;
    u32 n = ((pos + step * SUBFRAME) >> 16) + 4 + odd;
    ps_to_float(x, in - odd, (int)(n + 7) >> 3);
    return ps_resample(out, x + odd, taps, pos, step, SUBFRAME / 2);
}

#ifdef AUDIO_GC
void ps_adpcm(s16 *out, const u8 *in, const s16 *book, int frames, const s8 *nibbles, const f32 *scale);

void fast_adpcm(s16 *out, const u8 *in, const s16 *book, int frames)
{
    static s8 nibbles[512] __attribute__((aligned(32)));
    static const f32 scale[16] = { 1, 2, 4, 8, 16, 32, 64, 128, 256, 512, 1024, 2048, 4096, 4096, 4096, 4096 };
    if (!nibbles[511])
        for (int i = 0; i < 256; i++) { nibbles[i * 2] = (s8)i >> 4; nibbles[i * 2 + 1] = (s8)(i << 4) >> 4; }
    ps_adpcm(out, in, book, frames, nibbles, scale);
}
#endif

/* The rows of the MP3 window: out[0..15] with all products added, out[17..31] with odd ones subtracted */
void fast_window(s32 *out, const s16 *bank, const s16 *window, u32 col)
{
    static f32 w[33 * 32] __attribute__((aligned(32)));
    static const s16 *w_from;
    static const f32 plus[2] __attribute__((aligned(8))) = { 1, 1 }, minus[2] __attribute__((aligned(8))) = { 1, -1 },
                     even[2] __attribute__((aligned(8))) = { 1, 0 }, odd[2] __attribute__((aligned(8))) = { 0, 1 };
    if (w_from != window) {
        w_from = window;
        for (int i = 0; i < 33 * 32; i++) w[i] = (f32)window[i] * (1.0f / 32768.0f);
    }
    const f32 *c = w + 16 - col;
    ps_window(out, bank, c, 16, 32, plus);
    ps_window(out + 16, bank + 16 * 16, c + 16 * 32, 1, 32, col & 1 ? even : odd);
    ps_window(out + 17, bank + 15 * 16, w + 17 * 32 + 15 - col, 15, -32, minus);
}
#endif
