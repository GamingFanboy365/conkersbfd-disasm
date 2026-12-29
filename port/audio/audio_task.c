/* The audio microcode's command list, done on the CPU. docs/audio-microcode.md describes the commands.
 * All arithmetic gives the same 16-bit results as the microcode; port/tests/audio compares them. With AUDIO_FAST four
 * commands go to audio_fast.c, which is faster and not exact. */
#include "audio_int.h"
#include <string.h>

/* The microcode's data memory. Command addresses are relative to BUF, sound buffers are 0x170 bytes. */
#define BUF     0x500
#define BOOK    0x400
#define DRY_L   (BUF + 0x4E0)
#define DRY_R   (BUF + 0x650)
#define WET_L   (BUF + 0x7C0)
#define WET_R   (BUF + 0x930)
static u8 work[0x1000 + 64] __attribute__((aligned(32)));
#define W16(a) ((s16 *)(void *)(work + ((a) & 0xFFE)))
typedef u32 __attribute__((may_alias)) Word;

/* Voice state in N64 memory, 0x50 bytes */
typedef struct {
    s16 vol_l[8]; u16 frac_l[8]; s16 vol_r[8]; u16 frac_r[8];
    EnvParam p;
} EnvState;
static EnvParam env;
static s16 env_start_l;
static const u8 *tables;          /* microcode data segment */
static u32 loop_state;

static void clear(u32 w0, u32 w1)
{
    u32 n = w1 & 0xFFFF, a = (w0 + BUF) & 0xFFF;
    n = n ? (n + 15) & ~15u : 16;
    if (a + n > 0x1000) n = 0x1000 - a;
    memset(work + a, 0, n);
}

/* Data memory transfers work on multiples of 8 bytes. */
static void load(u32 w0, u32 w1)
{
    u32 n = w0 >> 12 & 0xFFF, a = (w0 + BUF) & 0xFF8;
    if (n) memcpy(work + a, N64_PHYS(w1 & 0xFFFFF8), (n + 7) & ~7u);
}

static void save(u32 w0, u32 w1)
{
    u32 n = w0 >> 12 & 0xFFF, a = (w0 + BUF) & 0xFF8;
    if (n) memcpy(N64_PHYS(w1 & 0xFFFFF8), work + a, (n + 7) & ~7u);
}

static void move(u32 w0, u32 w1)
{
    const Word *s = (const Word *)(void *)W16(w0 + BUF);
    Word *d = (Word *)(void *)W16((w1 >> 16) + BUF);
    s32 n = w1 & 0xFFFF;
    do {                                            /* in steps of 16 bytes, so an overlap behaves the same */
        u32 a = s[0], b = s[1], c = s[2], e = s[3];
        d[0] = a; d[1] = b; d[2] = c; d[3] = e;
        s += 4; d += 4;
    } while ((n -= 16) > 0);
}

static void interleave(void)
{
    const u16 *l = (const u16 *)W16(DRY_L), *r = (const u16 *)W16(DRY_R);
    Word *o = (Word *)(void *)W16(BUF);
    for (int i = 0; i < SUBFRAME; i++) o[i] = (u32)l[i] << 16 | r[i];
}

static void overdrive(u32 w0, u32 w1)
{
    s16 *p = W16(w0 + BUF);
    s32 gain = (s16)w1; u32 level = w1 >> 16;
    for (int i = 0; i < SUBFRAME; i++) p[i] = (s16)(sat16(p[i] * gain) * (s32)level >> 16);
}

/* d = d * 32767/32768 + s * gain / 32768, rounded and limited. The sum always fits 32 bits. */
static inline s32 mac(s32 d, s32 prod) { return sat16(d + ((prod - d + 0x4000) >> 15)); }

#ifndef AUDIO_FAST
/* mac with a zero product: only values beyond 16384 change, by 1 towards zero */
static void decay(s16 *d, int n)
{
    for (int i = 0; i < n; i++) {
        s32 v = d[i];
        if ((u32)(v + 16383) > 32767u) d[i] = v > 0 ? v - 1 : v + 1;
    }
}

static void mix_buf(s16 *d, const s16 *s, s32 gain, int n)
{
    if (!gain) { decay(d, n); return; }
    d--; s--;
    for (int i = n >> 1; i; i--) {
        s32 a = d[1], p = *++s * gain, b = d[2], q = *++s * gain;
        *++d = mac(a, p);
        *++d = mac(b, q);
    }
}
#endif

static void mixer(u32 w0, u32 w1)
{
#ifdef AUDIO_FAST
    fast_mix(W16(w1 + BUF), W16((w1 >> 16) + BUF), (s16)w0);
#else
    mix_buf(W16(w1 + BUF), W16((w1 >> 16) + BUF), (s16)w0, SUBFRAME);
#endif
}

static void adpcm(u32 w0, u32 w1)
{
    s16 *out = W16(w1 + BUF);
    const u8 *in = work + BUF + (w1 >> 12 & 15);
    s32 count = w1 >> 16 & 0xFFF;
    u32 flags = w1 >> 28;
    void *state = N64_PHYS(w0 & 0xFFFFF8);
    if (flags & 1) memset(out, 0, 32);
    else memcpy(out, flags & 2 ? N64_PHYS(loop_state & 0xFFFFF8) : state, 32);
#if defined(AUDIO_FAST) && defined(AUDIO_GC)
    if (count > 0) { int n = (count + 31) >> 5; fast_adpcm(out + 16, in, (const s16 *)(const void *)(work + BOOK), n); out += n * 16; }
    memcpy(state, out, 32);
#else
    s32 y6 = out[14], y7 = out[15];
    out += 16;
    for (; count > 0; count -= 32, in += 9) {
        const s16 *b = (const s16 *)(const void *)(work + BOOK + (in[0] & 15) * 32);
        int up = in[0] >> 4;
        const s32 c0 = b[8], c1 = b[9], c2 = b[10], c3 = b[11], c4 = b[12], c5 = b[13], c6 = b[14];
        if (up > 12) up = 12;
        /* both words are read first: at the end of a chunk the output comes close behind the input */
        u32 w[2];
        memcpy(w, in + 1, 8);
        for (int half = 0; half < 2; half++) {
            s32 v = w[half];
            s32 r0 = v >> 28 << up, r1 = (s32)((u32)v << 4) >> 28 << up, r2 = (s32)((u32)v << 8) >> 28 << up,
                r3 = (s32)((u32)v << 12) >> 28 << up, r4 = (s32)((u32)v << 16) >> 28 << up, r5 = (s32)((u32)v << 20) >> 28 << up,
                r6 = (s32)((u32)v << 24) >> 28 << up, r7 = (s32)((u32)v << 28) >> 28 << up;
            const s32 p = y6, q = y7;
            out[0] = sat16((b[0] * p + c0 * q + (r0 << 11)) >> 11);
            out[1] = sat16((b[1] * p + c1 * q + c0 * r0 + (r1 << 11)) >> 11);
            out[2] = sat16((b[2] * p + c2 * q + c1 * r0 + c0 * r1 + (r2 << 11)) >> 11);
            out[3] = sat16((b[3] * p + c3 * q + c2 * r0 + c1 * r1 + c0 * r2 + (r3 << 11)) >> 11);
            out[4] = sat16((b[4] * p + c4 * q + c3 * r0 + c2 * r1 + c1 * r2 + c0 * r3 + (r4 << 11)) >> 11);
            out[5] = sat16((b[5] * p + c5 * q + c4 * r0 + c3 * r1 + c2 * r2 + c1 * r3 + c0 * r4 + (r5 << 11)) >> 11);
            y6 = sat16((b[6] * p + c6 * q + c5 * r0 + c4 * r1 + c3 * r2 + c2 * r3 + c1 * r4 + c0 * r5 + (r6 << 11)) >> 11);
            y7 = sat16((b[7] * p + b[15] * q + c6 * r0 + c5 * r1 + c4 * r2 + c3 * r3 + c2 * r4 + c1 * r5 + c0 * r6 + (r7 << 11)) >> 11);
            out[6] = y6; out[7] = y7;
            out += 8;
        }
    }
    memcpy(state, out - 16, 32);
#endif
}

static void resample(u32 w0, u32 w1)
{
    s16 *st = N64_PHYS(w0 & 0xFFFFF8);
    s16 *out = W16(w1 & 3 ? BUF + 0x170 : BUF);
    const s16 *in = W16((w1 >> 2) + BUF - 8);
    const s16 *table = (const s16 *)(const void *)(tables + 0xC0);
    u32 step = (w1 >> 14 & 0xFFFF) << 1, pos;
    s16 *head = W16((w1 >> 2) + BUF - 8);
    if (w1 >> 30 & 1) { memset(head, 0, 8); pos = 0; }
    else { memcpy(head, st, 8); pos = (u16)st[4]; }
#ifdef AUDIO_FAST
    pos = fast_resample(out, in, table, pos, step);
#else
    for (int i = 0; i < SUBFRAME; i++) {
        const s16 *x = in + (pos >> 16), *c = (const s16 *)(const void *)((const u8 *)table + (pos >> 7 & 0x1F8));
        pos += step;
        /* The products are rounded one by one. Two neighbours never pass the 16-bit range with this table, so one limit at
         * the end is enough. */
        s32 v = ((x[0] * c[0] + 0x4000) >> 15) + ((x[1] * c[1] + 0x4000) >> 15) + ((x[2] * c[2] + 0x4000) >> 15)
              + ((x[3] * c[3] + 0x4000) >> 15);
        out[i] = sat16(v);
    }
#endif
    memcpy(st, in + (pos >> 16), 8);
    st[4] = (s16)pos;                               /* the microcode leaves other bytes in st[5..7]; nothing reads them */
}

static inline s32 vol_limit(s32 v, s32 target, s32 rate) { return rate >= 0 ? (v < target ? v : target) : (v > target ? v : target); }

/* Volumes of the first eight samples: the start value plus 1/8 to 8/8 of the change per group */
static void env_start(s16 *vol, u16 *frac, s32 start, s32 rate, u32 rate_frac, s32 target)
{
    const u16 *part = (const u16 *)(const void *)(tables + 0x90);
    for (int i = 0; i < 8; i++) {
        s64 v = (s64)(s32)(((u32)part[i] * rate_frac) >> 16) + (s64)part[i] * rate + (s64)start * 65536;
        s32 h = (s32)(v >> 16);
        vol[i] = vol_limit(sat16(h), target, rate);
        frac[i] = h == (s16)h ? (u16)v : h < 0 ? 0 : 0xFFFF;
    }
}

#ifdef AUDIO_FAST
/* The volumes some groups later. A lane that reaches its target stays there, its fraction goes on. */
static void env_advance(s16 *vol, u16 *frac, s32 rate, u32 rate_frac, s32 target, int groups)
{
    const s64 step = ((s64)rate * 65536 + rate_frac) * groups;
    for (int i = 0; i < 8; i++) {
        s64 v = (s64)vol[i] * 65536 + frac[i] + step;
        s32 h = (s32)(v >> 16);
        vol[i] = vol[i] == target ? target : vol_limit(h, target, rate);
        frac[i] = (u16)v;
    }
}

static void envmixer(u32 w0, u32 w1)
{
    EnvState *e = N64_PHYS(w1 & 0xFFFFF8);
    const s32 init = w0 >> 16 & 1;
    if (init) {
        e->p = env;
        env_start(e->vol_l, e->frac_l, env_start_l, env.rate_l, env.rate_l_frac, env.target_l);
        env_start(e->vol_r, e->frac_r, (s16)w0, env.rate_r, env.rate_r_frac, env.target_r);
    } else env = e->p;
    const s32 rl = env.rate_l * 65536 + env.rate_l_frac, rr = env.rate_r * 65536 + env.rate_r_frac;
    /* The first lane arrives last, so the whole ramp follows from it. */
    s64 l = (s64)e->vol_l[0] * 65536 + e->frac_l[0], r = (s64)e->vol_r[0] * 65536 + e->frac_r[0];
    if (!init) {
        l = e->vol_l[0] == env.target_l ? l : l + rl;
        r = e->vol_r[0] == env.target_r ? r : r + rr;
    }
    fast_env(W16(BUF), W16(DRY_L), l, r, rl, rr, &env, (const s16 *)(const void *)(tables + 0xA0));
    env_advance(e->vol_l, e->frac_l, env.rate_l, env.rate_l_frac, env.target_l, SUBFRAME / 8 - init);
    env_advance(e->vol_r, e->frac_r, env.rate_r, env.rate_r_frac, env.target_r, SUBFRAME / 8 - init);
}
#else
static inline s32 mulf(s32 a, s32 b) { return sat16((a * b + 0x4000) >> 15); }

/* One group of eight samples: every lane has its own volume. */
static void env_group(const s16 *s, s16 *dl, const s16 *ml, const s16 *mr, const EnvState *e, int off)
{
    s16 *l = dl + off, *r = l + 0x170 / 2, *wl = r + 0x170 / 2, *wr = wl + 0x170 / 2;
    for (int i = 0; i < 8; i++) {
        s32 a = mulf(s[i], ml[i]), b = mulf(s[i], mr[i]);
        l[i] = mac(l[i], a * mulf(e->vol_l[i], e->p.dry));
        r[i] = mac(r[i], b * mulf(e->vol_r[i], e->p.dry));
        wl[i] = mac(wl[i], a * mulf(e->vol_l[i], e->p.wet));
        wr[i] = mac(wr[i], b * mulf(e->vol_r[i], e->p.wet));
    }
}

/* Constant volume: s * 32767/32768 or -s, times one gain */
static void env_flat(const s16 *s, s16 *d, s32 gain, int negative, int n)
{
    if (!gain) { decay(d, n); return; }
    d--; s--;
    if (negative)
        for (; n; n--) {
            s32 v = -*++s;
            v -= v == 32768;
            { s32 o = d[1]; *++d = mac(o, v * gain); }
        }
    else
        for (; n; n--) {
            s32 v = *++s;
            v += (0x4000 - v) >> 15;
            { s32 o = d[1]; *++d = mac(o, v * gain); }
        }
}

static void envmixer(u32 w0, u32 w1)
{
    EnvState *st = N64_PHYS(w1 & 0xFFFFF8), e;
    const s16 *s = W16(BUF);
    s16 *d = W16(DRY_L), ml[8], mr[8];
    int k = 0;
    const int init = w0 >> 16 & 1;
    if (init) e.p = env;
    else { e = *st; env = e.p; }
    const EnvParam *p = &e.p;
    /* Bit 0 of the dry and wet levels turns the left and the right side over (surround). Bit 1 asks for a ramp from the
     * other sign over the first eight samples, so the change does not click. */
    const int neg_l = p->dry & 1, neg_r = p->wet & 1;
    {
        const s16 *ramp = (const s16 *)(const void *)(tables + 0xA0);
        for (int i = 0; i < 8; i++) {
            ml[i] = mulf(p->dry & 2 ? ramp[i] : 0x7FFF, neg_l ? -0x8000 : 0x7FFF);
            mr[i] = mulf(p->wet & 2 ? ramp[i] : 0x7FFF, neg_r ? -0x8000 : 0x7FFF);
        }
    }
    const s32 rl = p->rate_l, rr = p->rate_r;
    if (init) {
        env_start(e.vol_l, e.frac_l, env_start_l, rl, p->rate_l_frac, p->target_l);
        env_start(e.vol_r, e.frac_r, (s16)w0, rr, p->rate_r_frac, p->target_r);
        env_group(s, d, ml, mr, &e, 0);
        k = 8;
    }
    for (int first = !init; k < SUBFRAME; k += 8, first = 0) {
        if (!first) {
            if (k <= 8) for (int i = 0; i < 8; i++) { ml[i] = neg_l ? -0x8000 : 0x7FFF; mr[i] = neg_r ? -0x8000 : 0x7FFF; }
            int flat = 1;                           /* all lanes at their target: the volume stays there */
            for (int i = 0; i < 8; i++) flat &= e.vol_l[i] == p->target_l && e.vol_r[i] == p->target_r;
            if (flat) break;
        }
        for (int i = 0; i < 8; i++) {
            u32 f = e.frac_l[i] + (u32)p->rate_l_frac, g = e.frac_r[i] + (u32)p->rate_r_frac;
            e.frac_l[i] = (u16)f; e.frac_r[i] = (u16)g;
            e.vol_l[i] = vol_limit(sat16(e.vol_l[i] + rl + (s32)(f >> 16)), p->target_l, rl);
            e.vol_r[i] = vol_limit(sat16(e.vol_r[i] + rr + (s32)(g >> 16)), p->target_r, rr);
        }
        env_group(s + k, d, ml, mr, &e, k);
    }
    if (k < SUBFRAME) {
        const int n = SUBFRAME - k;
        const s32 tl = p->target_l, tr = p->target_r;
        env_flat(s + k, d + k, mulf(tl, p->dry), neg_l, n);
        env_flat(s + k, d + k + 0x170 / 2, mulf(tr, p->dry), neg_r, n);
        env_flat(s + k, d + k + 0x170, mulf(tl, p->wet), neg_l, n);
        env_flat(s + k, d + k + 0x170 * 3 / 2, mulf(tr, p->wet), neg_r, n);
        for (int i = 0; i < 8; i++) {
            e.frac_l[i] += (u16)(n / 8 * p->rate_l_frac);
            e.frac_r[i] += (u16)(n / 8 * p->rate_r_frac);
        }
    }
    *st = e;
}
#endif

static void setvol(u32 w0, u32 w1)
{
    const u32 f = w0 >> 16;
    /* The microcode runs from each part into the next. The game sends 6, 4, 0, so the last value stays. */
    if ((f & 6) == 6) { env_start_l = (s16)w0; env.dry = (s16)(w1 >> 16); env.wet = (s16)w1; }
    if (f & 4) { env.target_r = (s16)w0; env.rate_r = (s16)(w1 >> 16); env.rate_r_frac = (u16)w1; }
    env.target_l = (s16)w0; env.rate_l = (s16)(w1 >> 16); env.rate_l_frac = (u16)w1;
}

/* One-pole low pass: y[i] = gain * x[i] + c * y[i-1], done eight samples at a time with the powers of c from the table. */
static void one_pole(u32 w0, u32 w1, const s16 *c)
{
    s16 *p = W16(w1 >> 24 ? BUF + 0x170 : BUF), *st = N64_PHYS(w1 & 0xFFFFF8);
    const s32 gain = (s16)w0, g4 = (u16)(w0 << 2);
    /* The microcode tests the start flag after a shift by 2, so it really sees bit 14 of the gain. The game's gains are below
     * 0x4000: the state in memory is always used. */
    s32 y = w0 >> 14 & 1 ? 0 : st[3];
    const s32 k0 = c[0] * g4 >> 16, k1 = c[1] * g4 >> 16, k2 = c[2] * g4 >> 16, k3 = c[3] * g4 >> 16, k4 = c[4] * g4 >> 16,
              k5 = c[5] * g4 >> 16, k6 = c[6] * g4 >> 16;
#if defined(AUDIO_FAST) && defined(AUDIO_GC)
    const s16 f[24] __attribute__((aligned(4))) = { c[0], c[1], c[2], c[3], c[4], c[5], c[6], c[7], gain, k0, k1, k2, k3, k4, k5, k6,
                                                    0, gain, k0, k1, k2, k3, k4, k5 };
    ps_one_pole(p, f, y, SUBFRAME / 8);
    p += SUBFRAME;
#else
    for (int n = SUBFRAME / 8; n; n--, p += 8) {
        const s32 x0 = p[0], x1 = p[1], x2 = p[2], x3 = p[3], x4 = p[4], x5 = p[5], x6 = p[6], x7 = p[7], z = y;
        p[0] = sat16((c[0] * z + gain * x0) >> 14);
        p[1] = sat16((c[1] * z + k0 * x0 + gain * x1) >> 14);
        p[2] = sat16((c[2] * z + k1 * x0 + k0 * x1 + gain * x2) >> 14);
        p[3] = sat16((c[3] * z + k2 * x0 + k1 * x1 + k0 * x2 + gain * x3) >> 14);
        p[4] = sat16((c[4] * z + k3 * x0 + k2 * x1 + k1 * x2 + k0 * x3 + gain * x4) >> 14);
        p[5] = sat16((c[5] * z + k4 * x0 + k3 * x1 + k2 * x2 + k1 * x3 + k0 * x4 + gain * x5) >> 14);
        p[6] = sat16((c[6] * z + k5 * x0 + k4 * x1 + k3 * x2 + k2 * x3 + k1 * x4 + k0 * x5 + gain * x6) >> 14);
        y = sat16((c[7] * z + k6 * x0 + k5 * x1 + k4 * x2 + k3 * x3 + k2 * x4 + k1 * x5 + k0 * x6 + gain * x7) >> 14);
        p[7] = y;
    }
#endif
    memcpy(st, p - 4, 8);
}

/* Resonant two-pole filter: y = b0 x + b1 x1 + b0 x2 + a1 y1 + a2 y2. Products are rounded, sums limited, in this order. */
static void two_pole(u32 w0, u32 w1, const s16 *t)
{
    s16 *p = W16(w0 + BUF), *st = N64_PHYS(w1 & 0xFFFFF8);
    const s32 b0 = t[0], b1 = t[1], a1 = t[8], a2 = t[9];
    s32 x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    if (!(w0 >> 16 & 1)) { x2 = st[0]; x1 = st[1]; y2 = st[2]; y1 = st[3]; }
    for (int i = SUBFRAME; i; i--, p++) {
        s32 x = *p;
        s32 f = sat16(((x * b0 + 0x4000) >> 15) + ((x1 * b1 + 0x4000) >> 15));
        f = sat16(f + ((x2 * b0 + 0x4000) >> 15));
        f = sat16(f + sat16(((y2 * a2 + 0x4000) >> 15) << 1));
        f = sat16(f + sat16(((y1 * a1 + 0x4000) >> 15) << 1));
        x2 = x1; x1 = x; y2 = y1; y1 = f;
        *p = f;
    }
    st[0] = x2; st[1] = x1; st[2] = y2; st[3] = y1;
}

static void pole_filter(u32 w0, u32 w1)
{
    const s16 *t = W16(BOOK);
    if (t[0] | t[1]) two_pole(w0, w1, t);
    else one_pole(w0, w1, t + 8);
}

void audio_run_task(const N64Task *task)
{
    const u32 *c = N64_PHYS(task->data_ptr), *end = c + task->data_size / 8 * 2;
    s16 *mp3_state = NULL;
    tables = N64_PHYS(task->ucode_data);
#ifdef AUDIO_FAST
    u32 ps_state[4];
    audio_ps_begin(ps_state);
#endif
    for (; c < end; c += 2) {
        u32 w0 = c[0], w1 = c[1];
        switch (w0 >> 24 & 0x7F) {
        case 0x0: overdrive(w0, w1); break;
        case 0x1: adpcm(w0, w1); break;
        case 0x2: clear(w0, w1); break;
        case 0x3: envmixer(w0, w1); break;
        case 0x4: load(w0, w1); break;
        case 0x5: resample(w0, w1); break;
        case 0x6: save(w0, w1); break;
        case 0x7: if (mp3_state) mp3_synth(tables + 0x2C0, mp3_state, N64_PHYS(w1 & 0xFFFFF8), w0 & 0x1E); break;
        case 0x8: mp3_state = N64_PHYS(w1 & 0xFFFFF8); break;
        case 0x9: setvol(w0, w1); break;
        case 0xA: move(w0, w1); break;
        case 0xB: memcpy(work + BOOK, N64_PHYS(w1 & 0xFFFFF8), ((w0 & 0xFFF) + 7) & ~7u); break;
        case 0xC: mixer(w0, w1); break;
        case 0xD: interleave(); break;
        case 0xE: pole_filter(w0, w1); break;
        case 0xF: loop_state = w1; break;
        }
    }
#ifdef AUDIO_FAST
    audio_ps_end(ps_state);
#endif
}
