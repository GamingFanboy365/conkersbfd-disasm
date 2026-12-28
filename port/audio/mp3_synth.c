/* The MP3 command of the audio microcode: polyphase synthesis of 18 x 32 sub-band samples (ISO 11172-3, 2.4.3.2) with a fast
 * 32-point cosine transform in 16-bit fixed point. Rounding and limiting follow the microcode, so the result is identical. */
#include "audio_int.h"

#define ADD(a, b) sat16((a) + (b))
#define SUB(a, b) sat16((a) - (b))
#define TWICE(a)  sat16((a) * 2)
#define FRAC(a, c) ((s32)((a) * (s32)(c)) >> 16)    /* c is an unsigned 16-bit fraction */

/* x times whole + fraction. FRAC cannot overflow: |x| <= 32768 and c < 65536. */
static inline s32 scale(s32 x, s32 whole, s32 c) { return sat16(x * whole + FRAC(x, c)); }

/* Input order of the 16 values of half a transform */
static const u8 order[16] = { 0, 1, 3, 2, 7, 6, 4, 5, 15, 14, 12, 13, 8, 9, 11, 10 };

/* Three stages of butterflies. k[0..15]: cosines, ch1 ch2 ch3: which cosine each difference takes. */
static void butterflies(s32 *v, const u16 *k)
{
    static const u8 ch1[8] = { 0, 2, 6, 4, 13, 11, 7, 9 }, ch2[4] = { 1, 5, 12, 8 };
    s32 t[16];
    for (int i = 0; i < 8; i++) {
        s32 a = v[i], b = v[i + 8];
        t[i] = ADD(a, b);
        t[i + 8] = FRAC(SUB(a, b), k[ch1[i]]);
    }
    for (int g = 0; g < 16; g += 8)
        for (int i = 0; i < 4; i++) {
            s32 a = t[g + i], b = t[g + i + 4];
            v[g + i] = ADD(a, b);
            v[g + i + 4] = FRAC(SUB(a, b), k[ch2[i]]);
        }
    for (int g = 0; g < 16; g += 4) {
        s32 a = v[g], b = v[g + 1], c = v[g + 2], d = v[g + 3];
        v[g] = ADD(a, c); v[g + 1] = ADD(b, d);
        v[g + 2] = FRAC(SUB(a, c), k[3]); v[g + 3] = FRAC(SUB(b, d), k[10]);
    }
}

/* c: 5 rows of 8 constants. a, b: this slot's column in the two halves of the state (rows of 16, 17 rows each). */
static void transform(const s16 *x, const u16 *c, s16 *a, s16 *b)
{
    const u16 *k = c + 32;                          /* 1/sqrt2, -, 1, .4142, 2, .8284, 5, .6569 */
    const s32 r = k[3], r2 = k[5], r4 = k[7];
    s32 w[16], v0, v1, v2, v3, v4, v5, v6, v7, v8, v9, v10, v11, v12, v13, v14, v15;
#define A(row) a[(row) * 16]
#define B(row) b[(row) * 16]
    for (int i = 0; i < 16; i++) { int j = order[i]; w[i] = ADD(x[j], x[31 - j]); }
    butterflies(w, c);

    v0 = FRAC(SUB(w[0], w[1]), k[0]);
    A(0) = v0; B(0) = SUB(0, v0); B(16) = SUB(0, ADD(w[0], w[1]));
    v2 = SUB(0, ADD(w[2], w[3]));
    v3 = scale(SUB(w[2], w[3]), 1, r);
    B(8) = v2; A(8) = ADD(v3, v2);

    v4 = SUB(0, ADD(w[4], w[5]));
    v5 = SUB(scale(SUB(w[4], w[5]), 1, r), v4);
    v6 = TWICE(ADD(w[6], w[7]));
    v7 = scale(SUB(w[6], w[7]), 2, r2);
    B(12) = v4;
    A(12) = SUB(v7, v5);
    B(4) = SUB(SUB(0, v4), v6);
    A(4) = SUB(v5, v6);

    v8 = ADD(w[8], w[9]);
    v9 = scale(SUB(w[8], w[9]), 1, r);
    v2 = ADD(v8, v9);
    v10 = TWICE(ADD(w[10], w[11]));
    v11 = ADD(scale(SUB(w[10], w[11]), 2, r2), v2);
    v12 = TWICE(ADD(w[12], w[13]));
    v13 = ADD(SUB(scale(SUB(w[12], w[13]), 2, r2), v2), v12);
    v3 = ADD(v8, v10);
    v14 = SUB(0, SUB(TWICE(TWICE(ADD(w[14], w[15]))), v3));
    v15 = SUB(scale(SUB(w[14], w[15]), 5, r4), v11);
    A(2) = ADD(v9, v14);
    A(6) = SUB(v13, v10);
    A(10) = SUB(SUB(v11, v2), v13);
    A(14) = v15;
    v12 = SUB(v8, v12);
    B(10) = v12;
    B(14) = SUB(0, v8);
    B(2) = v14;
    B(6) = SUB(SUB(0, v10), v12);

    const u16 *h = c + 16;                          /* half cosines; the first 11 are stored halved */
    for (int i = 0; i < 16; i++) {
        int j = order[i];
        s32 d = FRAC(SUB(x[j], x[31 - j]), h[j]);
        w[i] = j < 11 ? TWICE(d) : d;
    }
    butterflies(w, c);

    v2 = SUB(0, ADD(w[2], w[3]));
    v3 = scale(SUB(w[2], w[3]), 1, r);
    /* (w0 - w1) / sqrt2 without a limit in between, as far as 32 bits need */
    v1 = sat16((s32)(((s64)w[0] * k[0] + (s64)w[1] * (s16)k[1] * 2) >> 16));
    v0 = (w[0] + w[1]) >> 1;
    v4 = ADD(ADD(w[4], w[5]), v0);
    v5 = ADD(scale(SUB(w[4], w[5]), 1, r), v1);
    v6 = SUB(ADD(TWICE(ADD(w[6], w[7])), v0), v2);
    v7 = ADD(scale(SUB(w[6], w[7]), 2, r2), v0);
    v0 = SUB(0, v0);
    v7 = ADD(ADD(v7, v1), v3);
    B(15) = v0;
    v0 = SUB(0, v0);
    v8 = ADD(w[8], w[9]);
    v9 = scale(SUB(w[8], w[9]), 1, r);
    v10 = ADD(TWICE(ADD(w[10], w[11])), v8);
    v11 = ADD(ADD(scale(SUB(w[10], w[11]), 2, r2), v8), v9);
    v12 = SUB(v4, TWICE(ADD(w[12], w[13])));
    B(9) = v12;
    v13 = SUB(SUB(scale(SUB(w[12], w[13]), 2, r2), v12), v5);
    v14 = SUB(v6, TWICE(TWICE(ADD(w[14], w[15]))));
    B(1) = v14;
    A(15) = SUB(scale(SUB(w[14], w[15]), 5, r4), v7);
    A(1) = ADD(v14, v1);
    v9 = ADD(v9, v10);
    v1 = ADD(v1, v6);
    B(3) = SUB(v10, v6);
    A(3) = SUB(v9, v1);
    B(5) = SUB(v4, ADD(v10, v2));
    B(7) = SUB(v2, v12);
    v5 = ADD(v4, v5);
    B(11) = SUB(v8, v4);
    B(13) = SUB(v0, v8);
    A(13) = SUB(v7, v11);
    A(11) = SUB(SUB(v11, v3), v5);
    A(9) = SUB(v3, v13);
    A(7) = ADD(v13, v2);
    A(5) = SUB(SUB(v5, v2), v9);
#undef A
#undef B
}

static inline s32 gain32(s32 v, s32 g) { return sat16((s32)(((s64)v * g) >> 16)); }

#ifndef AUDIO_FAST
static inline s32 mr(s32 a, s32 b) { return (a * b + 0x4000) >> 15; }   /* never -32768 * -32768 with the window */

/* Eight taps, two by two as the microcode adds them */
#define TAPS(s, c, op, o) sat16(op(ADD(mr(s[o], c[o]), mr(s[o + 2], c[o + 2])), ADD(mr(s[o + 1], c[o + 1]), mr(s[o + 3], c[o + 3]))))
#define PLAIN(a, b) ((a) + (b))
#define MINUS(a, b) ((a) - (b))
#define ROW(s, c, op) ADD(ADD(TAPS(s, c, op, 0), TAPS(s, c, op, 8)), ADD(TAPS(s, c, op, 4), TAPS(s, c, op, 12)))

#endif

void mp3_synth(const u8 *tab, s16 *state, s16 *block, u32 offset)
{
    const u16 *cosines = (const u16 *)(const void *)tab;
    const s16 *window = (const s16 *)(const void *)(tab + 0x50);
    const s16 *in = block + 4;
    s16 *out = block, *bank = state, *other = state + 0x110;
    const s32 gain = (s32)((u32)(u16)block[0] << 16 | (u16)block[1]), gain_odd = (s32)((u32)(u16)block[2] << 16 | (u16)block[3]);
    u32 col = offset >> 1;
    s16 slot[32];
    for (int n = 0; n < 18; n++) {
        for (int i = 0; i < 32; i++) slot[i] = in[i];
        in += 32;
        transform(slot, cosines, bank + col, other + col);
#ifdef AUDIO_FAST
        {
            s32 v[32];
            const s32 g = gain, g2 = col & 1 ? gain_odd : gain;
            fast_window(v, bank, window, col);
            for (int i = 0; i < 17; i++) out[i] = gain32(sat16(v[i]), g);
            for (int i = 17; i < 32; i++) out[i] = gain32(sat16(v[i]), g2);
        }
#else
        /* The window rows hold their 16 values twice, so a start at any column needs no wrap. */
        const s16 *s = bank, *c = window + 16 - col;
        for (int i = 0; i < 16; i++, s += 16, c += 32) out[i] = gain32(ROW(s, c, PLAIN), gain);
        {
            const s32 e0 = ADD(ADD(ADD(mr(s[0], c[0]), mr(s[2], c[2])), ADD(mr(s[8], c[8]), mr(s[10], c[10]))),
                               ADD(ADD(mr(s[4], c[4]), mr(s[6], c[6])), ADD(mr(s[12], c[12]), mr(s[14], c[14]))));
            const s32 o0 = ADD(ADD(ADD(mr(s[1], c[1]), mr(s[3], c[3])), ADD(mr(s[9], c[9]), mr(s[11], c[11]))),
                               ADD(ADD(mr(s[5], c[5]), mr(s[7], c[7])), ADD(mr(s[13], c[13]), mr(s[15], c[15]))));
            out[16] = gain32(col & 1 ? e0 : o0, gain);
        }
        const s32 g2 = col & 1 ? gain_odd : gain;
        s = bank + 15 * 16; c = window + 17 * 32 + 15 - col;
        for (int i = 17; i < 32; i++, s -= 16, c += 32) out[i] = gain32(ROW(s, c, MINUS), g2);
#endif
        out += 32;
        { s16 *t = bank; bank = other; other = t; }
        col = (col - 1) & 15;
    }
}
