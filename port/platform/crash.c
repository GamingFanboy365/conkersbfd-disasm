/* Log, and the screen after a fatal error or an exception: registers, call chain and the last log lines, readable from a
 * photo; also saved to an SD card if there is one. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ogc/lwp_watchdog.h>
#include <tuxedo/thread.h>
#include "gc.h"

int (*crash_filter)(unsigned exception, PPCContext *context);
const char *const exception_names[20] = { "0", "reset", "machine check", "bad address (data)", "bad address (code)", "interrupt",
    "alignment", "illegal instruction", "FPU off", "decrementer", "10", "11", "system call", "trace", "14", "performance", "16", "17",
    "18", "breakpoint" };

/* function names, made after the first link by tools/names.py and added in the second */
typedef struct { u32 address; const char *name; } Name;
extern const Name crash_names[] __attribute__((weak));
extern const u32 crash_name_count __attribute__((weak));
extern int rom_stop(void) __attribute__((weak));       /* not in the hardware test */
extern int meter_report(const char **part, int seconds) __attribute__((weak));
extern const char *meter_parts[] __attribute__((weak));
extern int meter_place(char *s, int n) __attribute__((weak));
extern u8 __bss_end[], __Arena1Hi[];

#define RING 4096
static char ring[RING];
static u32 ring_at;
static char first[1800];           /* the start of the program, which the ring loses in a long session */
static u32 first_at;

void plat_log(const char *fmt, ...)
{
    char s[200];
    va_list a;
    va_start(a, fmt);
    int k = &meter_place ? meter_place(s, sizeof s) : 0, n = k + vsnprintf(s + k, sizeof s - 1 - k, fmt, a);
    va_end(a);
    if (n > (int)sizeof s - 2) n = sizeof s - 2;
    if (n <= 0) return;
    if (s[n - 1] != '\n') { s[n++] = '\n'; s[n] = 0; }
    u32 level = IRQ_Disable();
    for (int i = 0; i < n; i++) {
        if (first_at == ring_at && first_at < sizeof first - 1) first[first_at++] = s[i];
        ring[ring_at++ % RING] = s[i];
    }
    IRQ_Restore(level);
    SYS_Report("%s", s);
}

static char tail_text[RING + 1];
int log_tail(const char **line, int max)
{
    int n = 0;
    u32 from = ring_at > RING ? ring_at - RING : 0, len = ring_at - from;
    for (u32 i = 0; i < len; i++) tail_text[i] = ring[(from + i) % RING];
    tail_text[len] = 0;
    for (u32 i = len; i > 0 && n < max; i--)
        if (tail_text[i - 1] == '\n') {
            tail_text[i - 1] = 0;
            const char *p = tail_text + i - 1;
            while (p > tail_text && p[-1] != '\n') p--;
            line[max - ++n] = p;
        }
    memmove(line, line + max - n, n * sizeof *line);
    return n;
}

/* everything that is left of the log, as 4 pieces of text */
int log_all(const char **part)
{
    u32 from = ring_at > RING ? ring_at - RING : 0, len;
    if (from < first_at) from = first_at;
    len = ring_at - from;
    for (u32 i = 0; i < len; i++) tail_text[i] = ring[(from + i) % RING];
    tail_text[len] = 0;
    part[0] = "\r\nlog:\r\n";
    part[1] = first;
    part[2] = from > first_at ? "\r\n...\r\n" : "";
    part[3] = tail_text;
    return 4;
}

static int in_ram(u32 a, u32 align) { return a >= 0x80003100 && a < 0x81800000 && !(a & (align - 1)); }

static const char *name_of(u32 a, u32 *offset)
{
    u32 lo = 0, hi = &crash_name_count ? crash_name_count : 0;
    while (lo < hi) {
        u32 m = (lo + hi) / 2;
        if (crash_names[m].address <= a) lo = m + 1; else hi = m;
    }
    if (!lo || a - crash_names[lo - 1].address > 0x20000) return 0;
    *offset = a - crash_names[lo - 1].address;
    return crash_names[lo - 1].name;
}

static char report_text[3000];
static int report_len;
static void put(int row, int colour, const char *fmt, ...)
{
    char s[96];
    va_list a;
    va_start(a, fmt);
    vsnprintf(s, sizeof s, fmt, a);
    va_end(a);
    scr_text(0, row, colour, s);
    report_len += snprintf(report_text + report_len, sizeof report_text - report_len, "%s\r\n", s);
    if (report_len > (int)sizeof report_text - 100) report_len = sizeof report_text - 100;
    SYS_Report("%s\n", s);
}

#define HANGS 99
static KThread *game;
static PPCContext saved;
static u32 saved_id, saved_dar, saved_dsisr, stack_at;
static int from_thread;
static char message[160];
static u8 report_stack[0x4000] __attribute__((aligned(32)));

const char build_id[] __attribute__((weak)) = "?";

__attribute__((noreturn)) static void report(void)
{
    static const char *lines[4];
    static const char *few[8];
    const char **parts = &meter_report ? meter_parts : few;
    char where[48] = "";
    int row = 0, n;
    u32 off;
    VIDEO_SetPostRetraceCallback(NULL);
    if (from_thread) {
        LWP_SetThreadPriority(LWP_GetSelf(), 127);
        if (game && game != KThreadGetSelf()) KThreadSuspend(game);     /* else it draws over this picture during the waits below */
    }
    void *xfb = VIDEO_GetCurrentFramebuffer();
    if (!in_ram((u32)xfb, 32)) xfb = (void *)0x80200000;     /* N64 memory is not needed any more */
    GX_AbortFrame();                                        /* the graphics chip must not copy a picture over this one */
    DCFlushRange(MEM_K1_TO_K0(xfb), 640 * 576 * 2);
    scr_open(MEM_K1_TO_K0(xfb), scr_video_mode(0), SCR_BLUE);
    put(row++, C_YELLOW, "THE PORT STOPPED - please take a photo");
    put(row++, C_GREY, "build %s", build_id);
    if (saved_id) {
        put(row++, C_WHITE, "%s  at %08X lr %08X", saved_id == HANGS ? "no new picture" : exception_names[saved_id < 20 ? saved_id : 0], saved.pc, saved.lr);
        put(row++, C_WHITE, "address %08X cause %08X msr %08X", saved_dar, saved_dsisr, saved.msr);
        for (int i = 0; i < 32; i += 4)
            put(row++, C_GREY, "r%-2d %08X %08X %08X %08X", i, saved.gpr[i], saved.gpr[i + 1], saved.gpr[i + 2], saved.gpr[i + 3]);
        put(row++, C_GREY, "ctr %08X cr %08X xer %08X", saved.ctr, saved.cr, saved.xer);
    } else {
        size_t len = strlen(message);
        for (size_t i = 0; i < len && row < 6; i += SCR_COLS) put(row++, C_WHITE, "%.*s", SCR_COLS, message + i);
    }
    /* call chain */
    u32 chain[10], c = 0, sp = stack_at;
    if (saved_id) { chain[c++] = saved.pc; if (!in_ram(sp, 4)) chain[c++] = saved.lr; }
    for (int i = 0; i < 24 && c < 8 && in_ram(sp, 4); i++) {
        u32 next = *(u32 *)sp;
        if (next <= sp || !in_ram(next, 4)) break;
        u32 lr = *(u32 *)(next + 4);
        if (lr >= 0x80400000 && lr < 0x81800000) chain[c++] = lr;
        sp = next;
    }
    for (u32 i = 0; i < c; i++) {
        const char *s = name_of(chain[i] - (i || !saved_id ? 4 : 0), &off);     /* return addresses: the call is before them */
        if (s) put(row++, C_CYAN, "%08X %.28s+%X", chain[i], s, off);
        else if (i + 3 < c) { put(row++, C_CYAN, "%08X %08X %08X %08X", chain[i], chain[i + 1], chain[i + 2], chain[i + 3]); i += 3; }
        else put(row++, C_CYAN, "%08X", chain[i]);
    }
    n = log_tail(lines, 4);
    for (int i = 0; i < n && row < SCR_ROWS - 2; i++) scr_printf(0, row++, C_WHITE, "%.46s", lines[i]);
    if (from_thread) {
        int k = 0;
        scr_text(0, SCR_ROWS - 1, C_YELLOW, "saving to SD...");
        if (&rom_stop && rom_stop()) goto no_save;      /* the ROM loader itself stopped in the middle of a read */
        parts[k++] = report_text;
        parts[k++] = "\r\n";
        k += &meter_report ? meter_report(parts + k, 600) : log_all(parts + k);
        if (sd_save_text("CONKER", parts, k, where, sizeof where) == 0) {
            scr_printf(0, SCR_ROWS - 1, C_YELLOW, "%-45s", where);
            SYS_Report("report saved: %s\n", where);
        } else {
no_save:    scr_printf(0, SCR_ROWS - 1, C_YELLOW, "%-45s", "not saved. RESET button: restart");
            SYS_Report("report not saved\n");
        }
    } else scr_text(0, SCR_ROWS - 1, C_YELLOW, "RESET button: restart");
    scr_wait_frames(60);
    SYS_Report("report done\n");
    while (!SYS_ResetButtonDown()) scr_wait_frames(1);
    SYS_ResetSystem(SYS_HOTRESET, 0, 0);
    for (;;) ;
}

static void panic(unsigned id, PPCContext *c)
{
    static int twice;
    if (crash_filter && crash_filter(id, c)) return;
    if (twice++) for (;;) ;
    __asm__("mfdar %0; mfdsisr %1" : "=r"(saved_dar), "=r"(saved_dsisr));
    for (u32 i = 0; i < offsetof(PPCContext, fpscr) / 4; i++) ((u32 *)&saved)[i] = ((u32 *)c)[i];
    saved_id = id;
    stack_at = c->gpr[1];
    from_thread = c->msr >> 15 & 1;
    c->pc = (u32)report;
    c->gpr[1] = ((u32)report_stack + sizeof report_stack - 32) & ~15u;
    c->msr = from_thread ? 0xB032 : 0x3032;
}

void plat_fatal(const char *fmt, ...)
{
    va_list a;
    va_start(a, fmt);
    vsnprintf(message, sizeof message, fmt, a);
    va_end(a);
    saved_id = 0;
    stack_at = (u32)__builtin_frame_address(0);
    u32 level = IRQ_Disable();
    IRQ_Restore(level);
    from_thread = level != 0;
    report();
}

/* called by another thread when thread t does not get on */
void crash_hang(KThread *t)
{
    for (u32 i = 0; i < offsetof(PPCContext, fpscr) / 4; i++) ((u32 *)&saved)[i] = ((u32 *)&t->ctx)[i];
    saved_id = HANGS;
    stack_at = saved.gpr[1];
    from_thread = 1;
    report();
}

/* called by the thread that runs the game */
void crash_init(void) { game = KThreadGetSelf(); PPCExcptCurPanicFn = panic; }
