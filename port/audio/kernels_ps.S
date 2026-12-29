/* Inner loops of the audio tasks with the Gekko's paired singles. C versions of the same calculations are in audio_fast.c.
 *
 * The caller sets GQR4 to signed bytes, GQR5 to 16-bit integers that loads divide by 2048, GQR6 to 16-bit integers and GQR7
 * to floats, and restores them afterwards (audio_ps_begin, audio_ps_end). Every pair of 16-bit values lies on a 4-byte
 * boundary. A quantised store limits to 16 bits and cuts off the fraction, so 0.5 with the sign of the value is added before
 * where a value is not whole.
 *
 * Constants for all functions: half: +0.5 and -0.5. */
#if defined(GEKKO) || defined(__gamecube__)
#define S8  4
#define FIX 5
#define S16 6
#define F32 7
    .machine "750cl"
    .section .rodata
    .align 3
half:   .float 0.5, 0.5, -0.5, -0.5
big:    .float 12582912
    .text

    .globl audio_ps_begin
audio_ps_begin:                       /* void audio_ps_begin(u32 save[4]) */
    mfspr 0, 916
    stw   0, 0(3)
    mfspr 0, 917
    stw   0, 4(3)
    mfspr 0, 918
    stw   0, 8(3)
    mfspr 0, 919
    stw   0, 12(3)
    lis   0, 6
    ori   0, 0, 6
    mtspr 916, 0
    lis   0, 0x0B07
    mtspr 917, 0
    lis   0, 7
    ori   0, 0, 7
    mtspr 918, 0
    li    0, 0
    mtspr 919, 0
    isync
    blr

    .globl audio_ps_end
audio_ps_end:                         /* void audio_ps_end(const u32 save[4]) */
    lwz   0, 0(3)
    mtspr 916, 0
    lwz   0, 4(3)
    mtspr 917, 0
    lwz   0, 8(3)
    mtspr 918, 0
    lwz   0, 12(3)
    mtspr 919, 0
    isync
    blr

/* void ps_env4(const s16 *s, s16 *bus, const f32 *k, int pairs)
 * Adds one voice to four buses of 184 samples. k: four gains (32768 = 1) for two samples each, then four steps, also as pairs.
 *     a = round(s * 32767/32768)     d = limit(d + round((a * gain - d) / 32768))
 * as the microcode does. Rounding comes from adding a number so large that its last bit counts as one. */
.macro MIX2 d0, g0, d1, g1
    psq_l 1, \d0(4), 0, S16
    psq_l 2, \d1(4), 0, S16
    ps_msub 3, 0, \g0, 1
    ps_msub 4, 0, \g1, 2
    ps_madd 3, 3, 11, 10
    ps_madd 4, 4, 11, 10
    ps_sub 3, 3, 10
    ps_sub 4, 4, 10
    ps_add 3, 3, 1
    ps_add 4, 4, 2
    psq_st 3, \d0(4), 0, S16
    psq_st 4, \d1(4), 0, S16
.endm
.macro ENV_CONST
    mtctr 6
    lis   9, econ@ha
    la    9, econ@l(9)
    psq_l 10, 0(9), 0, F32
    psq_l 11, 8(9), 0, F32
    psq_l 12, 16(9), 0, F32
    psq_l 5,  0(5), 0, F32
    psq_l 6,  8(5), 0, F32
.endm
    .section .rodata
    .align 3
econ:   .float 12582912, 12582912, 0.000030517578125, 0.000030517578125, 0.999969482421875, 0.999969482421875
    .text

    .globl ps_env4
ps_env4:
    stwu  1, -32(1)
    stfd  14, 8(1)
    stfd  15, 16(1)
    ENV_CONST
    psq_l 7, 16(5), 0, F32
    psq_l 8, 24(5), 0, F32
    psq_l 9, 32(5), 0, F32
    psq_l 13, 40(5), 0, F32
    psq_l 14, 48(5), 0, F32
    psq_l 15, 56(5), 0, F32
1:  psq_l 0, 0(3), 0, S16
    addi  3, 3, 4
    ps_madd 0, 0, 12, 10
    ps_sub 0, 0, 10
    MIX2  0, 5, 0x170, 6
    ps_add 5, 5, 9
    ps_add 6, 6, 13
    MIX2  0x2E0, 7, 0x450, 8
    ps_add 7, 7, 14
    ps_add 8, 8, 15
    addi  4, 4, 4
    bdnz  1b
    lfd   14, 8(1)
    lfd   15, 16(1)
    addi  1, 1, 32
    blr

/* void ps_env4_flat(const s16 *s, s16 *bus, const f32 *k, int pairs): the same without steps */
    .globl ps_env4_flat
ps_env4_flat:
    ENV_CONST
    psq_l 7, 16(5), 0, F32
    psq_l 8, 24(5), 0, F32
1:  psq_l 0, 0(3), 0, S16
    addi  3, 3, 4
    ps_madd 0, 0, 12, 10
    ps_sub 0, 0, 10
    MIX2  0, 5, 0x170, 6
    MIX2  0x2E0, 7, 0x450, 8
    addi  4, 4, 4
    bdnz  1b
    blr

/* void ps_env2_flat(const s16 *s, s16 *bus, const f32 *k, int pairs): only the first two buses */
    .globl ps_env2_flat
ps_env2_flat:
    ENV_CONST
1:  psq_l 0, 0(3), 0, S16
    addi  3, 3, 4
    ps_madd 0, 0, 12, 10
    ps_sub 0, 0, 10
    MIX2  0, 5, 0x170, 6
    addi  4, 4, 4
    bdnz  1b
    blr

/* void ps_to_float(f32 *d, const s16 *s, int groups): eight samples each */
    .globl ps_to_float
ps_to_float:
    mtctr 5
1:  psq_l 0, 0(4), 0, S16
    psq_l 1, 4(4), 0, S16
    psq_l 2, 8(4), 0, S16
    psq_l 3, 12(4), 0, S16
    addi  4, 4, 16
    psq_st 0, 0(3), 0, F32
    psq_st 1, 8(3), 0, F32
    psq_st 2, 16(3), 0, F32
    psq_st 3, 24(3), 0, F32
    addi  3, 3, 32
    bdnz  1b
    blr

/* void ps_mix(s16 *d, const s16 *s, const f32 *k, int groups): d = d * k[0] + s * k[1], eight samples each */
    .globl ps_mix
ps_mix:
    mtctr 6
    lis   7, half@ha
    la    7, half@l(7)
    psq_l 8, 0(7), 0, F32
    psq_l 9, 8(7), 0, F32
    psq_l 10, 0(5), 0, F32
1:  psq_l 0, 0(3), 0, S16
    psq_l 1, 4(3), 0, S16
    psq_l 2, 8(3), 0, S16
    ps_muls0 0, 0, 10
    psq_l 3, 12(3), 0, S16
    ps_muls0 1, 1, 10
    psq_l 4, 0(4), 0, S16
    ps_muls0 2, 2, 10
    psq_l 5, 4(4), 0, S16
    ps_muls0 3, 3, 10
    psq_l 6, 8(4), 0, S16
    ps_madds1 0, 4, 10, 0
    psq_l 7, 12(4), 0, S16
    ps_madds1 1, 5, 10, 1
    addi  4, 4, 16
    ps_madds1 2, 6, 10, 2
    ps_madds1 3, 7, 10, 3
    ps_sel 4, 0, 8, 9
    ps_sel 5, 1, 8, 9
    ps_sel 6, 2, 8, 9
    ps_sel 7, 3, 8, 9
    ps_add 0, 0, 4
    ps_add 1, 1, 5
    ps_add 2, 2, 6
    ps_add 3, 3, 7
    psq_st 0, 0(3), 0, S16
    psq_st 1, 4(3), 0, S16
    psq_st 2, 8(3), 0, S16
    psq_st 3, 12(3), 0, S16
    addi  3, 3, 16
    bdnz  1b
    blr

/* u32 ps_resample(s16 *d, const f32 *x, const f32 *table, u32 pos, u32 step, int pairs)
 * Four-tap interpolation. pos: whole samples in the upper half, the top six bits below pick the table row of four floats.
 * Returns the position after the last sample.
 * The microcode rounds every product. Here each sum starts at a number so large that its last bit counts as one, so the
 * multiply-add rounds in the same way; only an exact half can go the other way. */
    .globl ps_resample
ps_resample:
    mtctr 8
    lis   9, big@ha
    la    9, big@l(9)
    psq_l 10, 0(9), 1, F32
    ps_merge00 10, 10, 10
    addi  10, 4, 8              /* second pair of samples and of factors */
    addi  11, 5, 8
1:  rlwinm 0, 6, 18, 14, 29     /* sample * 4 */
    rlwinm 8, 6, 26, 22, 27     /* row * 16 */
    psq_lx 0, 4, 0, 0, F32
    psq_lx 1, 5, 8, 0, F32
    add   6, 6, 7
    psq_lx 2, 10, 0, 0, F32
    psq_lx 3, 11, 8, 0, F32
    ps_madd 0, 0, 1, 10
    rlwinm 0, 6, 18, 14, 29
    rlwinm 8, 6, 26, 22, 27
    psq_lx 4, 4, 0, 0, F32
    psq_lx 5, 5, 8, 0, F32
    ps_madd 0, 2, 3, 0
    psq_lx 6, 10, 0, 0, F32
    psq_lx 7, 11, 8, 0, F32
    ps_madd 4, 4, 5, 10
    add   6, 6, 7
    ps_sub 0, 0, 10
    ps_madd 4, 6, 7, 4
    ps_sub 4, 4, 10
    ps_sum0 0, 0, 0, 0
    ps_sum1 0, 4, 0, 4          /* first result stays in the first half */
    psq_st 0, 0(3), 0, S16
    addi  3, 3, 4
    bdnz  1b
    mr    3, 6
    blr

/* Recursive filter, eight samples at a time. y = P * y[-2] + Q * y[-1] + the sum of x[j] * (1, Q0, Q1, ...) moved by j places.
 *   f0-f3   sums                 f4-f7   x, in pairs          f8      y[-2], y[-1]        f9, f10 0 and almost -1
 *   f14-f17 P                    f18-f21 Q                    f22-f25 1, Q0 to Q6         f12     0, 1  (then f18-f20)
 * Sums are rounded to 24 bits. The result is rounded down as in the microcode, except where that error crosses a whole
 * number. */
    .section .rodata
    .align 3
fcon:   .float 0, 0, -0.9990234375, -0.9990234375, 1, 1, 0, 1
    .text

.macro SAVE14
    stwu  1, -112(1)
    stfd  14, 8(1)
    stfd  15, 16(1)
    stfd  16, 24(1)
    stfd  17, 32(1)
    stfd  18, 40(1)
    stfd  19, 48(1)
    stfd  20, 56(1)
    stfd  21, 64(1)
    stfd  22, 72(1)
    stfd  23, 80(1)
    stfd  24, 88(1)
    stfd  25, 96(1)
.endm
.macro LOAD14
    lfd   14, 8(1)
    lfd   15, 16(1)
    lfd   16, 24(1)
    lfd   17, 32(1)
    lfd   18, 40(1)
    lfd   19, 48(1)
    lfd   20, 56(1)
    lfd   21, 64(1)
    lfd   22, 72(1)
    lfd   23, 80(1)
    lfd   24, 88(1)
    lfd   25, 96(1)
    addi  1, 1, 112
.endm
.macro CONV
    ps_madds0 0, 22, 4, 0
    ps_madds0 1, 23, 4, 1
    ps_madds0 2, 24, 4, 2
    ps_madds0 3, 25, 4, 3
    ps_madds1 0, 12, 4, 0
    ps_madds1 1, 18, 4, 1
    ps_madds1 2, 19, 4, 2
    ps_madds1 3, 20, 4, 3
    ps_sel    4, 0, 9, 10
    ps_madds0 1, 22, 5, 1
    ps_madds0 2, 23, 5, 2
    ps_madds0 3, 24, 5, 3
    ps_add    0, 0, 4
    ps_madds1 1, 12, 5, 1
    ps_madds1 2, 18, 5, 2
    ps_madds1 3, 19, 5, 3
    psq_st    0, 0(3), 0, S16
    ps_sel    4, 1, 9, 10
    ps_madds0 2, 22, 6, 2
    ps_madds0 3, 23, 6, 3
    ps_add    1, 1, 4
    ps_madds1 2, 12, 6, 2
    ps_madds1 3, 18, 6, 3
    psq_st    1, 4(3), 0, S16
    ps_sel    4, 2, 9, 10
    ps_madds0 3, 22, 7, 3
    ps_add    2, 2, 4
    ps_madds1 3, 12, 7, 3
    psq_st    2, 8(3), 0, S16
    ps_sel    4, 3, 9, 10
    ps_add    3, 3, 4
    psq_st    3, 12(3), 0, S16
.endm

/* void ps_adpcm(s16 *out, const u8 *in, const s16 *book, int frames, const s8 *nibbles, const f32 *scale)
 * nibbles: two signed values for every byte. scale: 16 powers of two. The two samples before out are the history.
 *
 * The result is exact, because small errors would grow in the recursion. 24 bits are too few for the whole sum, so it is kept
 * in three parts that are exact each: the history's high bytes, its low bytes, and the residual. q is the nearest whole
 * number to the rounded total; the rest after taking q away from the parts is exact again and its sign tells whether q is
 * one too high.
 *   f0-f3   high, residual, low, q for one pair of samples       f8, f9, f13, f26 the same for the next pair
 *   f4-f7   residuals     f27, f28 history: high, low part       f10 -1     f11, f29 for rounding to 256 and to 1 */
.macro PARTS p0, p1, q0, q1
    ps_muls0 0, \p0, 27
    ps_muls0 8, \p1, 27
    ps_muls0 2, \p0, 28
    ps_muls0 13, \p1, 28
    ps_madds1 0, \q0, 27, 0
    ps_madds1 8, \q1, 27, 8
    ps_madds1 2, \q0, 28, 2
    ps_madds1 13, \q1, 28, 13
.endm
.macro FINISH at
    ps_add 3, 0, 1
    ps_add 26, 8, 9
    ps_add 3, 3, 2
    ps_add 26, 26, 13
    ps_add 3, 3, 29
    ps_add 26, 26, 29
    ps_sub 3, 3, 29
    ps_sub 26, 26, 29
    ps_sub 0, 0, 3
    ps_sub 8, 8, 26
    ps_add 0, 0, 1
    ps_add 8, 8, 9
    ps_add 1, 3, 10
    ps_add 0, 0, 2
    ps_add 8, 8, 13
    ps_add 9, 26, 10
    ps_sel 0, 0, 3, 1
    ps_sel 8, 8, 26, 9
    psq_st 0, \at(3), 0, S16
    psq_st 8, \at+4(3), 0, S16
.endm

    .section .rodata
    .align 3
acon:   .float -1, -1, 3221225472, 3221225472, 12582912, 12582912, 0, 1
    .text
    .globl ps_adpcm
ps_adpcm:
    stwu  1, -160(1)
    stfd  14, 8(1)
    stfd  15, 16(1)
    stfd  16, 24(1)
    stfd  17, 32(1)
    stfd  18, 40(1)
    stfd  19, 48(1)
    stfd  20, 56(1)
    stfd  21, 64(1)
    stfd  22, 72(1)
    stfd  23, 80(1)
    stfd  24, 88(1)
    stfd  25, 96(1)
    stfd  26, 104(1)
    stfd  27, 112(1)
    stfd  28, 120(1)
    stfd  29, 128(1)
    stfd  30, 136(1)
    stfd  31, 144(1)
    mtctr 6
    lis   9, acon@ha
    la    9, acon@l(9)
    psq_l 10, 0(9), 0, F32
    psq_l 11, 8(9), 0, F32
    psq_l 29, 16(9), 0, F32
    psq_l 12, 24(9), 0, F32
    ps_neg 31, 10
    psq_l 28, -4(3), 0, S16
    ps_add 27, 28, 11
    ps_sub 27, 27, 11
    ps_sub 28, 28, 27
1:  lbz   9, 0(4)
    lwz   10, 1(4)              /* both words first: the output may come close behind the input */
    lwz   11, 5(4)
    addi  4, 4, 9
    rlwinm 12, 9, 5, 23, 26
    rlwinm 9, 9, 30, 26, 29
    add   12, 12, 5
    psq_lx 30, 8, 9, 1, F32
    psq_l 18, 16(12), 0, FIX
    psq_l 19, 20(12), 0, FIX
    psq_l 20, 24(12), 0, FIX
    ps_merge00 22, 31, 18
    psq_l 21, 28(12), 0, FIX
    ps_merge10 23, 18, 19
    psq_l 14, 0(12), 0, FIX
    ps_merge10 24, 19, 20
    psq_l 15, 4(12), 0, FIX
    ps_merge10 25, 20, 21
    psq_l 16, 8(12), 0, FIX
    li    9, 2
    psq_l 17, 12(12), 0, FIX
2:  rlwinm 0, 10, 9, 23, 30
    rlwinm 6, 10, 17, 23, 30
    psq_lx 4, 7, 0, 0, S8
    rlwinm 12, 10, 25, 23, 30
    psq_lx 5, 7, 6, 0, S8
    ps_muls0 4, 4, 30
    rlwinm 0, 10, 1, 23, 30
    psq_lx 6, 7, 12, 0, S8
    ps_muls0 5, 5, 30
    psq_lx 7, 7, 0, 0, S8
    PARTS 14, 15, 18, 19
    ps_muls0 1, 22, 4
    ps_muls0 9, 23, 4
    ps_muls0 6, 6, 30
    ps_madds1 1, 12, 4, 1
    ps_madds1 9, 18, 4, 9
    ps_muls0 7, 7, 30
    ps_madds0 9, 22, 5, 9
    ps_madds1 9, 12, 5, 9
    FINISH 0
    PARTS 16, 17, 20, 21
    ps_muls0 1, 24, 4
    ps_muls0 9, 25, 4
    ps_madds1 1, 19, 4, 1
    ps_madds1 9, 20, 4, 9
    ps_madds0 1, 23, 5, 1
    ps_madds0 9, 24, 5, 9
    ps_madds1 1, 18, 5, 1
    ps_madds1 9, 19, 5, 9
    ps_madds0 1, 22, 6, 1
    ps_madds0 9, 23, 6, 9
    ps_madds1 1, 12, 6, 1
    ps_madds1 9, 18, 6, 9
    ps_madds0 9, 22, 7, 9
    ps_madds1 9, 12, 7, 9
    FINISH 8
    subic. 9, 9, 1
    mr    10, 11
    psq_l 28, 12(3), 0, S16
    addi  3, 3, 16
    ps_add 27, 28, 11
    ps_sub 27, 27, 11
    ps_sub 28, 28, 27
    bne   2b
    bdnz  1b
    lfd   14, 8(1)
    lfd   15, 16(1)
    lfd   16, 24(1)
    lfd   17, 32(1)
    lfd   18, 40(1)
    lfd   19, 48(1)
    lfd   20, 56(1)
    lfd   21, 64(1)
    lfd   22, 72(1)
    lfd   23, 80(1)
    lfd   24, 88(1)
    lfd   25, 96(1)
    lfd   26, 104(1)
    lfd   27, 112(1)
    lfd   28, 120(1)
    lfd   29, 128(1)
    lfd   30, 136(1)
    lfd   31, 144(1)
    addi  1, 1, 160
    blr

/* s32 ps_one_pole(s16 *p, const s16 *t, s32 y, int groups)
 * t: 24 factors in 1/16384: eight of y, then (gain, k0 to k6), then (0, gain, k0 to k5). Returns the last sample. */
    .globl ps_one_pole
ps_one_pole:
    SAVE14
    mtctr 6
    mfspr 0, 917
    lis   9, 0x0E07
    mtspr 917, 9
    isync
    sth   5, 104(1)
    sth   5, 106(1)
    psq_l 8, 104(1), 0, S16
    lis   9, fcon@ha
    la    9, fcon@l(9)
    psq_l 9, 0(9), 0, F32
    psq_l 10, 8(9), 0, F32
    psq_l 14, 0(4), 0, FIX
    psq_l 15, 4(4), 0, FIX
    psq_l 16, 8(4), 0, FIX
    psq_l 17, 12(4), 0, FIX
    psq_l 22, 16(4), 0, FIX
    psq_l 23, 20(4), 0, FIX
    psq_l 24, 24(4), 0, FIX
    psq_l 25, 28(4), 0, FIX
    psq_l 12, 32(4), 0, FIX
    psq_l 18, 36(4), 0, FIX
    psq_l 19, 40(4), 0, FIX
    psq_l 20, 44(4), 0, FIX
    mtspr 917, 0
1:  psq_l 4, 0(3), 0, S16
    ps_muls1 0, 14, 8
    psq_l 5, 4(3), 0, S16
    ps_muls1 1, 15, 8
    psq_l 6, 8(3), 0, S16
    ps_muls1 2, 16, 8
    psq_l 7, 12(3), 0, S16
    ps_muls1 3, 17, 8
    CONV
    psq_l 8, 12(3), 0, S16
    addi  3, 3, 16
    bdnz  1b
    lha   3, -2(3)
    LOAD14
    blr

/* void ps_window(s32 *out, const s16 *bank, const f32 *c, int rows, int bank_step, const f32 sign[2])
 * One value for each row: 16 products of a bank row (on a 32-byte boundary) and 16 factors, each rounded, added with one sign
 * for even and one for odd places. Factor rows are 32 floats apart. */
    .globl ps_window
ps_window:
    mtctr 6
    psq_l 10, 0(8), 0, F32
    lis   9, big@ha
    la    9, big@l(9)
    psq_l 11, 0(9), 1, F32
    ps_merge00 11, 11, 11
1:  psq_l 0, 0(4), 0, S16
    psq_l 1, 0(5), 0, F32
    psq_l 2, 4(4), 0, S16
    psq_l 3, 8(5), 0, F32
    ps_madd 4, 0, 1, 11
    psq_l 0, 8(4), 0, S16
    psq_l 1, 16(5), 0, F32
    ps_madd 5, 2, 3, 11
    psq_l 2, 12(4), 0, S16
    psq_l 3, 24(5), 0, F32
    ps_madd 4, 0, 1, 4
    psq_l 0, 16(4), 0, S16
    psq_l 1, 32(5), 0, F32
    ps_madd 5, 2, 3, 5
    psq_l 2, 20(4), 0, S16
    psq_l 3, 40(5), 0, F32
    ps_madd 4, 0, 1, 4
    psq_l 0, 24(4), 0, S16
    psq_l 1, 48(5), 0, F32
    ps_madd 5, 2, 3, 5
    psq_l 2, 28(4), 0, S16
    psq_l 3, 56(5), 0, F32
    ps_madd 4, 0, 1, 4
    addi  5, 5, 128
    ps_madd 5, 2, 3, 5
    add   4, 4, 7
    ps_sub 4, 4, 11
    ps_sub 5, 5, 11
    ps_add 4, 4, 5
    ps_mul 4, 4, 10
    ps_sum0 4, 4, 4, 4
    fctiwz 4, 4
    stfiwx 4, 0, 3
    addi  3, 3, 4
    bdnz  1b
    blr

/* u32 ps_fir(u32 *out, const u32 *in, const f32 *table, u32 pos, u32 step, u32 count)
 * Eight-tap filter for stereo frames, 128 table rows. Writes the right channel first, as the DMA wants it. Sets the GQRs
 * itself: it is not called from audio_run_task. */
    .globl ps_fir
ps_fir:
    cmpwi 8, 0
    beq   2f
    mtctr 8
    mfspr 11, 918
    mfspr 12, 919
    lis   0, 7
    ori   0, 0, 7
    mtspr 918, 0
    li    0, 0
    mtspr 919, 0
    isync
    lis   9, half@ha
    la    9, half@l(9)
    psq_l 12, 0(9), 0, F32
    psq_l 13, 8(9), 0, F32
1:  rlwinm 9, 6, 18, 14, 29     /* frame * 4 */
    rlwinm 10, 6, 28, 20, 26    /* row * 32 */
    add   9, 9, 4
    add   10, 10, 5
    psq_l 0, 0(9), 0, S16
    psq_l 8, 0(10), 0, F32
    psq_l 1, 4(9), 0, S16
    psq_l 9, 8(10), 0, F32
    ps_muls0 4, 0, 8
    psq_l 2, 8(9), 0, S16
    ps_muls1 5, 1, 8
    psq_l 3, 12(9), 0, S16
    add   6, 6, 7
    ps_madds0 4, 2, 9, 4
    psq_l 0, 16(9), 0, S16
    ps_madds1 5, 3, 9, 5
    psq_l 10, 16(10), 0, F32
    psq_l 1, 20(9), 0, S16
    ps_madds0 4, 0, 10, 4
    psq_l 2, 24(9), 0, S16
    ps_madds1 5, 1, 10, 5
    psq_l 11, 24(10), 0, F32
    psq_l 3, 28(9), 0, S16
    ps_madds0 4, 2, 11, 4
    ps_madds1 5, 3, 11, 5
    ps_add 4, 4, 5
    ps_sel 5, 4, 12, 13
    ps_add 4, 4, 5
    ps_merge10 4, 4, 4
    psq_st 4, 0(3), 0, S16
    addi  3, 3, 4
    bdnz  1b
    mtspr 918, 11
    mtspr 919, 12
    isync
2:  mr    3, 6
    blr
#endif
#ifdef __linux__
    .section .note.GNU-stack, "", @progbits
#endif
