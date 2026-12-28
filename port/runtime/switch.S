/* void rt_switch(u32 *save_sp, u32 new_sp);
 * Cooperative thread switch for 32-bit PowerPC, the same on the GameCube and under Linux. Saves what a C call must keep:
 * r14-r31, f14-f31 and CR. r2 and r13 are constant. Only the first half of the floating point registers is kept, as
 * the calling convention says; no paired-single value may live across a call. */
    .text
    .globl rt_switch
    .type rt_switch, @function
rt_switch:
    mflr  0
    stw   0, 4(1)
    stwu  1, -240(1)
    mfcr  0
    stw   0, 8(1)
    stmw  14, 12(1)
    .irp n, 14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
    stfd  \n, 88+(\n-14)*8(1)
    .endr
    stw   1, 0(3)
    mr    1, 4
    .irp n, 14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
    lfd   \n, 88+(\n-14)*8(1)
    .endr
    lmw   14, 12(1)
    lwz   0, 8(1)
    mtcr  0
    addi  1, 1, 240
    lwz   0, 4(1)
    mtlr  0
    blr
    .size rt_switch, .-rt_switch
#ifdef __linux__
    .section .note.GNU-stack, "", @progbits
#endif
