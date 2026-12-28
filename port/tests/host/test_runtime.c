/* Tests of threads, messages, timers and inflate without the game: rc_call runs the C functions below. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "host.h"

#define CHECK(c) do { if (!(c)) { printf("FAILED line %d: %s\n", __LINE__, #c); host_end(1); } } while (0)
#define MEM 0x80100000u
enum { T1 = MEM, T2 = MEM + 0x200, T3 = MEM + 0x400, T4 = MEM + 0x600, T0 = MEM + 0xB00, Q1 = MEM + 0x800, Q2 = MEM + 0x820, Q3 = MEM + 0x840,
       B1 = MEM + 0x900, B2 = MEM + 0x940, B3 = MEM + 0x980, OUT = MEM + 0xA00, TIMER = MEM + 0xA40 };
u32 hle_osJamMesg(u32, u32, u32); u32 hle_osSetTimer(u32, u64, u64, u32, u32); u64 hle_osGetTime(void);
void hle_osSetEventMesg(u32, u32, u32); void hle_osViSetEvent(u32, u32, u32); void hle_osStopThread(u32);
u64 hle___ll_mod(u64, u64); u64 hle___ll_div(u64, u64);

static char log_[4000];
static void say(char c) { size_t n = strlen(log_); if (n < sizeof log_ - 1) log_[n] = c; }
static u32 recv(u32 q) { u32 out = OUT + 4 * rt_current_id(); CHECK(hle_osRecvMesg(q, out, 1) == 0); return W32(out); }

static void inflate_tests(void);

static double keep_float(double x) { say('.'); hle_osSendMesg(Q2, 7, 0); return x * 3; }

static void t2(void)            /* priority 20: higher than main */
{
    for (;;) {
        u32 m = recv(Q1);
        say('a' + m);
        if (m == 25) return;
    }
}
static void t3(void)            /* priority 5: lower */
{
    for (;;) { u32 m = recv(Q2); say('0' + m % 10); if (m == 9) hle_osSendMesg(Q3, 1, 1); }
}
static void t4(void)            /* priority 30, blocks sending to a full queue */
{
    for (u32 i = 0; i < 5; i++) hle_osSendMesg(Q3, 100 + i, 1);
    say('!');
}

static void t1(void)            /* priority 10 */
{
    hle_osCreateMesgQueue(Q1, B1, 4); hle_osCreateMesgQueue(Q2, B2, 4); hle_osCreateMesgQueue(Q3, B3, 2);
    hle_osCreateThread(T2, 4, 2, 0, MEM + 0x10000, 20); hle_osCreateThread(T3, 6, 3, 0, MEM + 0x12000, 5);
    hle_osStartThread(T2); hle_osStartThread(T3);
    /* a message to a higher thread switches at once, to a lower one only when this one waits */
    hle_osSendMesg(Q1, 0, 1); say('A'); hle_osSendMesg(Q2, 1, 1); say('B'); hle_osSendMesg(Q1, 1, 1);
    CHECK(!strcmp(log_, "aABb"));
    for (int i = 2; i < 6; i++) hle_osSendMesg(Q2, i, 0);
    CHECK(hle_osSendMesg(Q2, 5, 0) == (u32)-1);                 /* full: 1 2 3 4 */
    hle_osJamMesg(Q3, 5, 0); hle_osJamMesg(Q3, 6, 0); CHECK(recv(Q3) == 6); CHECK(recv(Q3) == 5);
    CHECK(hle_osRecvMesg(Q3, OUT, 0) == (u32)-1);
    hle_osSendMesg(Q2, 9, 1);                                   /* waits until thread 3 makes room */
    CHECK(recv(Q3) == 1);
    CHECK(!strcmp(log_, "aABb12349"));
    /* values in callee-saved registers survive the switch */
    log_[0] = 0;
    double a = 1.25, b = 2.5; a = keep_float(a); hle_osSetThreadPri(T1, 1); b = keep_float(b); CHECK(a == 3.75 && b == 7.5);
    hle_osSetThreadPri(T1, 10);
    /* full queue */
    hle_osCreateThread(T4, 7, 4, 0, MEM + 0x14000, 30); hle_osStartThread(T4);
    for (u32 i = 0; i < 5; i++) CHECK(recv(Q3) == 100 + i);
    /* timers */
    u64 t = hle_osGetTime();
    hle_osSetTimer(TIMER, 46875 * 5, 46875 * 10, Q3, 77);
    CHECK(recv(Q3) == 77); t = hle_osGetTime() - t; CHECK(t >= 46875 * 5 && t < 46875 * 6);
    t = hle_osGetTime(); CHECK(recv(Q3) == 77); t = hle_osGetTime() - t; CHECK(t >= 46875 * 9 && t <= 46875 * 11);
    hle_osSetTimer(TIMER, 46875 * 2, 0, Q3, 78);
    CHECK(recv(Q3) == 78); CHECK(hle_osRecvMesg(Q3, OUT, 0) == (u32)-1);
    /* vertical blanks */
    hle_osViSetEvent(Q3, 55, 2);
    u32 v = rt_vblanks; for (int i = 0; i < 10; i++) CHECK(recv(Q3) == 55);
    CHECK(rt_vblanks - v >= 18 && rt_vblanks - v <= 20);
    CHECK(hle___ll_mod((u64)-7, 3) == 2); CHECK(hle___ll_div((u64)-7, 2) == (u64)-3);
    /* a slow read lets other threads run */
    static u32 head[2]; log_[0] = 0; hle_osSendMesg(Q2, 3, 0); rom_read(0, head, 8); CHECK(head[0] == 0x80371240);
    inflate_tests();
    hle_osSendMesg(Q1, 25, 1); CHECK(((N64Thread *)N64_PTR(T2))->state == ST_STOPPED);
    rt_check_stacks();
    printf("all runtime tests passed\n");
    host_end(0);
}

static void idle(void)
{
    hle_osCreateThread(T1, 3, 1, 0, MEM + 0x8000, 10);
    hle_osStartThread(T1);
    for (;;) if (!rt_poll()) plat_idle();
}

u32 rc_call(u32 f, u32 sp, u32 a, u32 b, u32 c, u32 d)
{
    (void)sp; (void)a; (void)b; (void)c; (void)d;
    switch (f) { case 1: t1(); break; case 2: t2(); break; case 3: t3(); break; case 4: t4(); break; case 5: idle(); break; }
    return 0;
}

/* INFLATE_LIST: file with lines "<rom offset hex> <size> <crc32 hex>" made by inflate_list.py */
static u32 crc(const u8 *p, u32 n)
{
    static u32 t[256];
    if (!t[1]) for (u32 i = 0; i < 256; i++) { u32 c = i; for (int k = 0; k < 8; k++) c = c >> 1 ^ (c & 1 ? 0xEDB88320 : 0); t[i] = c; }
    u32 c = ~0u;
    while (n--) c = c >> 8 ^ t[(c ^ *p++) & 255];
    return ~c;
}
static void inflate_tests(void)
{
    const char *name = getenv("INFLATE_LIST");
    FILE *f = name ? fopen(name, "r") : NULL;
    unsigned at, size, packed, want, n = 0; u64 total = 0;
    static u8 src[0x120000];
    if (!f) return;
    while (fscanf(f, "%x %u %u %x", &at, &packed, &size, &want) == 4) {
        u32 dst = MEM + 0x20000;
        if (packed > sizeof src || size > 0x200000) continue;
        rom_read(at, src, packed);
        W32((dst + size + 3) & ~3u) = 0x11223344;
        u32 got = hle_inflate_wrapper((u32)(uintptr_t)src, dst, dst + size);
        if (got != size || W32((dst + size + 3) & ~3u) != 0x11223344 || (!getenv("NO_CRC") && crc(N64_PTR(dst), size) != want)) {
            printf("inflate of %x: %u bytes instead of %u or wrong data\n", at, (unsigned)got, size); host_end(1);
        }
        n++; total += size;
    }
    printf("inflated %u blocks, %llu bytes\n", n, (unsigned long long)total);
}

void test_boot(void)
{
    rt_threads_init();
    hle_osCreateThread(T0, 1, 5, 0, MEM + 0x7000, 0);
}
