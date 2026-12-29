/* Start-up progress without libogc, interrupts or the loader's help: one more coloured bar for each step reached.
 * Points the video hardware at a buffer of our own, in whatever mode the loader left it. Below 16 MB, so that the
 * address needs no shift; the memory belongs to nobody until the program's own screen is up. */
#ifndef BARS_H
#define BARS_H
#define BARS_AT 0x00F00000u
static inline void bars(unsigned step)          /* 1... */
{
    static const unsigned colour[8] = { 0xEB80EB80u, 0xD210D292u, 0xAA10AAA6u, 0x91229136u, 0x6ACA6ADEu, 0x515A51F0u, 0x29F0296Eu, 0xB480B480u };
    volatile unsigned *fb = (volatile unsigned *)(0xC0000000u + BARS_AT);
    volatile unsigned short *vi = (volatile unsigned short *)0xCC002000u;
    unsigned line = 1440 / 4;                   /* bars are counted in bytes, so the width of the mode does not matter */
    if (step == 1) {                            /* what the loader left in the cache must not land on the picture later */
        for (unsigned a = 0x80000000u + BARS_AT; a < 0x80000000u + BARS_AT + 576 * 1440; a += 32) __asm__ volatile("dcbf 0,%0" ::"r"(a));
        __asm__ volatile("sync");
    }
    if (step == 1) for (unsigned i = 0; i < 576 * line; i++) fb[i] = 0x10801080u;
    for (unsigned i = (step * 24 - 8) * line; i < (step * 24 + 8) * line; i++) fb[i] = colour[(step - 1) & 7];
    vi[0x1C / 2] = BARS_AT >> 16; vi[0x1E / 2] = BARS_AT & 0xFFFF;      /* top and bottom field: the same picture */
    vi[0x24 / 2] = BARS_AT >> 16; vi[0x26 / 2] = BARS_AT & 0xFFFF;
#ifdef STOP_AT
    if (step == STOP_AT) for (;;) ;
#endif
}
/* step 3 or 4, called by early.S. Without the unpacker (plain DOL) nobody has made the first two bars and the empty picture yet */
static inline void bars_program(unsigned step)
{
    volatile unsigned *fb = (volatile unsigned *)(0xC0000000u + BARS_AT);
    if (fb[16 * 360] != 0xEB80EB80u || fb[40 * 360] != 0xD210D292u) { bars(1); bars(2); }
    bars(step);
}
#endif
