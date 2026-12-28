/* Disc loader ("apploader") for the port's own disc image.
 * The console's start-up program loads this code to 0x81200000 and calls its entry function, which returns three
 * functions: init, main (says what to read next, returns 0 at the end) and close (returns the program's start address).
 * Loads the DOL and puts the file table at the top of memory. */
typedef unsigned int u32;
typedef void (*Report)(const char *fmt, ...);

#define LOW(a) (*(volatile u32 *)(0x80000000u + (a)))
#define TOP 0x81800000u

typedef struct {
    u32 off[18], addr[18], len[18]; /* 7 text and 11 data sections */
    u32 bss_addr, bss_len, entry, pad[7];
} Dol;

static u32 disc[8] __attribute__((aligned(32)));   /* disc header 0x420-0x43F: DOL, file table and its length */
static Dol dol __attribute__((aligned(32)));
static int step;

/* The drive writes behind the cache: drop old lines before a read and again after it */
static void drop(u32 a, u32 n)
{
    for (u32 p = a & ~31u; p < a + n; p += 32) __asm__ volatile("dcbi 0,%0; sync; icbi 0,%0" ::"r"(p));
    __asm__ volatile("sync; isync");
}
static void flush(const volatile void *a, u32 n)
{
    for (u32 p = (u32)a & ~31u; p < (u32)a + n; p += 32) __asm__ volatile("dcbf 0,%0; sync" ::"r"(p));
}

static void init(Report report) { (void)report; step = 0; }

static int choose(u32 *dst, u32 *len, u32 *off)
{
    if (step == 0) { *dst = (u32)disc; *len = sizeof disc; *off = 0x420; step++; return 1; }
    if (step == 1) { *dst = (u32)&dol; *len = 0x100; *off = disc[0]; step++; return 1; }
    while (step < 2 + 18) {
        int i = step++ - 2;
        if (!dol.len[i]) continue;
        *dst = dol.addr[i]; *len = (dol.len[i] + 31) & ~31u; *off = disc[0] + dol.off[i];
        return 1;
    }
    if (step == 20) {
        u32 a = (TOP - disc[2]) & ~31u;
        LOW(0x34) = a; LOW(0x38) = a; LOW(0x3C) = disc[2]; /* end of the free memory, file table, its length */
        *dst = a; *len = (disc[2] + 31) & ~31u; *off = disc[1]; step++;
        return 1;
    }
    return 0;
}

static int next(u32 *dst, u32 *len, u32 *off)
{
    drop((u32)disc, sizeof disc);
    drop((u32)&dol, sizeof dol);
    if (!choose(dst, len, off)) return 0;
    drop(*dst, *len);
    flush(dst, 4); flush(len, 4); flush(off, 4);
    return 1;
}

static u32 close(void)
{
    for (int i = 0; i < 18; i++) if (dol.len[i]) drop(dol.addr[i], dol.len[i]);
    flush((void *)0x80000000u, 0x100);
    return dol.entry;
}

__attribute__((section(".entry"))) void entry(void **i, void **m, void **c) { *i = init; *m = next; *c = close; }
