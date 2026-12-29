/* A small, slow and simple MIPS interpreter: the reference for the recompiled code. */
#ifndef INTERP_H
#define INTERP_H
#include "port.h"
#include <setjmp.h>

enum { FAULT_NONE, FAULT_ADDRESS, FAULT_ALIGN, FAULT_JUMP, FAULT_VALUE, FAULT_STEPS, FAULT_OTHER, FAULT_WAIT };

typedef struct {
    s64 r[32];
    u64 f[32];                  /* FR = 1: 32 separate 64-bit registers */
    s64 hi, lo;
    u32 fcsr, pc;
    int cc;
    /* Where the value of each register was loaded from: an address, 1 + n for entry value of register n (33 + n for
     * floating-point registers), 0 for unknown. The test uses it to replace values that lead to a fault. */
    u32 org[32], forg[32];
    u8 size[32];                /* size of that memory; 0x80: the value is an index or was shifted, not an address */
} Cpu;

extern u8 *im;                  /* the interpreter's own copy of the 4 MB of memory */
extern u8 *itext[2];            /* boot and game segment */
extern u32 itext_base[2], itext_end[2];
extern u8 *cover;               /* one byte per instruction, boot segment then game segment */
extern u32 *cover_new, cover_n; /* instructions reached for the first time */
extern u32 steps, max_steps;

typedef struct { u32 addr, old; } Undo;
#define JOURNAL_MAX 2000000
extern Undo *journal;           /* every write, as the word that was there before */
extern u32 journal_n;

extern u32 junk;                /* what unset registers and new stack frames hold */
extern u32 island[2];           /* the only part of the game segment that is data */

extern int keep_small;          /* leave results below the smallest normal float as they are */
extern u32 lowest_sp;           /* lowest stack pointer so far */
extern int trace;               /* print each instruction with its result */
extern jmp_buf fault_jmp;
extern int fault_kind, fault_size;
extern u32 fault_org, fault_pc, fault_addr;

#define RETURN_PC 0xDEAD0000u
void interp(Cpu *c, u32 pc);            /* runs until a jump to RETURN_PC */
int interp_call(Cpu *c, u32 target);    /* provided by the test: sees each call; nonzero if it did the call itself */
u32 interp_enter(Cpu *c, u32 target);   /* provided by the test: sees each jump, returns where to go on */
u32 im_read(u32 a, int n);
void im_write(u32 a, u32 v, int n);
#endif
