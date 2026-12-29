/* First steps of the program, in place of libogc's PPCEarlyInit (linked with --wrap=PPCEarlyInit).
 *
 * libogc resets the L2 cache while dynamic power management (HID0[DPM]) is on and waits for the end without a limit.
 * IBM's manuals for this processor family forbid that reset with DPM on. Here: write everything back, caches off,
 * DPM off, reset L2 with a limit on the wait, and only then DPM and the caches on.
 * Built with OLD_INIT it calls libogc's version instead, between the same two bars. */
        .section .text.early,"ax"
        .globl  __wrap_PPCEarlyInit
        .balign 32
__wrap_PPCEarlyInit:
        mflr    31
        oris    31,31,0x8000
        mfmsr   3
        rlwinm  3,3,0,17,15             /* interrupts off */
        mtmsr   3
        isync
        lis     1,early_stack_top@ha
        addi    1,1,early_stack_top@l
        li      0,0
        stwu    0,-16(1)
        li      3,3
        bl      early_bar
#ifdef OLD_INIT
        bl      __real_PPCEarlyInit
#else
        lis     3,0x8000                /* 24 MB: write back what the loader left in L1 and L2 */
        lis     4,0x000C
        mtctr   4
1:      dcbf    0,3
        addi    3,3,32
        bdnz    1b
        sync
        lis     3,(real_mode-0x80000000)@h
        ori     3,3,(real_mode-0x80000000)@l
        mtsrr0  3
        li      3,0x3002                /* FP, ME, RI; address translation off */
        mtsrr1  3
        rfi
        .balign 32
real_mode:
        li      0,0
        lis     3,0x0001                /* L1 off, DPM off */
        ori     3,3,0x0264
        sync
        mtspr   1008,3
        isync
        sync
        mtspr   1017,0                  /* L2 off */
        sync
        isync
        lis     4,0x0010                /* at most a million looks at the busy bit */
        mtctr   4
        lis     3,0x0020                /* L2CR[L2I] */
        mtspr   1017,3
        sync
        isync
2:      mfspr   3,1017
        andi.   3,3,1
        beq     3f
        bdnz    2b
3:      mfctr   30                      /* 0: it never ended, L2 stays off */
        mtspr   1017,0
        sync
        isync
        lis     3,0xA000                /* HID2: paired singles and their loads; no locked cache, no write gather */
        mtspr   920,3
        isync
        mtspr   528,0
        mtspr   530,0
        mtspr   532,0
        mtspr   534,0
        mtspr   536,0
        mtspr   538,0
        mtspr   540,0
        mtspr   542,0
        isync
        li      3,0x0002                /* 0x80000000: RAM, cached */
        lis     4,0x8000
        ori     4,4,0x1FFF
        mtspr   529,3
        mtspr   528,4
        mtspr   537,3
        mtspr   536,4
        li      3,0x002A                /* 0xC0000000: RAM and hardware, not cached */
        lis     4,0xC000
        ori     4,4,0x1FFF
        mtspr   539,3
        mtspr   538,4
        isync
        lis     3,0x8000                /* no segments: any other address is an exception */
        .irp    n,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15
        mtsr    \n,3
        .endr
        .irp    n,912,913,914,915,916,917,918,919,952,956,953,954,957,958
        mtspr   \n,0                    /* paired-single formats, performance counters */
        .endr
        cmpwi   30,0
        beq     4f
        lis     3,0x8000
        mtspr   1017,3
4:      sync
        lis     3,0x0011                /* DPM and the L1 caches on, and emptied: that works only while they are on */
        ori     3,3,0xCE64
        mtspr   1008,3
        isync
        lis     3,5f@h
        ori     3,3,5f@l
        mtsrr0  3
        li      3,0x3032
        mtsrr1  3
        rfi
5:      lis     3,early_zero@ha
        lfd     0,early_zero@l(3)
        mtfsf   255,0
        mtfsb1  29
        lis     3,early_l2@ha
        stw     30,early_l2@l(3)
#endif
        li      3,4
        bl      early_bar
        mtlr    31
        blr

        .data
        .balign 8
early_zero: .long 0,0
        .globl  early_l2
early_l2: .long -1
        .section .bss.early,"aw",@nobits
        .balign 32
        .space  0x800
early_stack_top:
        .space  32
