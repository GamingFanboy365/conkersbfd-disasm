/* Hardware test: runs without any game data. Every test has a time limit and may crash without stopping the rest.
 * Shows one screen of results for a photo and writes them, with details, to one new file on the SD card. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <ogc/lwp_watchdog.h>
#include <sdcard/card_cmn.h>
#include <sdcard/card_io.h>
#include <tuxedo/thread.h>
#include "gc.h"
#include "bars.h"
#include "../include/port.h"

#ifndef BUILD_ID
#define BUILD_ID "local"
#endif
#define NAME_WIDTH 9
extern u32 __SYS_GetRTC(u32 *t);

static char logtext[24000];
static int loglen;
static int current_row;
static volatile int failures, passes;
static volatile u32 retraces;
static void retrace_cb(u32 n) { (void)n; retraces++; }
static u8 *work;                 /* 256 KB, 32-byte aligned */
static u32 leftover[4], arena_lo, arena_hi;

static void note(const char *fmt, ...)      /* log only */
{
    char s[160];
    va_list a;
    va_start(a, fmt);
    vsnprintf(s, sizeof s, fmt, a);
    va_end(a);
    int n = snprintf(logtext + loglen, sizeof logtext - loglen, "%s\r\n", s);
    if (loglen + n < (int)sizeof logtext) loglen += n;
    SYS_Report("%s\n", s);
}

static void show(int line, int colour, const char *fmt, ...)
{
    char s[96];
    va_list a;
    va_start(a, fmt);
    vsnprintf(s, sizeof s, fmt, a);
    va_end(a);
    scr_printf(NAME_WIDTH, current_row + line, colour, "%-37.37s", s);
    note("  %s", s);
}
static void verdict(int good) { if (good) passes++; else failures++; }

static u32 us_since(u64 t) { u32 v = ticks_to_microsecs(gettime() - t); return v ? v : 1; }
static u32 per_second(u32 n, u32 us) { return (u64)n * 1000000 / us; }

/* --- one test in its own thread --- */
static lwp_t test_thread = LWP_THREAD_NULL;
static volatile int test_done, test_exception, trap_expected, trap_count;
static volatile u32 trap_pc, trap_address;
static void (*volatile test_function)(void);

static void test_abort(void) { test_done = 1; KThreadExit(0); }

static int filter(unsigned id, PPCContext *c)
{
    u32 dar;
    __asm__("mfdar %0" : "=r"(dar));
    trap_pc = c->pc;
    trap_address = dar;
    if (trap_expected) { trap_count++; c->pc += 4; return 1; }
    if (test_thread != LWP_THREAD_NULL && LWP_GetSelf() == test_thread && c->msr & 0x8000) {
        test_exception = id;
        c->pc = (u32)test_abort;
        return 1;
    }
    return 0;
}

static void *test_entry(void *arg)
{
    (void)arg;
    test_function();
    test_done = 1;
    return 0;
}

static void run(const char *name, int rows, int seconds, void (*f)(void))
{
    static u8 *stack;
    note("%s", name);
    scr_text(0, current_row, C_YELLOW, name);
    scr_text(NAME_WIDTH, current_row, C_YELLOW, "running...");
    VIDEO_WaitVSync(); VIDEO_WaitVSync();
    test_done = test_exception = trap_expected = 0;
    test_function = f;
    stack = memalign(32, 0x8000);
    if (!stack || LWP_CreateThread(&test_thread, test_entry, 0, stack, 0x8000, 60) < 0) {
        show(0, C_RED, "no memory");
        current_row += rows;
        return;
    }
    int limit = seconds * 60;
    while (!test_done && limit-- > 0) VIDEO_WaitVSync();
    if (test_done) {
        void *r;
        LWP_JoinThread(test_thread, &r);
        free(stack);
        if (test_exception) {
            show(0, C_RED, "CRASH: %s %08X", exception_names[test_exception], trap_pc);
            note("  address %08X", trap_address);
            verdict(0);
        }
    } else {
        LWP_SuspendThread(test_thread);      /* its stack stays allocated */
        show(0, C_RED, "TIMEOUT after %d s", seconds);
        verdict(0);
    }
    test_thread = LWP_THREAD_NULL;
    trap_expected = 0;
    scr_text(0, current_row, C_CYAN, name);
    current_row += rows;
}

/* --- tests --- */
#define SPR(n) ({ u32 v_; __asm__("mfspr %0,%1" : "=r"(v_) : "i"(n)); v_; })

static void t_console(void)
{
    u32 a = 0, b = 0;
    __SYS_GetRTC(&a);
    b = a;
    for (int i = 0; b == a && i < 3000; i++) { usleep(500); __SYS_GetRTC(&b); }
    a = b;
    u64 t = gettime();
    u32 f0 = retraces;
    for (int i = 0; b < a + 2 && i < 6000; i++) { usleep(500); __SYS_GetRTC(&b); }
    u32 tb = (u32)((gettime() - t) / 2000);      /* 2 seconds of the clock chip, in kHz */
    u32 us = us_since(t), frames = retraces - f0;
    GXRModeObj *m = scr_video_mode(0);
    static const char *const std[] = { "NTSC", "PAL", "MPAL", "debug", "debugPAL", "PAL60" };
    u32 tv = VIDEO_GetCurrentTvMode();
    show(0, C_WHITE, "%s %dx%d %s cable:%s", tv < 6 ? std[tv] : "?", m->fbWidth, m->xfbHeight, m->viTVMode & 3 ? "prog" : "interl",
         VIDEO_HaveComponentCable() ? "component" : "AV");
    show(1, tb > 39000 && tb < 42000 ? C_GREEN : C_YELLOW, "timer %u kHz, %u.%u pictures/s", tb, frames * 1000 / (us / 1000), frames * 10000 / (us / 1000) % 10);
    note("  console type %08X, PVR %08X, HID0 %08X, L2CR %08X, bus %u, CPU %u", *(vu32 *)0x8000002C, SPR(287), SPR(1008), SPR(1017),
         *(vu32 *)0x800000F8, *(vu32 *)0x800000FC);
    note("  SRAM: progressive %u, PAL60 %u, language %u, sound %u", SYS_GetProgressiveScan(), SYS_GetEuRGB60(), SYS_GetLanguage(), SYS_GetSoundMode());
    verdict(1);
}

static void t_memory(void)
{
    u32 bad = 0, first = 0, hi = arena_hi > 0x81700000 ? 0x81700000 : arena_hi;
    show(1, C_WHITE, "left L %08X%08X H %08X%02X", leftover[0], leftover[1], leftover[2], leftover[3] >> 24);
    note("  (memory not empty at the start, first bit on the left; L: 64 KB per bit from 0x80000000,");
    note("  H: 512 KB per bit from 0x80400000, without this program itself)");
    note("  our memory %08X-%08X, return stub %08X %08X %08X", arena_lo, arena_hi, *(vu32 *)0x80001800, *(vu32 *)0x80001804, *(vu32 *)0x80001808);
    for (int pass = 0; pass < 2; pass++)
        for (int r = 0; r < 2; r++) {
            u32 a = r ? arena_lo : 0x80003100, e = r ? hi : 0x80400000, k = pass ? 0xFFFFFFFF : 0;
            for (u32 p = a; p < e; p += 4) *(vu32 *)p = (p * 0x9E3779B1u) ^ k;
            DCFlushRange((void *)a, e - a);
            for (u32 p = a; p < e; p += 4)
                if (*(vu32 *)p != ((p * 0x9E3779B1u) ^ k) && !bad++) first = p;
        }
    if (bad) show(0, C_RED, "%u bad words, first %08X", bad, first);
    else show(0, C_GREEN, "ok: 4 MB low, %u KB high", (hi - arena_lo) >> 10);
    verdict(!bad);
}

static void t_mapping(void)
{
    static u32 page[0x1000] __attribute__((aligned(4096)));
    u32 bad = 0;
    for (u32 i = 0; i < 0x1000; i++) page[i] = i * 77;
    plat_map(0x150A0000, page, 0x4000);
    for (u32 i = 0; i < 0x1000; i++) if (((vu32 *)0x150A0000)[i] != i * 77) bad++;
    *(vu32 *)0x150A2468 = 0x12345678;
    if (*(vu32 *)((u8 *)page + 0x2468) != 0x12345678) bad += 0x10000;
    *(vu32 *)0x80100000 = 0xCAFE0001;
    if (*(vu32 *)0xA0100000 != 0xCAFE0001) bad += 0x100000;
    *(vu32 *)0xA0100000 = 0xCAFE0002;
    if (*(vu32 *)0x80100000 != 0xCAFE0002) bad += 0x100000;
    show(0, bad ? C_RED : C_GREEN, bad ? "wrong data %X" : "ok: A0000000 and page table", bad);
    verdict(!bad);
}

static void t_cache(void)
{
    vu32 *c = (vu32 *)work, *u = (vu32 *)MEM_K0_TO_K1(work);
    DCFlushRange(work, 64);
    for (int i = 0; i < 8; i++) u[i] = 1;
    DCInvalidateRange(work, 32);
    (void)c[0];
    c[0] = 2;
    int behind = u[0] == 1;                 /* a real cache keeps the new value back */
    DCFlushRange(work, 32);
    int flush = u[0] == 2;
    (void)c[0];
    u[0] = 3;
    int stale = c[0] == 2;
    DCInvalidateRange(work, 32);
    int inval = c[0] == 3;
    /* does a byte written without the cache destroy its neighbours? */
    u[0] = 0x11223344;
    ((vu8 *)u)[1] = 0xAA;
    u32 byte = u[0];
    note("  uncached byte write into 11223344 gives %08X, should be 11AA3344", byte);
    show(0, flush && inval ? C_GREEN : C_RED, "flush %s, inval %s, %s", flush ? "ok" : "BAD", inval ? "ok" : "BAD",
         behind && stale ? "real cache" : "emulated");
    verdict(flush && inval);
}

/* average time of one load in a chain of pointers through size bytes (a power of two), in 1/10 ns */
static u32 load_time(u32 size)
{
    void **base = (void **)0x80100000, **p;
    u32 n = size / 32, j = 0;
    for (u32 i = 0; i < n; i++) { u32 k = (j * 1664525u + 1013904223u) & (n - 1); base[j * 8] = &base[k * 8]; j = k; }
    p = base;
    for (u32 i = 0; i < n; i++) p = *p;
    u64 t = gettime();
    for (u32 i = 0; i < 100000; i++) p = *(void **volatile)p;
    u32 us = us_since(t);
    if (p == (void **)1) note("?");
    return us / 10;
}

static void t_cpu(void)
{
    u32 l1 = load_time(0x4000), l2 = load_time(0x20000), ram = load_time(0x200000), us, x = 1, s = 0;
    u64 t = gettime();
    __asm__ volatile("mtctr %1; 1: addi %0,%0,1; addi %0,%0,3; xori %0,%0,5; addi %0,%0,7; bdnz 1b" : "+b"(x) : "r"(10000000) : "ctr");
    us = us_since(t);
    show(0, C_WHITE, "load ns: L1 %u.%u L2 %u.%u RAM %u.%u", l1 / 10, l1 % 10, l2 / 10, l2 % 10, ram / 10, ram % 10);
    t = gettime();
    memcpy((void *)0x80200000, (void *)0x80100000, 0x100000);
    u32 copy = us_since(t);
    DCFlushRange((void *)0x80100000, 0x100000);
    t = gettime();
    for (vu32 *p = (vu32 *)0x80100000; p < (vu32 *)0x80200000; p += 8) s += p[0] + p[4];
    u32 rd = us_since(t);
    show(1, C_WHITE, "%u MHz, copy %u read %u MB/s", 40000000 / us, 0x100000 / copy, 0x100000 / rd);
    note("  sums %u %u", x, s);
    verdict(1);
}

static void t_align(void)
{
    u32 bad = 0;
    int lfs, lfd4, lfd1;
    u8 *b = work;
    for (int i = 0; i < 256; i++) b[i] = i;
    for (int i = 0; i < 128; i++) {
        u32 v = *(vu32 *)(b + i), w = (u32)i << 24 | ((i + 1) & 255) << 16 | ((i + 2) & 255) << 8 | ((i + 3) & 255);
        if (v != w) bad++;
        if (*(vu16 *)(b + i) != (w >> 16)) bad++;
    }
    *(vu32 *)(b + 301) = 0x01020304;
    if (b[301] != 1 || b[304] != 4) bad++;
    *(float *)(b + 0x100) = 1.5f; *(double *)(b + 0x108) = 2.5;
    trap_expected = 1;
    trap_count = 0; __asm__ volatile("lfs 0,1(%0); sync; isync" ::"b"(b + 0x100) : "fr0"); lfs = trap_count;
    trap_count = 0; __asm__ volatile("lfd 0,4(%0); sync; isync" ::"b"(b + 0x100) : "fr0"); lfd4 = trap_count;
    trap_count = 0; __asm__ volatile("lfd 0,1(%0); sync; isync" ::"b"(b + 0x100) : "fr0"); lfd1 = trap_count;
    trap_count = 0; { u32 v; __asm__ volatile("lwz %0,0(%1); sync; isync" : "=r"(v) : "b"(0x40000000)); }
    int badaddr = trap_count;
    trap_expected = 0;
    show(0, bad ? C_RED : C_GREEN, "int %s; traps lfs+1:%d lfd+4:%d +1:%d", bad ? "BAD" : "ok", lfs, lfd4, lfd1);
    note("  read of address 0x40000000: %s", badaddr ? "caught" : "not caught");
    verdict(!bad);
}

static u32 bits(float f) { union { float f; u32 u; } v = { .f = f }; return v.u; }
static float from_bits(u32 u) { union { u32 u; float f; } v = { .u = u }; return v.f; }
static u32 to_int(double d)
{
    union { double d; u32 u[2]; } r;
    __asm__ volatile("fctiwz %0,%1" : "=d"(r.d) : "d"(d));
    return r.u[1];
}

static void t_fpu(void)
{
    volatile float tiny = from_bits(0x00800000), half = 0.5f, one = 1, three = 3;
    volatile double big = 3e9, nan = (double)from_bits(0x7FC00000);
    double fpscr;
    float a, b;
    u32 d[2], old[2];
    __asm__ volatile("mffs %0" : "=d"(fpscr));
    memcpy(old, &fpscr, 8);
    __asm__ volatile("mtfsb1 29");
    d[0] = bits(tiny * half);
    __asm__ volatile("mtfsb0 29");
    d[1] = bits(tiny * half);
    __asm__ volatile("mtfsf 255,%0" ::"d"(fpscr));
    u32 p = to_int(big), n = to_int(-big), q = to_int(nan);
    __asm__ volatile("fres %0,%1" : "=f"(a) : "f"(three));
    __asm__ volatile("frsqrte %0,%1" : "=f"(b) : "f"(three));
    int same = p == 0x7FFFFFFF && n == 0x80000000 && q == 0x80000000 && d[0] == 0 && d[1] == 0x00400000;
    show(0, same ? C_GREEN : C_YELLOW, "%s %X/%X %X %X", same ? "ok" : "differs", d[0], d[1], p, n);
    note("  not a number to integer: %08X", q);
    note("  FPSCR at start %08X, 1/3 %08X, fres(3) %08X, frsqrte(3) %08X, sqrtf(2) %08X", old[1], bits(one / three), bits(a), bits(b), bits(sqrtf(2 * one)));
    verdict(1);
}

static void aram(int dir, void *mem, u32 at, u32 n)
{
    AR_StartDMA(dir, (u32)MEM_VIRTUAL_TO_PHYSICAL(mem), at, n);
    while (AR_GetDMAStatus()) ;
}

static void t_aram(void)
{
    u32 bad = 0, n = 0x20000, *w = (u32 *)work, us[3];
    AR_Init(0, 0);
    u32 size = AR_GetSize();
    for (u32 at = size - n; at >= 0x10000 && at < size; at -= 0x300000) {
        for (u32 i = 0; i < n / 4; i++) w[i] = (at + i) * 0x9E3779B1u;
        DCFlushRange(work, n);
        aram(AR_MRAMTOARAM, work, at, n);
        memset(work, 0x55, n);
        DCFlushRange(work, n);
        DCInvalidateRange(work, n);
        aram(AR_ARAMTOMRAM, work, at, n);
        DCInvalidateRange(work, n);
        for (u32 i = 0; i < n / 4; i++) if (w[i] != (at + i) * 0x9E3779B1u) bad++;
    }
    u64 t = gettime();
    for (int i = 0; i < 16; i++) aram(AR_MRAMTOARAM, work, 0x10000, n);
    us[0] = us_since(t);
    t = gettime();
    for (int i = 0; i < 16; i++) aram(AR_ARAMTOMRAM, work, 0x10000, n);
    us[1] = us_since(t);
    t = gettime();
    for (int i = 0; i < 100; i++) aram(AR_ARAMTOMRAM, work, 0x10000 + i * 0x4000, 2048);
    us[2] = us_since(t);
    show(0, bad || size != 0x1000000 ? C_RED : C_GREEN, "%s %u MB w%u r%u MB/s 2K:%u us", bad ? "BAD" : "ok", size >> 20, 16 * n / us[0],
         16 * n / us[1], us[2] / 100);
    verdict(!bad && size == 0x1000000);
}

/* --- SD --- */
static int sd_present[3];
static u32 random_state;
static u32 rnd(void) { random_state = random_state * 1103515245u + 12345u; return random_state >> 8; }

static void sd_speed(int place, int clock, int flags, const char *name, u32 base, u32 *sums)
{
    static const u16 sizes[3] = { 1, 8, 64 };
    u32 worst[3], avg[3], bad = 0, kbs, sum = 0, us = 0;
    u64 t;
    for (int i = 0; i < 16 && !bad; i++) {
        t = gettime();
        if (sd_read(place, clock, base + i * 128, 128, work, flags)) bad = 1;
        us += us_since(t);
        for (u32 k = 0; k < 0x4000; k++) sum = sum * 31 + ((u32 *)work)[k];
    }
    kbs = per_second(1024, us);
    if (!bad) {
        if (!sums[1]) sums[0] = sum, sums[1] = 1;
        else if (sums[0] != sum) bad = 2;
    }
    random_state = 0xACE1;
    for (int s = 0; s < 3 && !bad; s++) {
        worst[s] = avg[s] = 0;
        for (int i = 0; i < 40; i++) {
            u32 at = base + rnd() % 131072;                  /* 64 MB, the size of the ROM */
            t = gettime();
            if (sd_read(place, clock, at, sizes[s], work, flags)) { bad = 1; break; }
            us = us_since(t);
            avg[s] += us;
            if (us > worst[s]) worst[s] = us;
        }
        avg[s] /= 40;
    }
    if (bad) {
        show(0, C_YELLOW, "%s: %s %X", name, bad == 2 ? "wrong data" : "read error", sd_error);
        return;
    }
    show(0, C_GREEN, "%s %4u KB/s 4K %u.%u ms max %u", name, kbs, avg[1] / 1000, avg[1] / 100 % 10, worst[1] / 1000);
    note("  512 B %u us (worst %u), 4 KB %u (%u), 32 KB %u (%u)", avg[0], worst[0], avg[1], worst[1], avg[2], worst[2]);
    note("  bus time in the last 32 KB read: %u us with the CPU %s", sd_bus_us, flags & SD_DMA ? "free" : "busy");
}

static const u8 sd_order[3] = { 1, 2, 0 };
static int sd_next;
/* DMA reads gave wrong data on the console with test 4. Which ways work, and what do the wrong bytes look like? */
static void sd_ways(int place, u32 base)
{
    static const char *const name[SD_TRIES] = { "multi", "single", "zero", "pieces", "crc" };
    u8 *good = work, *b = work + 0x1000;
    char ok[2][SD_TRIES + 1] = { "", "" };
    u32 at = base;
    for (int i = 0; i < 64; i++, at += 37) {            /* a block whose bytes differ */
        u32 kinds = 0;
        if (sd_read(place, EXI_SPEED16MHZ, at, 1, good, 0)) { show(0, C_YELLOW, "DMA: no block to test with"); return; }
        for (int k = 1; k < 512; k++) kinds += good[k] != good[k - 1];
        if (kinds > 400) break;
    }
    for (int c = 0; c < 2; c++) for (int w = 0; w < SD_TRIES; w++) {
        int right = 0, wrong = 0, first = -1, e = 0;
        for (int i = 0; i < 20; i++) {
            memset(b, 0xA5, 512);
            DCFlushRange(b, 512);
            e = sd_dma_try(place, c ? EXI_SPEED32MHZ : EXI_SPEED16MHZ, at, b, w);
            if (e == 0) { right++; continue; }
            if (first < 0) {
                for (int k = 0; k < 512; k++) if (b[k] != good[k]) { if (first < 0) first = k; wrong++; }
                int f = first < 0 ? 0 : first & ~15;
                note("  DMA %s %d MHz: error %d, first wrong byte %d, %d wrong", name[w], c ? 32 : 16, e, first, wrong);
                note("   read %08X %08X %08X %08X", *(u32 *)(b + f), *(u32 *)(b + f + 4), *(u32 *)(b + f + 8), *(u32 *)(b + f + 12));
                note("   good %08X %08X %08X %08X", *(u32 *)(good + f), *(u32 *)(good + f + 4), *(u32 *)(good + f + 8), *(u32 *)(good + f + 12));
                if (first < 0) first = 512;
            }
            sd_start(place);
        }
        note("  DMA %s %d MHz: %d of 20 right", name[w], c ? 32 : 16, right);
        ok[c][w] = right == 20 ? '+' : right ? '~' : '-';
    }
    show(0, C_GREY, "DMA (for information) %s %s", ok[0], ok[1]);
}

static void t_sd(void)
{
    int place = sd_order[sd_next], kind, r0 = current_row, bad = 0;
    u32 id = 0, sums[2] = { 0, 0 }, base;
    kind = place < 2 ? slot_id(place, &id) : 2;
    if (kind == 1) { show(0, C_WHITE, "memory card (%u blocks), left alone", ((id & 0xFC) << 4) - 5); return; }
    int found = sd_present[0] | sd_present[1] | sd_present[2];
    if (kind == 3) { show(0, C_GREY, "unknown device %08X, not used", id); return; }
    if (kind == 0 || sd_start(place)) {
        show(0, C_GREY, found ? "empty, not needed" : place == 2 ? "nothing in Serial Port 2 (optional)" : place ? "no SD card found here" : "empty");
        return;
    }
    sd_present[place] = 1;
    const u8 *csd = g_CSD[place], *cid = g_CID[place];
    u32 mb = csd[0] >> 6 ? (u32)((csd[7] & 0x3F) << 16 | csd[8] << 8 | csd[9]) / 2 + 1
        : (u32)(((csd[6] & 3) << 10 | csd[7] << 2 | csd[8] >> 6) + 1) << (((csd[9] & 3) << 1 | csd[10] >> 7) + 2 + (csd[5] & 15)) >> 20;
    int bytes = sdgecko_getAddressingType(place) == CARD_IO_BYTE_ADDRESSING;
    base = mb > 256 ? 64 * 2048 : 0;
    u64 t = gettime();
    for (int i = 0; i < 8 && !bad; i++) bad = sdgecko_readSectors(place, base + i * 128, 128, work) != 0;
    u32 kbs = per_second(512, us_since(t));
    show(0, bad ? C_YELLOW : C_WHITE, "SD %u MB %s, libogc %u KB/s%s", mb, bytes ? "byte" : "HC", kbs, bad ? " ERR" : "");
    note("  id %08X, name %.5s, clock step %u, CSD speed %02X", id, cid + 3, sdgecko_getSpeed(place), csd[3]);
    current_row = r0 + 1; sd_speed(place, EXI_SPEED16MHZ, 0, "16M cpu", base, sums);
    current_row = r0 + 2; sd_speed(place, EXI_SPEED32MHZ, 0, "32M cpu", base, sums);
    current_row = r0 + 3; sd_ways(place, base);
    current_row = r0;
    verdict(sums[1]);
}

/* --- disc --- */
static void t_disc(void)
{
    u8 *b = work;
    int e, ours = memcmp((void *)0x80000000, "CBFEHB", 6) == 0;     /* started from our own disc image */
    u32 seq, w = 0, a = 0, at = 0x100000, bad = 0;
    if (di_inquiry(b)) note("  no answer to inquiry");
    else note("  drive date %08X, %08X %08X", ((u32 *)b)[1], ((u32 *)b)[0], ((u32 *)b)[2]);
    e = di_open(ours ? 20000 : 5000);
    if (e) { show(0, C_GREY, e == 0x023A00 ? "no disc: fine, not tested" : "no readable disc (%06X), skipped", e); return; }
    if (di_read(b, 32, 0, 5000)) { show(0, C_GREY, "disc not readable, skipped"); return; }
    if (memcmp(b, "CBFEHB", 6)) { show(0, C_GREY, "another disc is in: fine, not tested"); di_stop(); return; }
    u64 t = gettime();
    for (int i = 0; i < 16; i++) if (di_read(b, 0x20000, at + i * 0x20000, 5000)) bad++;
    seq = us_since(t);
    random_state = 77;
    for (int i = 0; i < 24; i++) {
        u32 p = at + rnd() % 14000 * 2048;
        t = gettime();
        memset(b, 0, 2048);
        DCFlushRange(b, 2048);
        if (di_read(b, 2048, p, 5000)) bad++;
        else if (((u32 *)b)[0] != p || ((u32 *)b)[1] != ~p) bad += 0x100;
        u32 us = us_since(t);
        a += us; if (us > w) w = us;
    }
    show(0, bad ? C_RED : C_GREEN, "%s %u KB/s, 2K %u ms max %u", bad ? "errors" : "ok", per_second(2048, seq), a / 24000, w / 1000);
    if (bad) note("  bad: %X", bad);
    verdict(!bad);
}

/* --- graphics --- */
static void quad(int x0, int y0, int x1, int y1, u32 rgba)
{
    GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
    GX_Position2s16(x0, y0); GX_Color1u32(rgba);
    GX_Position2s16(x1, y0); GX_Color1u32(rgba);
    GX_Position2s16(x1, y1); GX_Color1u32(rgba);
    GX_Position2s16(x0, y1); GX_Color1u32(rgba);
    GX_End();
}
static volatile int drawn;
static void drawn_cb(void) { drawn = 1; }
static int finish(void)
{
    u64 t = gettime();
    drawn = 0;
    GX_SetDrawDone();
    GX_Flush();
    while (!drawn) if (us_since(t) > 1000000) return -1;
    return 0;
}

static void t_gx(void)
{
    static u8 fifo[0x20000] __attribute__((aligned(32)));
    Mtx44 proj;
    Mtx id;
    u16 *tex = (u16 *)(work + 0x1000);
    u32 us[3];
    GX_Init(fifo, sizeof fifo);
    GX_SetDrawDoneCallback(drawn_cb);
    GX_SetViewport(0, 0, 640, 480, 0, 1);
    GX_SetScissor(0, 0, 640, 480);
    GX_SetPixelFmt(GX_PF_RGB8_Z24, GX_ZC_LINEAR);
    guOrtho(proj, 0, 480, 0, 640, 0, 1);
    GX_LoadProjectionMtx(proj, GX_ORTHOGRAPHIC);
    guMtxIdentity(id);
    GX_LoadPosMtxImm(id, GX_PNMTX0);
    GX_SetCurrentMtx(GX_PNMTX0);
    GX_SetCullMode(GX_CULL_NONE);
    GX_ClearVtxDesc();
    GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT);
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XY, GX_S16, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
    GX_SetNumChans(1);
    GX_SetNumTexGens(0);
    GX_SetNumTevStages(1);
    GX_SetTevOp(GX_TEVSTAGE0, GX_PASSCLR);
    GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORDNULL, GX_TEXMAP_NULL, GX_COLOR0A0);
    GX_SetChanCtrl(GX_COLOR0A0, GX_DISABLE, GX_SRC_REG, GX_SRC_VTX, GX_LIGHTNULL, GX_DF_NONE, GX_AF_NONE);
    GX_SetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
    GX_SetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_CLEAR);
    GX_SetColorUpdate(GX_TRUE);
    quad(0, 0, 640, 480, 0x000000FF);
    quad(0, 0, 32, 32, 0xFF0000FF);
    quad(32, 0, 64, 32, 0x00FF00FF);
    quad(0, 32, 32, 64, 0x0000FFFF);
    memset(tex, 0x55, 64 * 64 * 2);
    DCFlushRange(tex, 64 * 64 * 2);
    GX_SetTexCopySrc(0, 0, 64, 64);
    GX_SetTexCopyDst(64, 64, GX_TF_RGB565, GX_FALSE);
    GX_CopyTex(tex, GX_FALSE);
    GX_PixModeSync();
    if (finish()) { show(0, C_RED, "no draw-done signal"); verdict(0); return; }
    DCInvalidateRange(tex, 64 * 64 * 2);
    /* 4x4 pixel tiles, 16 in a row: the first pixel of tile (x, y) */
    u16 a = tex[0], b = tex[8 * 16], c = tex[8 * 16 * 16], d = tex[(8 * 16 + 8) * 16];
    int ok = a == 0xF800 && b == 0x07E0 && c == 0x001F && d == 0, hang = 0;
    u64 t = gettime();
    hang |= finish();
    us[0] = us_since(t);
    t = gettime();
    for (int i = 0; i < 200; i++) quad(0, 0, 640, 480, 0x102030FF);
    hang |= finish();
    us[1] = us_since(t);
    t = gettime();
    for (int i = 0; i < 20000; i++) quad(i % 600, 10, i % 600 + 4, 14, 0x405060FF);
    hang |= finish();
    us[2] = us_since(t);
    show(0, ok && !hang ? C_GREEN : C_RED, "copy %s, %u Mpix/s, %u Ktri/s", hang ? "ok, HANG later" : ok ? "ok" : "BAD", 200 * 640 * 480 / us[1],
         40000 * 1000 / us[2]);
    note("  copied pixels %04X %04X %04X %04X, draw-done %u us", a, b, c, d, us[0]);
    verdict(ok && !hang);
}

/* --- sound --- */
static volatile u32 ai_blocks;
static volatile u64 ai_first, ai_last;
static void ai_cb(void) { u64 t = gettime(); if (!ai_blocks++) ai_first = t; ai_last = t; }

static void t_audio(void)
{
    s16 *b = (s16 *)(work + 0x8000);
    u32 hz[2];
    int ok = 1;
    AUDIO_Init(0);
    for (int m = 0; m < 2; m++) {
        u32 rate = m ? 48000 : 32000;
        for (int i = 0; i < 2048; i++) b[2 * i] = b[2 * i + 1] = i / (m ? 32 : 32) & 1 ? 900 : -900;
        DCFlushRange(b, 8192);
        ai_blocks = 0;
        AUDIO_StopDMA();
        AUDIO_SetDSPSampleRate(m ? AI_SAMPLERATE_48KHZ : AI_SAMPLERATE_32KHZ);
        AUDIO_RegisterDMACallback(ai_cb);
        AUDIO_InitDMA((u32)b, 8192);
        AUDIO_StartDMA();
        usleep(700000);
        AUDIO_StopDMA();
        u32 us = ticks_to_microsecs(ai_last - ai_first);
        hz[m] = ai_blocks > 1 && us ? (u64)(ai_blocks - 1) * 2048 * 1000000 / us : 0;
        if (hz[m] < rate * 98 / 100 || hz[m] > rate * 102 / 100) ok = 0;
    }
    AUDIO_RegisterDMACallback(0);
    show(0, ok ? C_GREEN : C_RED, "%u and %u Hz (two short tones)", hz[0], hz[1]);
    verdict(ok);
}

static void t_save(void)
{
    const char *parts[1] = { logtext };
    char where[48];
    if (!sd_present[0] && !sd_present[1] && !sd_present[2]) show(0, C_GREY, "not saved: no SD card");
    else if (sd_save_text("HWTEST", parts, 1, where, sizeof where)) show(0, C_YELLOW, "could not be saved on the SD card");
    else show(0, C_WHITE, "%s", where);
}

static void leave(void)
{
    VIDEO_SetBlack(TRUE);
    VIDEO_Flush();
    VIDEO_WaitVSync();
    exit(0);        /* libogc: a loader's return stub at 0x80001800 if it is valid, else reset */
}

#ifdef TEST_FAULTS          /* checks the test program itself */
static void f_crash(void) { *(vu32 *)0x40000000 = 1; }
static void f_hang(void) { for (;;) ; }
static void f_stuck(void) { usleep(100000000); }
#endif

/* the port's own sound output: 1 s of a low tone on the left, 1 s of a higher one on the right, then both */
extern void audio_hwtest(void);
static void t_tones(void)
{
    u64 t = gettime();
    audio_hwtest();
    u32 ms = ticks_to_millisecs(gettime() - t);
    show(0, ms > 2700 && ms < 3800 ? C_GREEN : C_RED, "%u ms (about 3200): left low, right high, both", (unsigned)ms);
    verdict(ms > 2700 && ms < 3800);
}

/* called by libogc at the start of SYS_Init, before it touches any hardware */
void __SYS_PreInit(void)
{
    bars(5);
}
extern s32 early_l2;                        /* early.S: looks left in the wait for the L2 cache; 0 = it never ended, -1 = libogc's start */
void early_bar(unsigned step) { bars_program(step); }

int main(int argc, char **argv)
{
    bars(6);
    crash_filter = filter;
    crash_init();
    static u32 xfb[640 * 576 / 2] __attribute__((aligned(32)));
    for (u32 a = 0x80003100; a < 0x80400000; a += 4)         /* before anything else: what the loader left */
        if (*(vu32 *)a) { leftover[a >> 21 & 1] |= 0x80000000u >> (a >> 16 & 31); a |= 0xFFFC; }
    arena_hi = (u32)SYS_GetArena1Hi();
    for (u32 a = ((u32)SYS_GetArena1Lo() + 0x1FFFF) & ~0xFFFFu; a < 0x81800000; a += 4)
        if (*(vu32 *)a) { u32 b = (a - 0x80400000) >> 19; leftover[2 + b / 32] |= 0x80000000u >> (b & 31); a |= 0x7FFFC; }
    bars(7);
    VIDEO_Init();
    bars(8);
    VIDEO_SetPostRetraceCallback(retrace_cb);
    scr_open(xfb, scr_video_mode(0), SCR_BLACK);
    u32 before = retraces;
    for (u64 t = gettime(); gettime() - t < 200 * (u64)TB_TIMER_CLOCK; ) ;
    int no_interrupts = retraces == before;
    if (no_interrupts) {                                    /* libogc shows a picture from its interrupt only */
        bars(9);
        for (;;) ;
    }
    char l2[32];
    if (early_l2 < 0) strcpy(l2, "libogc's start");
    else if (early_l2) snprintf(l2, sizeof l2, "L2 ok, %d looks", (int)(0x100000 - early_l2)); else strcpy(l2, "L2 OFF: no end");
    scr_printf(0, 0, C_YELLOW, "PORT HARDWARE TEST " BUILD_ID "   %s", l2);
    note("PORT HARDWARE TEST " BUILD_ID "   %s", l2);
    note("argc %d, argv %s", argc, argc > 0 && argv && argv[0] ? argv[0] : "none");
    PAD_Init();
    work = memalign(32, 0x40000);
    arena_lo = ((u32)SYS_GetArena1Lo() + 0x100000) & ~31u;    /* above the heap in use */
    scr_text(0, 1, C_GREY, "green: good  grey: for information  red: fault");
    current_row = 2;
#ifdef TEST_FAULTS
    run("crash", 1, 2, f_crash);
    run("hang", 1, 2, f_hang);
    run("stuck", 1, 2, f_stuck);
#endif
    run("console", 2, 12, t_console);
    run("memory", 2, 20, t_memory);
    mmu_init();
    run("mapping", 1, 5, t_mapping);
    run("cache", 1, 5, t_cache);
    run("cpu", 2, 8, t_cpu);
    run("align", 1, 5, t_align);
    run("fpu", 1, 5, t_fpu);
    run("ARAM", 1, 8, t_aram);
    run("graphics", 1, 10, t_gx);
    run("sound", 1, 6, t_audio);
    run("tones", 1, 12, t_tones);
    run("disc", 1, 40, t_disc);
    static const char *const names[3] = { "slot B", "under", "slot A" };
    for (sd_next = 0; sd_next < 3; sd_next++) {
        run(names[sd_next], 1, 90, t_sd);
        if (sd_present[sd_order[sd_next]]) current_row += 3;
        if (current_row > SCR_ROWS - 4) current_row = SCR_ROWS - 4;
    }
    note("%d passed, %d failed", passes, failures);
    current_row = SCR_ROWS - 3;
    run("log", 1, 60, t_save);
    scr_printf(0, SCR_ROWS - 2, failures ? C_RED : C_GREEN, "%d passed, %d failed. Please take a photo.", passes, failures);
    SYS_Report("ALL DONE\n");
    for (;;) {
        char s[64];
        int n = 0;
        u32 there = PAD_ScanPads();
        for (int i = 0; i < 4 && n < 14; i++)
            if (there >> i & 1) n += snprintf(s + n, sizeof s - n, "%d:%04X %+d %+d  ", i + 1, PAD_ButtonsHeld(i), PAD_StickX(i), PAD_StickY(i));
        if (!n) snprintf(s, sizeof s, "none");
        scr_text(0, SCR_ROWS - 1, C_CYAN, "pads");
        scr_printf(5, SCR_ROWS - 1, C_WHITE, "%-28.28s START = exit", s);
        for (int i = 0; i < 4; i++) if (PAD_ButtonsDown(i) & PAD_BUTTON_START) leave();
        if (SYS_ResetButtonDown()) leave();
        VIDEO_WaitVSync();
    }
}
