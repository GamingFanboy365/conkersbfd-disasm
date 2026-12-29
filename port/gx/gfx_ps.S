/* Vertex work with paired singles. The same in plain C, and what the arguments mean: gfx_vtxc.c.
 * GQR4 signed bytes, GQR5 unsigned 16-bit integers divided by 65536, GQR6 signed 16-bit integers, GQR7 unsigned bytes. */
#ifdef __gamecube__
#define F32 0
#define S8  4
#define U16 5
#define S16 6
#define U8  7
#define ROW 272                 /* one array in LightWork */

    .text
/* u32 gfx_ps_begin(void) sets the registers; the old ones go to save[4] */
    .global gfx_ps_begin
gfx_ps_begin:
    mfspr 0, 916
    stw 0, 0(3)
    mfspr 0, 917
    stw 0, 4(3)
    mfspr 0, 918
    stw 0, 8(3)
    mfspr 0, 919
    stw 0, 12(3)
    lis 0, 0x0006
    ori 0, 0, 0x0006
    mtspr 916, 0
    lis 0, 0x1005
    ori 0, 0, 0x1005
    mtspr 917, 0
    lis 0, 0x0007
    ori 0, 0, 0x0007
    mtspr 918, 0
    lis 0, 0x0004
    ori 0, 0, 0x0004
    mtspr 919, 0
    isync
    blr
    .global gfx_ps_end
gfx_ps_end:
    lwz 0, 0(3)
    mtspr 916, 0
    lwz 0, 4(3)
    mtspr 917, 0
    lwz 0, 8(3)
    mtspr 918, 0
    lwz 0, 12(3)
    mtspr 919, 0
    isync
    blr

/* void v_mat_read(f32 *out, const void *n64) */
    .global v_mat_read
v_mat_read:
    li 0, 8
    mtctr 0
    addi 3, 3, -8
1:  psq_l 0, 0(4), 0, S16
    psq_l 1, 32(4), 0, U16
    addi 4, 4, 4
    ps_add 0, 0, 1
    psq_stu 0, 8(3), 0, F32
    bdnz 1b
    blr

/* void v_mat_mul(f32 *out, const f32 *a, const f32 *b); out may be a or b */
    .global v_mat_mul
v_mat_mul:
    stwu 1, -48(1)
    stfd 14, 8(1)
    stfd 15, 16(1)
    stfd 16, 24(1)
    stfd 17, 32(1)
    psq_l 0, 0(5), 0, F32
    psq_l 1, 8(5), 0, F32
    psq_l 2, 16(5), 0, F32
    psq_l 3, 24(5), 0, F32
    psq_l 4, 32(5), 0, F32
    psq_l 5, 40(5), 0, F32
    psq_l 6, 48(5), 0, F32
    psq_l 7, 56(5), 0, F32
    li 0, 4
    mtctr 0
1:  psq_l 8, 0(4), 0, F32
    psq_l 9, 8(4), 0, F32
    ps_muls0 10, 0, 8
    ps_muls0 11, 1, 8
    addi 4, 4, 16
    ps_madds1 10, 2, 8, 10
    ps_madds1 11, 3, 8, 11
    ps_madds0 10, 4, 9, 10
    ps_madds0 11, 5, 9, 11
    ps_madds1 10, 6, 9, 10
    ps_madds1 11, 7, 9, 11
    psq_st 10, 0(3), 0, F32
    psq_st 11, 8(3), 0, F32
    addi 3, 3, 16
    bdnz 1b
    lfd 14, 8(1)
    lfd 15, 16(1)
    lfd 16, 24(1)
    lfd 17, 32(1)
    addi 1, 1, 48
    blr

/* void v_transform(Vert *out, const void *n64, const f32 *m, u32 count, f32 near)
 * m: matrix, row by row. Registers: rows 0-3 of x and y in 0-3, of w and -w in 4-7 */
    .global v_transform
v_transform:
    stwu 1, -32(1)
    stfd 14, 8(1)
    mtctr 6
    fmr 14, 1
    psq_l 4, 12(5), 1, F32
    psq_l 5, 28(5), 1, F32
    psq_l 6, 44(5), 1, F32
    psq_l 7, 60(5), 1, F32
    ps_neg 8, 4
    psq_l 0, 0(5), 0, F32
    ps_neg 9, 5
    psq_l 1, 16(5), 0, F32
    ps_neg 10, 6
    psq_l 2, 32(5), 0, F32
    ps_neg 11, 7
    psq_l 3, 48(5), 0, F32
    ps_merge00 4, 4, 8
    ps_merge00 5, 5, 9
    ps_merge00 6, 6, 10
    ps_merge00 7, 7, 11
    lis 11, 0x4400              /* bits of the condition register that mean: outside */
    ori 11, 11, 0x0888
1:  psq_l 8, 0(4), 0, S16
    li 12, 64
    psq_l 9, 4(4), 1, S16
    dcbt 12, 4
    ps_madds0 10, 0, 8, 3       /* x y */
    lwz 9, 8(4)
    ps_madds0 11, 4, 8, 7       /* w -w */
    lwz 10, 12(4)
    ps_madds1 10, 1, 8, 10
    ps_madds1 11, 5, 8, 11
    addi 4, 4, 16
    ps_madds0 10, 2, 9, 10
    ps_madds0 11, 6, 9, 11
    stw 10, 12(3)
    ps_merge00 12, 11, 11       /* w w */
    ps_merge11 13, 11, 11       /* -w -w */
    stw 9, 16(3)
    ps_cmpo0 0, 10, 12          /* x > w */
    psq_st 10, 0(3), 0, F32
    ps_cmpo1 1, 10, 12          /* y > w */
    stfs 11, 24(3)
    ps_cmpo0 5, 10, 13          /* x < -w */
    psq_st 13, 8(3), 1, F32
    ps_cmpo1 6, 10, 13          /* y < -w */
    fcmpo 7, 11, 14             /* w < near */
    mfcr 0
    and 0, 0, 11
    stw 0, 20(3)
    addi 3, 3, 32
    bdnz 1b
    lfd 14, 8(1)
    addi 1, 1, 32
    blr

/* void v_eye(LightWork *k, const void *n64, const f32 *m, u32 count, const s8 *normals)
 * m: eye x and y columns row by row (8), eye z column doubled (8). normals 0: they are in the colour */
    .global v_eye
v_eye:
    mtctr 6
    psq_l 0, 0(5), 0, F32
    psq_l 1, 8(5), 0, F32
    psq_l 2, 16(5), 0, F32
    psq_l 3, 24(5), 0, F32
    psq_l 4, 32(5), 0, F32
    psq_l 5, 40(5), 0, F32
    psq_l 6, 48(5), 0, F32
    psq_l 7, 56(5), 0, F32
    li 8, 2
    addi 9, 4, 7
    cmpwi 7, 0
    addi 3, 3, -4
    bne 1f
    addi 7, 4, 12
    addi 9, 4, 14
    li 8, 16
1:  psq_l 8, 0(4), 0, S16
    psq_l 9, 4(4), 1, S16
    ps_madds0 10, 0, 8, 3
    psq_l 12, 0(7), 0, S8       /* normal x y */
    ps_madds0 11, 4, 8, 7
    psq_l 13, 0(9), 1, S8       /* normal z */
    ps_madds1 10, 1, 8, 10
    ps_madds1 11, 5, 8, 11
    add 7, 7, 8
    ps_madds0 10, 2, 9, 10
    ps_madds0 11, 6, 9, 11
    addi 4, 4, 16
    stfs 12, 3*ROW+4(3)
    ps_merge11 12, 12, 12
    addi 9, 9, 16
    stfs 13, 5*ROW+4(3)
    ps_merge11 8, 10, 10
    stfs 11, 2*ROW+4(3)
    stfs 12, 4*ROW+4(3)
    stfs 8, ROW+4(3)
    stfsu 10, 4(3)
    bdnz 1b
    blr

/* void v_base(LightWork *k, const f32 *ambient, const Light *directional, u32 pairs): ambient colour and one directional light */
    .global v_base
v_base:
    mtctr 6
    lfs 0, 0(4)
    lfs 1, 4(4)
    lfs 2, 8(4)
    lfs 3, 0(5)
    lfs 4, 4(5)
    lfs 5, 8(5)
    lfs 6, 28(5)
    lfs 7, 32(5)
    lfs 8, 36(5)
    ps_sub 9, 0, 0              /* zero */
    addi 7, 3, 6*ROW
    addi 3, 3, 3*ROW
1:  psq_l 10, 0(3), 0, F32
    psq_l 11, ROW(3), 0, F32
    psq_l 12, 2*ROW(3), 0, F32
    ps_mul 10, 10, 6
    addi 3, 3, 8
    ps_madd 10, 11, 7, 10
    ps_madd 10, 12, 8, 10
    ps_sel 10, 10, 10, 9
    ps_madd 11, 10, 3, 0
    ps_madd 12, 10, 4, 1
    ps_madd 13, 10, 5, 2
    psq_st 11, 0(7), 0, F32
    psq_st 12, ROW(7), 0, F32
    psq_st 13, 2*ROW(7), 0, F32
    addi 7, 7, 8
    bdnz 1b
    blr

/* void v_light(LightWork *k, const Light *l, u32 pairs, f32 one): adds one point light */
    .macro LIGHT_START
    stwu 1, -96(1)
    stfd 14, 8(1)
    stfd 15, 16(1)
    stfd 16, 24(1)
    stfd 17, 32(1)
    stfd 18, 40(1)
    stfd 19, 48(1)
    stfd 20, 56(1)
    mtctr 5
    ps_merge00 7, 1, 1          /* one one */
    lfs 0, 16(4)
    lfs 1, 20(4)
    lfs 2, 24(4)
    lfs 3, 12(4)
    lfs 4, 0(4)
    lfs 5, 4(4)
    lfs 6, 8(4)
    addi 7, 3, 6*ROW
    .endm
    .macro LIGHT_END
    lfd 14, 8(1)
    lfd 15, 16(1)
    lfd 16, 24(1)
    lfd 17, 32(1)
    lfd 18, 40(1)
    lfd 19, 48(1)
    lfd 20, 56(1)
    addi 1, 1, 96
    blr
    .endm

    .global v_light
v_light:
    LIGHT_START
1:  psq_l 8, 0(3), 0, F32
    psq_l 9, ROW(3), 0, F32
    psq_l 10, 2*ROW(3), 0, F32
    ps_sub 8, 8, 0
    ps_sub 9, 9, 1
    addi 3, 3, 8
    ps_sub 10, 10, 2
    ps_mul 11, 8, 8
    psq_l 12, 0(7), 0, F32
    ps_madd 11, 9, 9, 11
    psq_l 13, ROW(7), 0, F32
    ps_madd 11, 10, 10, 11      /* distance squared */
    psq_l 14, 2*ROW(7), 0, F32
    ps_res 11, 11
    ps_mul 11, 11, 3            /* power / distance squared, at most 1 */
    ps_sub 8, 7, 11
    ps_sel 11, 8, 11, 7
    ps_madd 12, 11, 4, 12
    ps_madd 13, 11, 5, 13
    ps_madd 14, 11, 6, 14
    psq_st 12, 0(7), 0, F32
    psq_st 13, ROW(7), 0, F32
    psq_st 14, 2*ROW(7), 0, F32
    addi 7, 7, 8
    bdnz 1b
    LIGHT_END

/* void v_light2(LightWork *k, const Light *l, const Light *l2, u32 pairs, f32 one): two point lights at once */
    .global v_light2
v_light2:
    stwu 1, -112(1)
    stfd 14, 8(1)
    stfd 15, 16(1)
    stfd 16, 24(1)
    stfd 17, 32(1)
    stfd 18, 40(1)
    stfd 19, 48(1)
    stfd 20, 56(1)
    stfd 21, 64(1)
    stfd 22, 72(1)
    stfd 23, 80(1)
    stfd 24, 88(1)
    mtctr 6
    ps_merge00 7, 1, 1          /* one one */
    lfs 0, 16(4)
    lfs 1, 20(4)
    lfs 2, 24(4)
    lfs 3, 12(4)
    lfs 4, 0(4)
    lfs 5, 4(4)
    lfs 6, 8(4)
    lfs 15, 16(5)
    lfs 16, 20(5)
    lfs 17, 24(5)
    lfs 18, 12(5)
    lfs 19, 0(5)
    lfs 20, 4(5)
    lfs 21, 8(5)
    addi 7, 3, 6*ROW
1:  psq_l 8, 0(3), 0, F32
    psq_l 9, ROW(3), 0, F32
    psq_l 10, 2*ROW(3), 0, F32
    ps_sub 11, 8, 0
    ps_sub 22, 8, 15
    ps_sub 12, 9, 1
    ps_sub 23, 9, 16
    ps_mul 11, 11, 11
    addi 3, 3, 8
    ps_mul 22, 22, 22
    ps_sub 13, 10, 2
    ps_sub 24, 10, 17
    ps_madd 11, 12, 12, 11
    psq_l 12, 0(7), 0, F32
    ps_madd 22, 23, 23, 22
    ps_madd 11, 13, 13, 11      /* distances squared */
    psq_l 13, ROW(7), 0, F32
    ps_madd 22, 24, 24, 22
    psq_l 14, 2*ROW(7), 0, F32
    ps_res 11, 11
    ps_res 22, 22
    ps_mul 11, 11, 3
    ps_mul 22, 22, 18
    ps_sub 8, 7, 11
    ps_sub 9, 7, 22
    ps_sel 11, 8, 11, 7
    ps_sel 22, 9, 22, 7
    ps_madd 12, 11, 4, 12
    ps_madd 13, 11, 5, 13
    ps_madd 14, 11, 6, 14
    ps_madd 12, 22, 19, 12
    ps_madd 13, 22, 20, 13
    ps_madd 14, 22, 21, 14
    psq_st 12, 0(7), 0, F32
    psq_st 13, ROW(7), 0, F32
    psq_st 14, 2*ROW(7), 0, F32
    addi 7, 7, 8
    bdnz 1b
    lfd 14, 8(1)
    lfd 15, 16(1)
    lfd 16, 24(1)
    lfd 17, 32(1)
    lfd 18, 40(1)
    lfd 19, 48(1)
    lfd 20, 56(1)
    lfd 21, 64(1)
    lfd 22, 72(1)
    lfd 23, 80(1)
    lfd 24, 88(1)
    addi 1, 1, 112
    blr

/* void v_lights_dir(LightWork *k, const Light *lights, const u32 *list, u32 n, u32 pairs, f32 one)
 * the same as v_light for each light in the list (n is not 0), times the angle between the normal and the light's direction */
    .global v_lights_dir
v_lights_dir:
    stwu 1, -96(1)
    stfd 14, 8(1)
    stfd 15, 16(1)
    stfd 16, 24(1)
    stfd 17, 32(1)
    stfd 18, 40(1)
    stfd 19, 48(1)
    stfd 20, 56(1)
    ps_merge00 7, 1, 1          /* one one */
    ps_sub 18, 7, 7
    mr 8, 3
    mr 9, 4
    addi 5, 5, -4
2:  lwzu 4, 4(5)
    mulli 4, 4, 40
    mtctr 7
    add 4, 4, 9
    mr 3, 8
    lfs 0, 16(4)
    lfs 1, 20(4)
    lfs 2, 24(4)
    lfs 3, 12(4)
    lfs 4, 0(4)
    lfs 5, 4(4)
    lfs 6, 8(4)
    lfs 15, 28(4)
    lfs 16, 32(4)
    lfs 17, 36(4)
    addi 10, 3, 6*ROW
1:  psq_l 8, 0(3), 0, F32
    psq_l 9, ROW(3), 0, F32
    psq_l 10, 2*ROW(3), 0, F32
    ps_sub 8, 8, 0
    ps_sub 9, 9, 1
    psq_l 19, 3*ROW(3), 0, F32
    ps_sub 10, 10, 2
    ps_mul 11, 8, 8
    psq_l 20, 4*ROW(3), 0, F32
    ps_mul 19, 19, 15
    ps_madd 11, 9, 9, 11
    psq_l 8, 5*ROW(3), 0, F32
    ps_madd 19, 20, 16, 19
    ps_madd 11, 10, 10, 11
    psq_l 12, 0(10), 0, F32
    ps_madd 19, 8, 17, 19
    addi 3, 3, 8
    ps_res 11, 11
    psq_l 13, ROW(10), 0, F32
    ps_mul 11, 11, 3
    ps_sel 19, 19, 19, 18
    psq_l 14, 2*ROW(10), 0, F32
    ps_sub 8, 7, 11
    ps_sel 11, 8, 11, 7
    ps_mul 11, 11, 19
    ps_madd 12, 11, 4, 12
    ps_madd 13, 11, 5, 13
    ps_madd 14, 11, 6, 14
    psq_st 12, 0(10), 0, F32
    psq_st 13, ROW(10), 0, F32
    psq_st 14, 2*ROW(10), 0, F32
    addi 10, 10, 8
    bdnz 1b
    addic. 6, 6, -1
    bne 2b
    LIGHT_END

/* void v_colour(Vert *out, const LightWork *k, const void *n64, u32 count, const f32 *c): min(sum, 255) * vertex colour + extra.
 * c: 255, 1/255. Sums in arrays 6-8, extra in 9-11. Vertices with a negative byte 6 keep their colour */
    .global v_colour
v_colour:
    mtctr 6
    lfs 0, 0(7)
    lfs 1, 4(7)
    addi 4, 4, 6*ROW
1:  lbz 0, 6(5)
    lfs 2, 0(4)
    andi. 0, 0, 0x80
    lfs 3, ROW(4)
    bne 2f
    lfs 4, 2*ROW(4)
    ps_merge00 2, 2, 3
    lfs 5, 3*ROW(4)
    lfs 6, 4*ROW(4)
    ps_sub 8, 0, 2
    lfs 7, 5*ROW(4)
    ps_merge00 5, 5, 6
    psq_l 9, 12(5), 0, U8
    ps_sub 11, 0, 4
    psq_l 10, 14(5), 1, U8
    ps_sel 2, 8, 2, 0
    ps_sel 4, 11, 4, 0
    ps_mul 9, 9, 1
    ps_mul 10, 10, 1
    ps_madd 2, 2, 9, 5
    ps_madd 4, 4, 10, 7
    psq_st 2, 12(3), 0, U8
    psq_st 4, 14(3), 1, U8
2:  addi 4, 4, 4
    addi 5, 5, 16
    addi 3, 3, 32
    bdnz 1b
    blr
#endif
