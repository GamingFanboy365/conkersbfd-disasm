/* Test host: port.h's platform functions for Linux on 32-bit PowerPC (run with qemu-ppc-static). No window, no sound.
 *
 * Time is not real: the clock stands still while the game computes and moves in plat_idle, so a run is the same every time and
 * the game sees an infinitely fast processor, unless LOAD_US is set. All settings are environment variables:
 *   ROM          the ROM file (needed)
 *   VBLANKS      stop after this many vertical blanks (default 600)
 *   INPUT        script: lines "<first vblank> <last vblank> <buttons joined with + or -> <stick x> <stick y> [pad]"
 *   EEPROM       file to load and save
 *   ROM_TRACE    file: one line for every ROM read
 *   ROM_DELAY    each read takes a random time up to this many ms; its memory holds a pattern until then
 *   LOAD_US      time in microseconds that passes in every game frame for the work of the processor
 *   DUMP         "a,b,c": at these graphics tasks write N64 memory and the task address to DUMP_DIR/task_<n>.bin
 *   STATUS       print a line every so many vertical blanks
 *   SEED         for ROM_DELAY */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <signal.h>
#include <ucontext.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>
#include "host.h"

#define VBLANK_US 16683

u32 rom_size;
u8 plat_eeprom[2048];
u32 host_tasks[8], host_presents;
static const u8 *rom;
static u64 now_us, next_vblank = VBLANK_US;
static u32 last_vblank, status_every;
static long delay_ms;
static FILE *trace;
static const char *eeprom_file;
static int saves;

u32 host_env(const char *name, u32 def) { const char *s = getenv(name); return s && *s ? strtoul(s, NULL, 0) : def; }

void plat_log(const char *fmt, ...)
{
    va_list a;
    va_start(a, fmt);
    printf("[%u] ", (unsigned)rt_vblanks);
    vprintf(fmt, a);
    putchar('\n');
    va_end(a);
}

void host_backtrace(char *out, int size, int skip)
{
    u32 *sp = __builtin_frame_address(0);
    int n = 0;
    *out = 0;
    for (int i = 0; i < 24 + skip && sp && !((uintptr_t)sp & 3); i++) {
        sp = (u32 *)(uintptr_t)sp[0];
        if ((uintptr_t)sp < 0x10000000) break;
        if (i >= skip && n < size - 12) n += sprintf(out + n, " %x", (unsigned)sp[1]);
        if (!sp[0]) break;
    }
}

void host_end(int code)
{
    if (rt_n64_heap > 1) {
        u32 bad = 0;
        for (u32 a = 0; a < 0xEB000; a += 4) bad += W32(rt_n64_heap + a) != 0xBAD0C0DE;
        printf("[%u] words written in the block of the N64's page pool: %u\n", (unsigned)rt_vblanks, (unsigned)bad);
    }
    char *t = getenv("QUIET");
    if (!t) {
        plat_log("end: %u game frames, %u audio tasks, %u pictures, %d saves", (unsigned)host_tasks[1], (unsigned)host_tasks[2],
                 (unsigned)host_presents, saves);
        rt_stack_report();
    }
    fflush(stdout);
    if (trace) fclose(trace);
    _exit(code);
}

void plat_fatal(const char *fmt, ...)
{
    char bt[400];
    va_list a;
    va_start(a, fmt);
    printf("[%u] FATAL: ", (unsigned)rt_vblanks);
    vprintf(fmt, a);
    host_backtrace(bt, sizeof bt, 0);
    printf("\nthread %u, called from%s\n", (unsigned)rt_current_id(), bt);
    va_end(a);
    host_end(3);
    _exit(3);
}

static void crash(int sig, siginfo_t *si, void *u)
{
    ucontext_t *c = u;
    static int again;
    if (again++) _exit(5);
    unsigned long *g = c->uc_mcontext.uc_regs->gregs;
    printf("[%u] CRASH: signal %d at data address %p, pc %lx, lr %lx, thread %u\n", (unsigned)rt_vblanks, sig, si->si_addr, g[32], g[36],
           (unsigned)rt_current_id());
    for (int i = 0; i < 32; i++) printf("r%-2d %08lx%s", i, g[i], i % 8 == 7 ? "\n" : " ");
    printf("called from %lx", g[36]);
    u32 *sp = (u32 *)g[1];
    for (int i = 0; i < 24 && sp; i++) { sp = (u32 *)(uintptr_t)sp[0]; if ((uintptr_t)sp < 0x10000000) break; printf(" %x", (unsigned)sp[1]); if (!sp[0]) break; }
    printf("\n");
    host_end(4);
}

/* --- clock --- */
static struct { u32 rom, length; u8 *dst; u64 due; volatile int *done; } waiting[8];

static u32 rnd(void) { static u32 s; if (!s) s = host_env("SEED", 1) * 2654435761u | 1; s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }

void host_advance(u64 us)
{
    now_us += us;
    while (now_us >= next_vblank) {
        next_vblank += VBLANK_US;
        rt_vblank();
        if (status_every && rt_vblanks % status_every == 0) host_status();
        if (rt_vblanks >= last_vblank) host_end(0);
    }
    for (int i = 0; i < 8; i++)
        if (waiting[i].done && waiting[i].due <= now_us) {
            memcpy(waiting[i].dst, rom + waiting[i].rom, waiting[i].length);
            *waiting[i].done = 1;
            waiting[i].done = NULL;
        }
}

u64 plat_ticks_us(void) { return now_us; }
void plat_idle(void) { host_advance(250); }

/* --- ROM --- */
void rom_read(u32 at, void *dst, u32 length)
{
    char bt[300] = "";
    if (at > rom_size || length > rom_size - at) plat_fatal("ROM read out of range: %x, %x bytes", (unsigned)at, (unsigned)length);
    if (trace) {
        host_backtrace(bt, sizeof bt, 1);
        fprintf(trace, "%u %u %x %u %u%s\n", (unsigned)host_tasks[1], (unsigned)rt_vblanks, (unsigned)at, (unsigned)length, (unsigned)rt_current_id(), bt);
    }
    if (!delay_ms) { memcpy(dst, rom + at, length); return; }
    volatile int done = 0;
    int i;
    for (i = 0; i < 8 && waiting[i].done; i++);
    if (i == 8) plat_fatal("too many ROM reads at once");
    memset(dst, 0xDB, length);
    u32 r = rnd(), us = r % 100 < 80 ? r / 100 % 2000 : (u32)(r / 100 % (delay_ms * 1000));       /* most are short */
    waiting[i].rom = at; waiting[i].dst = dst; waiting[i].length = length; waiting[i].due = now_us + us; waiting[i].done = &done;
    rt_wait(&done);
}

static u32 hints;
void rom_hint(u32 at, u32 length)
{
    hints++;
    if (trace) fprintf(trace, "%u %u %x %u hint\n", (unsigned)host_tasks[1], (unsigned)rt_vblanks, (unsigned)at, (unsigned)length);
}

/* NOTE names the file for the runtime's stored table; without it nothing is stored */
int rom_note_read(void *dst, u32 length)
{
    FILE *f = getenv("NOTE") ? fopen(getenv("NOTE"), "rb") : NULL;
    int ok = f && fread(dst, 1, length, f) == length;
    if (f) fclose(f);
    printf("[%u] note read: %d\n", (unsigned)rt_vblanks, ok);
    return ok;
}

void rom_note_write(const void *src, u32 length)
{
    FILE *f = getenv("NOTE") ? fopen(getenv("NOTE"), "wb") : NULL;
    if (f) { fwrite(src, 1, length, f); fclose(f); }
    printf("[%u] note write: %d\n", (unsigned)rt_vblanks, f != NULL);
}

static void *map_at(u32 at, u32 length, int fd)
{
    void *p = mmap((void *)(uintptr_t)at, length, PROT_READ | PROT_WRITE, fd < 0 ? MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE : MAP_SHARED | MAP_FIXED_NOREPLACE,
                   fd, 0);
    if (p != (void *)(uintptr_t)at) { perror("mmap"); exit(2); }
    return p;
}
void plat_map(u32 at, void *memory, u32 length) { memcpy(map_at(at, length, -1), memory, length); }

/* --- frame times: DT names a file with one number per graphics task, the vertical blanks since the task before it, as logged from
 * an N64. The game thread then takes as long for each frame, so that both can be compared frame by frame. --- */
u32 __real_hle_osRecvMesg(u32 mq, u32 msg, u32 flag);
u32 __wrap_hle_osRecvMesg(u32 mq, u32 msg, u32 flag)
{
    static FILE *f;
    static u32 done;
    u32 r = __real_hle_osRecvMesg(mq, msg, flag);
    if (mq != 0x800BEA10 || r || !getenv("DT")) return r;       /* the queue of the game thread */
    if (**(u16 **)N64_PTR(msg) != 1) return r;
    if (!f && !(f = fopen(getenv("DT"), "r"))) plat_fatal("cannot read %s", getenv("DT"));
    unsigned n;
    while (done <= host_tasks[1]) { if (fscanf(f, "%u", &n) != 1) return r; done++; }
    for (u32 k = 1; k < 2 * n; k++) { host_advance(16683 / 2); rt_poll(); }
    return r;
}

/* --- controllers --- */
typedef struct { u32 first, last; u16 buttons; s8 x, y; u8 pad; } Key;
static Key *keys;
static int key_count;

static void load_keys(const char *file)
{
    static const struct { const char *name; u16 bit; } names[] = { {"A",0x8000},{"B",0x4000},{"Z",0x2000},{"START",0x1000},{"UP",0x800},{"DOWN",0x400},{"LEFT",0x200},
        {"RIGHT",0x100},{"L",0x20},{"R",0x10},{"CU",8},{"CD",4},{"CL",2},{"CR",1} };
    char line[200], b[100];
    FILE *f = fopen(file, "r");
    if (!f) { perror(file); exit(2); }
    while (fgets(line, sizeof line, f)) {
        unsigned a, z, pad = 0; int x = 0, y = 0;
        if (line[0] == '#' || sscanf(line, "%u %u %99s %d %d %u", &a, &z, b, &x, &y, &pad) < 3) continue;
        keys = realloc(keys, (key_count + 1) * sizeof *keys);
        Key *k = &keys[key_count++];
        *k = (Key){ a, z, 0, x, y, pad };
        for (char *s = strtok(b, "+"); s; s = strtok(NULL, "+"))
            for (unsigned i = 0; i < sizeof names / sizeof *names; i++) if (!strcmp(s, names[i].name)) k->buttons |= names[i].bit;
    }
    fclose(f);
}

void plat_read_pads(PadState out[4])
{
    memset(out, 0, 4 * sizeof *out);
    out[0].present = 1;
    out[0].rumble_present = 1;
    for (int i = 0; i < key_count; i++) {
        Key *k = &keys[i];
        u32 now = getenv("INPUT_FRAMES") ? host_tasks[1] : rt_vblanks;
        if (now < k->first || now > k->last || k->pad > 3) continue;
        out[k->pad].present = 1;
        out[k->pad].buttons |= k->buttons;
        if (k->x | k->y) { out[k->pad].stick_x = k->x; out[k->pad].stick_y = k->y; }
    }
}
void plat_rumble(int pad, int on) { if (getenv("SHOW_RUMBLE")) plat_log("rumble %d %d", pad, on); }

void plat_save_eeprom(void)
{
    saves++;
    if (!eeprom_file) return;
    FILE *f = fopen(eeprom_file, "wb");
    if (f) { fwrite(plat_eeprom, 1, sizeof plat_eeprom, f); fclose(f); }
}

int main(void)
{
    const char *file = getenv("ROM");
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (!file) { fprintf(stderr, "set ROM\n"); return 2; }
    int fd = open(file, O_RDONLY);
    if (fd < 0) { perror(file); return 2; }
    rom_size = lseek(fd, 0, SEEK_END);
    rom = mmap(NULL, rom_size, PROT_READ, MAP_PRIVATE, fd, 0);
    if (rom == MAP_FAILED || rom[0] != 0x80) { fprintf(stderr, "not a big-endian N64 ROM\n"); return 2; }

    /* N64 memory twice, at 0x80000000 and at 0xA0000000; the first three pages stay unmapped because they are not N64 memory
     * on the GameCube */
    int mem = memfd_create("n64", 0);
    if (mem < 0 || ftruncate(mem, 0x400000)) { perror("memfd"); return 2; }
    map_at(0x80000000, 0x400000, mem);
    map_at(0xA0000000, 0x400000, mem);
    mprotect((void *)0x80000000, 0x3000, PROT_NONE);
    mprotect((void *)0xA0000000, 0x3000, PROT_NONE);

    static u8 altstack[65536];
    stack_t ss = { .ss_sp = altstack, .ss_size = sizeof altstack };
    sigaltstack(&ss, NULL);
    struct sigaction sa = { .sa_sigaction = crash, .sa_flags = SA_SIGINFO | SA_ONSTACK };
    sigaction(SIGSEGV, &sa, NULL); sigaction(SIGBUS, &sa, NULL); sigaction(SIGILL, &sa, NULL); sigaction(SIGFPE, &sa, NULL); sigaction(SIGTRAP, &sa, NULL);

    rt_n64_heap = host_env("N64_HEAP", 0);
    last_vblank = host_env("VBLANKS", 600);
    status_every = host_env("STATUS", 0);
    delay_ms = host_env("ROM_DELAY", 0);
    if (getenv("INPUT")) load_keys(getenv("INPUT"));
    if (getenv("ROM_TRACE") && !(trace = fopen(getenv("ROM_TRACE"), "w"))) perror("ROM_TRACE");
    memset(plat_eeprom, 0xFF, sizeof plat_eeprom);
    if ((eeprom_file = getenv("EEPROM"))) {
        FILE *f = fopen(eeprom_file, "rb");
        if (f) { if (fread(plat_eeprom, 1, sizeof plat_eeprom, f) != sizeof plat_eeprom) plat_log("short EEPROM file"); fclose(f); }
    }
    gfx_init();
    audio_init();
#ifdef TEST_RUNTIME
    extern void test_boot(void);
    test_boot();
#else
    rt_boot();
#endif
    rt_run();
}
