/* Replays a recorded list of ROM reads through rom_read and checks every byte sum.
 * The list is the disc file trace.bin: big-endian records of time in ms, offset, length, sum of the bytes. */
#include <stdio.h>
#include <string.h>
#include <malloc.h>
#include <ogc/lwp_watchdog.h>
#include "../platform/gc.h"
#include "../include/port.h"

__attribute__((weak)) extern int model_gone;
typedef struct { u32 ms, off, len, sum; } Rec;
static u32 xfb[640 * 576 / 2] __attribute__((aligned(32)));
static u64 back_at;
void rt_wait(volatile int *done)
{
    while (!*done) { if (&model_gone && model_gone && gettime() > back_at) model_gone = 0; usleep(100); }
}

static Rec *load(u32 *n)
{
    static u8 b[2048] __attribute__((aligned(32)));
    if (di_open(9000) || di_read(b, 0x440, 0, 5000)) return 0;
    u32 fst = *(u32 *)(b + 0x424), size = (*(u32 *)(b + 0x428) + 31) & ~31u;
    if (di_read(b, size, fst, 5000)) return 0;
    char *names = (char *)b + 12 * *(u32 *)(b + 8);
    for (u32 i = 1; i < *(u32 *)(b + 8); i++) {
        u32 *f = (u32 *)(b + 12 * i);
        if (strcmp(names + (f[0] & 0xFFFFFF), "trace.bin")) continue;
        u8 *r = memalign(32, f[2] + 32);
        for (u32 o = 0; o < f[2]; o += 0x8000) if (di_read(r + o, 0x8000 < f[2] - o ? 0x8000 : (f[2] - o + 31) & ~31u, f[1] + o, 5000)) return 0;
        *n = f[2] / sizeof(Rec);
        return (Rec *)r;
    }
    return 0;
}

static void progress(u32 done) { scr_printf(0, 2, C_WHITE, "checking %u %%", done / (0x4000000 / 100)); if (!(done & 0x7FFFFF)) SYS_Report("checked %u MB\n", done >> 20); }

int main(void)
{
    char mode[60];
    u32 n = 0, bad = 0, hist[8] = { 0 }, shist[8] = { 0 };
    VIDEO_Init();
    crash_init();
    scr_open(xfb, scr_video_mode(0), SCR_BLACK);
    u8 *big = memalign(32, 0x20000);
    Rec *r = load(&n);
    plat_log("trace %u", n);
    u64 t = gettime();
    int e = src_find();
    src_mode_text(mode, sizeof mode);
    plat_log("find %d in %u ms: %s, %s, verified %d", e, (u32)ticks_to_millisecs(gettime() - t), src_name, mode, e ? 0 : src_verified());
    for (int i = 0; i < 4; i++) if (src_problem[i][0]) plat_log("  %s", src_problem[i]);
    if (e) goto end;
#ifdef SECOND_START      /* as after an earlier start that has checked the ROM */
    src_remember();
    e = src_find();
    plat_log("found again %d, verified %d", e, src_verified());
#endif
    t = gettime();
    extern int mod_on; mod_on = 0;              /* the list has the sums of the plain ROM */
    e = rom_start(progress);
    plat_log("start %d in %u ms", e, (u32)ticks_to_millisecs(gettime() - t));
    if (e) goto end;
    extern int rom_note_read(void *, u32); extern void rom_note_write(const void *, u32);
    static u32 table[7000], again[7000];
    for (int i = 0; i < 7000; i++) table[i] = i * 77;
    plat_log("table there: %d", rom_note_read(again, sizeof again));
#ifdef SECOND_START
    src_save_table((u8 *)table, sizeof table);
    { u32 len; u8 *b = src_table(&len); plat_log("table again: %d", b && len == sizeof table && !memcmp(b + 32, table, len)); }
#endif
    rom_note_write(table, sizeof table);
    t = gettime();
    for (u32 i = 0; i < n; i++) {
        if (&model_gone && !back_at && r[i].ms > 14000) { back_at = gettime() + secs_to_ticks(6); model_gone = 1; }
        while (ticks_to_millisecs(gettime() - t) < r[i].ms) usleep(200);
        u64 a = gettime();
        rom_read(r[i].off, big + (r[i].off & 6), r[i].len);
        u32 us = ticks_to_microsecs(gettime() - a), s = 0, b = 0;
        for (u32 k = 0; k < r[i].len; k++) s = s * 31 + big[(r[i].off & 6) + k];
        if (s != r[i].sum && bad++ < 5) plat_log("BAD at %u: %07X %X", i, r[i].off, r[i].len);
        while (us >= 100 && b < 7) { b++; us >>= 2; }       /* <0.1, 0.4, 1.6, 6.4, 25.6, 102, 410 ms */
        if (r[i].off >= 0x1330478) shist[b]++; else hist[b]++;
        if (i % 4000 == 3999) plat_log("%u: miss %u snd %u max %u us late %u, device %u KB %u ms", i + 1, rom_stats.misses, rom_stats.sound_misses, rom_stats.max_wait_us, rom_stats.late_sound, rom_stats.device_kb, rom_stats.device_us / 1000);
    }
    plat_log("time <0.1 <0.4 <1.6 <6.4 <26 <102 <410 more (ms)");
    plat_log("game  %u %u %u %u %u %u %u %u", hist[0], hist[1], hist[2], hist[3], hist[4], hist[5], hist[6], hist[7]);
    plat_log("sound %u %u %u %u %u %u %u %u", shist[0], shist[1], shist[2], shist[3], shist[4], shist[5], shist[6], shist[7]);
    plat_log("%u bad, waited %u ms, errors %u", bad, rom_stats.wait_us / 1000, rom_stats.errors);
    /* one-page hit cost */
    t = gettime();
    for (int i = 0; i < 1000; i++) rom_read(0x200000 + i * 40, big, 28);
    plat_log("1000 small hits %u us", (u32)ticks_to_microsecs(gettime() - t));
    t = gettime();
    for (int i = 0; i < 100; i++) rom_read(0x200000 + i * 4096, big, 4096);
    plat_log("100 hits of 4 KB %u us", (u32)ticks_to_microsecs(gettime() - t));
end:
    plat_log("ALL DONE");
    for (;;) VIDEO_WaitVSync();
}
