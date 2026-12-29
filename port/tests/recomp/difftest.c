/* Differential test of the recompiled code: every function runs in the interpreter (interp.c) and as generated C, from the
 * same memory and registers. Memory, results, the stack pointer and the calls of runtime functions must be equal.
 *
 *   difftest <dir with text0.bin, text1.bin> <memory image, 4 MB> [-n tests per function] [-s seed] [-m k/n] [-c nested tests per function] [-x steps] [-v] [name...]
 *
 *   difftest <dir> -r <file of capture.c> [-m k/n] [-v] [name...]       the states of the running game
 *
 *   -k file: add the instructions that passed tests executed to this file (one byte for each), and name the test that gets
 *   to a function first
 *
 * Arguments and a scratch area are random. When the interpreter faults, the value that led to the bad address is known
 * (interp.c follows it back to its memory cell or register), so it is replaced and the test starts again; this way the
 * structures that a function expects get built step by step. A test that still faults does not count. */
#define _GNU_SOURCE
#include "test.h"
#include "rc.h"
#include "capture.h"
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <ucontext.h>
#include <unistd.h>

#define RAM_SIZE 0x400000u
#define IM(a) (*(u32 *)(im + ((a) & 0x3FFFFC)))
/* The N64 keeps game code at 0x802CC000-0x803B6000, which nothing else reads: free for scratch data and the stack */
#define SCRATCH 0x80300000u
#define SCRATCH_SIZE 0x10000u
#define STACK_TOP 0x80330000u
#define FIRST_SP (STACK_TOP - 0x400)
#define TASK_RUN 0x150ADAF0u
#define TASK_EXIT 0x150AE280u

u32 rt_boot_vars[8];
static u8 *const ram = (u8 *)0x80000000u;
static u32 rng;
static int verbose;

static u32 rnd(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
static int same(const char *a, const char *b) { return !strcmp(a, b); }

/* ---- calls of runtime functions: a simple model, and a log that both sides must agree on */
#define LOG_MAX 4096
typedef struct { u32 id, w[8]; } Call;
static Call calls[2][LOG_MAX];
static u32 ncalls[2];

static void log_call(int side, u32 id, const u32 *w, u32 n)
{
    if (ncalls[side] < LOG_MAX) {
        Call *c = &calls[side][ncalls[side]++];
        memset(c, 0, sizeof *c);
        c->id = id;
        memcpy(c->w, w, 4 * (n > 8 ? 8 : n));
    }
}

static u8 get(u32 a, int in) { return in ? im_read(a, 1) : *(u8 *)a; }
static void put(u32 a, u8 v, int in) { if (in) im_write(a, v, 1); else *(u8 *)a = v; }

/* What a cartridge read gives: the real data, when the ROM is there (ROM=<file>, default roms/us.z64). */
static const u8 *cart;
static u32 cart_size;
static void cart_dma(u32 from, u32 to, u32 size, int in)
{
    from &= 0x0FFFFFFE;
    to = (to & 0x3FFFFF) | 0x80000000u;
    size = (size + 1) & ~1u;
    for (; cart && size && size <= RAM_SIZE; from += 4, to += 4, size -= size < 4 ? size : 4)
        if (in && !(to & 3) && size >= 4) {
            u32 v = 0;                  /* after the end: 0 */
            if (from + 4 <= cart_size) memcpy(&v, cart + from, 4);
            im_write(to, v, 4);
        } else {
            u32 i;
            for (i = 0; i < 4 && i < size; i++) put(to + i, from + i < cart_size ? cart[from + i] : 0, in);
        }
}

static u32 get32(u32 a, int in) { return in ? im_read(a, 4) : *(u32 *)a; }
static void put32(u32 a, u32 v, int in) { if (in) im_write(a, v, 4); else *(u32 *)a = v; }

/* stop_wait: a function that does not end by itself is compared up to the point where its thread would wait. */
static int stop_wait, waited;
static void wait_here(int in);

/* Message queues without threads: words 2-5 of a queue are count, first, size and the messages. */
static u32 send(u32 q, u32 msg, int in)
{
    u32 n = get32(q + 8, in), size = get32(q + 16, in);
    if (n >= size || size > 1024) return -1;
    put32(get32(q + 20, in) + 4 * ((get32(q + 12, in) + n) % size), msg, in);
    put32(q + 8, n + 1, in);
    return 0;
}
static u32 receive(u32 q, u32 to, u32 wait, int in)
{
    u32 n = get32(q + 8, in), i = get32(q + 12, in), size = get32(q + 16, in);
    if (!n || n > size || size > 1024) {
        if (wait && stop_wait) wait_here(in);
        if (to && wait) put32(to, 0, in);       /* a thread would wait */
        return wait ? 0 : -1;
    }
    if (to) put32(to, get32(get32(q + 20, in) + 4 * i, in), in);
    put32(q + 12, (i + 1) % size, in);
    put32(q + 8, n - 1, in);
    return 0;
}

u64 test_hle(u32 index, const u32 *w, u32 n, int in)
{
    const char *s = test_hles[index].name;
    u32 i;
    s64 a = n >= 4 ? (s64)((u64)w[0] << 32 | w[1]) : 0, b = n >= 4 ? (s64)((u64)w[2] << 32 | w[3]) : 0;
    log_call(in, index, w, n);
    if (same(s, "bzero")) {
        if (w[1] <= 0x10000)
            for (i = 0; i < w[1]; i++) put(w[0] + i, 0, in);
    } else if (same(s, "bcopy") || same(s, "memcpy")) {
        u32 d = same(s, "bcopy") ? w[1] : w[0], f = same(s, "bcopy") ? w[0] : w[1];
        if (w[2] <= 0x10000) {
            if (d <= f) for (i = 0; i < w[2]; i++) put(d + i, get(f + i, in), in);
            else for (i = w[2]; i--;) put(d + i, get(f + i, in), in);
        }
        return d;
    } else if (same(s, "osPiStartDma")) {
        if (!w[2]) cart_dma(w[3], w[4], w[5], in);
        return send(w[6], w[0], in);
    } else if (same(s, "osSendMesg")) {
        return send(w[0], w[1], in);
    } else if (same(s, "osRecvMesg")) {
        return receive(w[0], w[1], w[2], in);
    } else if (same(s, "osPiRawStartDma")) {
        if (!w[0]) cart_dma(w[1], w[2], w[3], in);
    } else if (same(s, "cart_read_small")) {
        cart_dma(w[0], w[1], w[2], in);
    } else if (same(s, "strlen")) {
        for (i = 0; get(w[0] + i, in); i++) ;
        return i;
    }
    else if (same(s, "osAiSetFrequency")) return w[0];
    else if (same(s, "osVirtualToPhysical")) return w[0] & 0x1FFFFFFF;
    else if (same(s, "__ll_mul")) return (u64)a * (u64)b;
    else if (same(s, "__ull_div")) return b ? (u64)a / (u64)b : 0;
    else if (same(s, "__ull_rem")) return b ? (u64)a % (u64)b : 0;
    else if (same(s, "__ll_div")) return b ? a / b : 0;
    else if (same(s, "__ll_rem") || same(s, "__ll_mod")) return b ? a % b : 0;
    else if (same(s, "__ll_lshift")) return (u64)a << (b & 63);
    else if (same(s, "__ull_rshift")) return (u64)a >> (b & 63);
    else if (same(s, "__ll_rshift")) return a >> (b & 63);
    return 0;
}
void test_hook(u32 a, const u32 *w) { log_call(0, a, w, 4); }

/* ---- the generated code, protected against bad accesses and endless loops */
static sigjmp_buf escape;
static char trouble[300];
static int in_child;

static void wait_here(int in)
{
    if (in) {
        fault_kind = FAULT_WAIT;
        longjmp(fault_jmp, 1);
    }
    siglongjmp(escape, 2);
}

void plat_fatal(const char *f, ...)
{
    va_list v;
    va_start(v, f);
    vsnprintf(trouble, sizeof trouble, f, v);
    va_end(v);
    siglongjmp(escape, 1);
}

static void on_signal(int s, siginfo_t *i, void *u)
{
    if (!in_child) {
        fprintf(stderr, "the test itself: signal %d at %08lX\n", s, ((ucontext_t *)u)->uc_mcontext.regs->nip);
        _exit(3);
    }
    snprintf(trouble, sizeof trouble, s == SIGALRM ? "endless loop" : "signal %d, address %p, at %08lX", s, i->si_addr,
        ((ucontext_t *)u)->uc_mcontext.regs->nip);
    siglongjmp(escape, 1);
}

/* In a child process: wrong code can also overwrite the test's own data. `ram` and `shared` are seen by both. */
static struct { Cpu out; int ok; char trouble[300]; u32 ncalls; Call calls[LOG_MAX]; } *shared;

/* NOFORK=1: no child process, and a call of this after each run, so that an instruction counter can be used (qemu plugin). */
void __attribute__((noinline)) run_done(void) { __asm__ volatile(""); }

static int run_compiled(const TestFn *f, const Cpu *in, Cpu *out)
{
    static int nofork = -1;
    int status;
    pid_t child;
    if (nofork < 0)
        nofork = getenv("NOFORK") != 0;
    memcpy(rt_boot_vars, im + 0x300, 32);
    shared->ok = 0;
    strcpy(shared->trouble, "the process ended");
    fflush(stdout);
    child = nofork ? 0 : fork();
    if (child < 0) {
        perror("fork");
        exit(1);
    }
    if (!child) {
        struct itimerval t = { { 0, 0 }, { 2, 0 } };
        int how;
        in_child = 1;
        ncalls[0] = 0;
        shared->out = *in;
        how = sigsetjmp(escape, 1);
        if (how == 2)
            shared->ok = 2;
        else if (!how) {
            setitimer(ITIMER_REAL, &t, 0);
            __asm__ volatile("mtfsb1 29");      /* flush small results to zero, as the runtime does */
            f->run(in, &shared->out);
            shared->ok = 1;
        } else
            strcpy(shared->trouble, trouble);
        shared->ncalls = ncalls[0];
        memcpy(shared->calls, calls[0], ncalls[0] * sizeof(Call));
        if (!nofork)
            _exit(0);
        in_child = 0;
        t.it_value.tv_sec = 0;
        setitimer(ITIMER_REAL, &t, 0);
        run_done();
    }
    while (!nofork && waitpid(child, &status, 0) < 0) ;
    *out = shared->out;
    strcpy(trouble, shared->trouble);
    ncalls[0] = shared->ncalls;
    memcpy(calls[0], shared->calls, ncalls[0] * sizeof(Call));
    return shared->ok;
}

/* ---- memory: `im` belongs to the interpreter, `ram` to the generated code */
static u32 synced;                      /* journal entries that `ram` already has */
static void sync_ram(void)
{
    for (; synced < journal_n; synced++)
        *(u32 *)journal[synced].addr = IM(journal[synced].addr);
}
static void undo(u32 to)
{
    while (journal_n > to) {
        u32 a = journal[--journal_n].addr;
        *(u32 *)a = IM(a) = journal[journal_n].old;
    }
    if (synced > to)
        synced = to;
}

#define JUNK 0x57ACCE00u                /* what the test puts where nothing was set */
typedef struct { u32 addr, value; } Change;
typedef struct {
    const TestFn *f;
    u32 journal, sp, calls;             /* at the start */
    int ok;
    Cpu out;                            /* what the generated code did */
    Change *change;
    u32 changes;
    Call *log;
    u32 nlog;
} Check;

static u32 stack_low = STACK_TOP - 0x10000, stack_high = STACK_TOP;     /* the frames of the test */
static int replay;                      /* 1: a state from the running game */
static u32 passed_nested, failures, weak_results;
static u32 *fn_failed;

static int quiet;                       /* do not report */
static void report(const TestFn *f, const char *what, ...)
{
    va_list v;
    if (quiet)
        return;
    failures++;
    if (fn_failed[f - test_fns]++ < 2 || verbose) {
        printf("FAIL %08X %s: ", f->addr, f->name);
        va_start(v, what);
        vprintf(what, v);
        va_end(v);
        printf("\n");
    }
}

/* Run the generated code from the interpreter's present state, note what it did and put memory back. */
static void before(Check *k, const TestFn *f, const Cpu *c)
{
    static Change found[RAM_SIZE / 4];
    u32 p, i, n = 0;
    sync_ram();
    k->f = f;
    k->journal = journal_n;
    k->sp = (u32)c->r[29];
    k->calls = ncalls[1];
    k->out = *c;
    /* New frames hold junk. Not lower than the original went: anim_make_matrices passes data below its stack pointer. */
    for (p = replay ? lowest_sp & ~3u : k->sp - 0x4000; p < k->sp; p += 4)
        *(u32 *)p = JUNK;
    k->ok = run_compiled(f, c, &k->out);
    for (p = 0; p < RAM_SIZE; p += 4096)
        if (memcmp(ram + p, im + p, 4096))
            for (i = p; i < p + 4096; i += 4) {
                u32 *a = (u32 *)(ram + i), b = *(u32 *)(im + i);
                if (*a != b) {
                    found[n].addr = 0x80000000u + i;
                    found[n++].value = *a;
                    *a = b;
                }
            }
    k->change = malloc(n * sizeof *found + 1);
    memcpy(k->change, found, n * sizeof *found);
    k->changes = n;
    k->nlog = ncalls[0];
    k->log = malloc(k->nlog * sizeof(Call) + 1);
    memcpy(k->log, calls[0], k->nlog * sizeof(Call));
}
static void drop(Check *k) { free(k->change); free(k->log); }

static char text[600];
static int textn;
static void add(u32 *bad, const char *f, ...)
{
    va_list v;
    if ((*bad)++ < 6 && textn < 500) {
        va_start(v, f);
        textn += vsnprintf(text + textn, sizeof text - textn, f, v);
        va_end(v);
    }
}
static const char *call_name(const Call *c) { return c->id < test_hle_count ? test_hles[c->id].name : "hook"; }

/* Results that depend on values that the N64 code never set: found by running the interpreter twice with other junk */
static u8 undefined[RAM_SIZE / 4];
static u64 undefined_regs;
static u8 undefined_args[LOG_MAX];      /* one bit per argument of each call */

/* Frames can have other places in the generated code, so any two addresses in them are taken as equal. */
static int on_stack(u32 a) { return a >= stack_low && a < stack_high; }
static int same_call(const Call *x, const Call *y, u32 n)
{
    u32 i;
    for (i = 0; i < 8; i++)
        if (x->w[i] != y->w[i] && !(on_stack(x->w[i]) && on_stack(y->w[i])) && !(undefined_args[n] >> i & 1))
            return 0;
    return x->id == y->id;
}

/* Saved return addresses are not in the generated code: 0xDEAD0000 from the test, or the place after a jal. */
static int return_address(u32 a, u32 v)
{
    u32 i;
    if (v == 0xDEAD0000)
        return 1;
    for (i = 0; i < 2; i++)
        if (!(v & 3) && v >= itext_base[i] + 8 && v < itext_end[i])
            return *(u32 *)(itext[i] + (v - 8 - itext_base[i])) >> 26 == 3 && a > stack_low && a < stack_high + 0x1000;
    return 0;
}

/* The interpreter is done with the same call: compare. */
static int after(Check *k, const Cpu *c)
{
    static u32 first[RAM_SIZE / 4];     /* 1 + journal index of the first write to a word */
    const TestFn *f = k->f;
    u32 i, r, bad = 0;
    if (!k->ok) {
        report(f, "%s", trouble);
        return 0;
    }
    if (waited != (k->ok == 2)) {
        report(f, waited ? "ends, but the original waits here" : "waits, but the original ends");
        return 0;
    }
    text[0] = 0;
    textn = 0;
    for (i = journal_n; i-- > k->journal;)
        first[(journal[i].addr & 0x3FFFFF) >> 2] = 1 + i;
#define DEAD(a) ((a) >= stack_low && (a) < k->sp + 16)     /* below the caller's frame, and its argument slots */
    for (i = 0; i < k->changes; i++) {
        u32 a = k->change[i].addr;
        if (IM(a) != k->change[i].value && !(on_stack(IM(a)) && on_stack(k->change[i].value)) && !DEAD(a) && !undefined[(a & 0x3FFFFF) >> 2])
            if (!return_address(a, IM(a)))
                add(&bad, " [%08X] %08X not %08X", a, k->change[i].value, IM(a));
        first[(a & 0x3FFFFF) >> 2] = 0;
    }
    for (i = k->journal; i < journal_n; i++) {      /* words that only the interpreter changed */
        u32 a = journal[i].addr, *o = &first[(a & 0x3FFFFF) >> 2];
        if (*o && journal[*o - 1].old != IM(a) && !DEAD(a) && !undefined[(a & 0x3FFFFF) >> 2])
            if (!return_address(a, IM(a)) && !(on_stack(IM(a)) && on_stack(journal[*o - 1].old)))
                add(&bad, " [%08X] kept %08X, not %08X", a, journal[*o - 1].old, IM(a));
        *o = 0;
    }
    for (r = 0; r < 64; r++)
        if (!waited && f->out >> r & 1 && !(undefined_regs >> r & 1)) {
            u64 a = r < 32 ? (u64)k->out.r[r] : k->out.f[r - 32], b = r < 32 ? (u64)c->r[r] : c->f[r - 32];
            if (!(f->wide >> r & 1)) {
                if (r < 32 && (s64)b != (s32)b)
                    add(&bad, " r%u is cut from %llX", r, b);
                a = (u32)a;
                b = (u32)b;
            }
            if (a != b && !(on_stack(a) && on_stack(b)) && !(r == 2 && f->weak && ++weak_results))
                add(&bad, " %c%u %llX not %llX", r < 32 ? 'r' : 'f', r & 31, a, b);
        }
    if (!waited && (u32)k->out.r[29] != k->sp)
        add(&bad, " sp %08X not %08X", (u32)k->out.r[29], k->sp);
    if (!waited && (u32)c->r[29] != k->sp)
        add(&bad, " (interpreter) sp %08X not %08X", (u32)c->r[29], k->sp);
    for (i = 0; i < k->nlog || i < ncalls[1] - k->calls; i++) {
        const Call *x = &k->log[i], *y = &calls[1][k->calls + i];
        if (i >= k->nlog)
            add(&bad, " call of %s missing", call_name(y));
        else if (i >= ncalls[1] - k->calls)
            add(&bad, " extra call of %s", call_name(x));
        else if (!same_call(x, y, i))
            add(&bad, " call %u: %s(%X,%X,%X,%X) not %s(%X,%X,%X,%X)", i, call_name(x), x->w[0], x->w[1], x->w[2], x->w[3],
                call_name(y), y->w[0], y->w[1], y->w[2], y->w[3]);
        else
            continue;
        break;
    }
    if (bad)
        report(f, "%u differences:%s", bad, text);
    return !bad;
}

/* ---- the interpreter's calls */
static int find_fn(u32 a)
{
    int lo = 0, hi = test_fn_count;
    while (lo < hi) {
        int m = (lo + hi) / 2;
        if (test_fns[m].addr < a) lo = m + 1; else hi = m;
    }
    return lo < (int)test_fn_count && test_fns[lo].addr == a ? lo : -1;
}

/* A runtime function, with O32 arguments. Returns 0 if there is none at this address. */
static int do_hle(Cpu *c, u32 a)
{
    static u8 *index[2];                /* 1 where a runtime function starts, for speed */
    u32 i, k, w[8], n = 0, slot = 0, ints = 0, fl = 0, s = a >= itext_base[1] && a < itext_end[1];
    const char *p, *ret;
    u64 r;
    if (!index[0]) {
        for (k = 0; k < 2; k++)
            index[k] = calloc((itext_end[k] - itext_base[k]) >> 2, 1);
        for (i = 0; i < test_hle_count; i++) {
            k = test_hles[i].addr < 0x80000000u;
            index[k][(test_hles[i].addr - itext_base[k]) >> 2] = 1;
        }
    }
    if (a < itext_base[s] || a >= itext_end[s] || !index[s][(a - itext_base[s]) >> 2])
        return 0;
    for (i = 0; test_hles[i].addr != a; i++) ;
    ret = test_hles[i].ret;
    if (!ret[0]) {
        c->r[2] = 0;
        return 1;
    }
    for (p = test_hles[i].args; *p && *p != 'v'; p++) {
        u32 two = *p == 'l' || *p == 'd';
        if (two)
            slot += slot & 1;
        if ((*p == 'f' || *p == 'd') && !ints && slot < 4) {
            u64 v = c->f[fl++ ? 14 : 12];
            if (two)
                w[n++] = v >> 32;
            w[n++] = (u32)v;
        } else {
            ints = 1;
            for (k = 0; k <= two; k++)
                w[n++] = slot + k < 4 ? (u32)c->r[4 + slot + k] : im_read((u32)c->r[29] + 4 * (slot + k), 4);
        }
        slot += 1 + two;
    }
    r = test_hle(i, w, n, 1);
    for (k = 1; k < 26; k++)            /* C code leaves nothing useful in the scratch registers */
        if (k < 16 || k > 23) {
            c->r[k] = (s32)(junk ^ k);
            c->org[k] = 0;
        }
    for (k = 0; k < 20; k++)
        c->f[k] = (u64)junk << 32 | junk;
    if (ret[0] == 'i') c->r[2] = (s32)r;
    if (ret[0] == 'l') { c->r[2] = (s32)(r >> 32); c->r[3] = (s32)r; }
    if (ret[0] == 'f' || ret[0] == 'd') c->f[0] = r;
    return 1;
}

static u32 nested_max, *nested_count, task_depth;
/* boot code is at 0x80000000 and 0x10000000; a jal from there to the game code goes to 0x15000000 */
static u32 canon(u32 a) { return a >> 24 == 0x10 ? a + 0x70000000u : a >> 24 == 0x85 ? a - 0x70000000u : a; }

u32 interp_enter(Cpu *c, u32 a)
{
    u32 i;
    a = canon(a);
    if (do_hle(c, a))
        return (u32)c->r[31];
    for (i = 0; i < test_hook_count; i++)
        if (test_hooks[i] == a) {
            u32 w[4] = { c->r[4], c->r[5], c->r[6], c->r[7] };
            log_call(1, a, w, 4);
        }
    if (a == TASK_RUN)
        task_depth++;
    if (a == TASK_EXIT) {
        if (!task_depth) {
            fault_kind = FAULT_OTHER;
            fault_org = 0;
            longjmp(fault_jmp, 1);
        }
        task_depth--;
    }
    return a;
}

/* With -c N, each function that the interpreter calls is also tested, with the state of that moment, at most N times. */
int interp_call(Cpu *c, u32 a)
{
    int n;
    Check k;
    s64 ra;
    a = canon(a);
    if (a == 0x150AC1C4)                /* character_collide_walls_start returns through t0 */
        return 0;
    if (!nested_max || task_depth || a == TASK_RUN || (n = find_fn(a)) < 0 || nested_count[n] >= nested_max)
        return 0;
    nested_count[n]++;
    before(&k, &test_fns[n], c);
    ra = c->r[31];
    c->r[31] = (s32)RETURN_PC;
    interp(c, interp_enter(c, a));
    c->r[31] = ra;
    if (after(&k, c))
        passed_nested++;
    drop(&k);
    return 1;
}

/* ---- random tests */
static u32 small_float(void)
{
    union { f32 f; u32 w; } u;
    switch (rnd() & 7) {
    case 0: return 0;
    case 1: return 0x3F800000;
    case 2: return 0xBF800000;
    case 3: u.f = (f32)(s32)(rnd() % 200); return u.w;
    }
    u.f = ((s32)(rnd() % 200001) - 100000) * 0.003f;
    return u.w;
}
static u32 pointer(void) { return SCRATCH + 0x800 + (rnd() % (SCRATCH_SIZE - 0x2000) & ~15u); }
static u32 random_word(void)
{
    u32 r = rnd() % 100;
    return r < 30 ? 0 : r < 55 ? rnd() & 15 : r < 80 ? small_float() : r < 85 ? pointer() : r < 90 ? rnd() & 0xFFFF
        : r < 95 ? (rnd() & 0x0F0F0F0F) : rnd();
}

typedef struct { u32 addr, value, size; } Poke;
static Poke pokes[256];                 /* values that make the function run to its end */
static u32 npokes, total[4];
static u8 *fn_passed;

/* A better value for the one that led to a fault. Returns 0 if there is nothing to change. */
static int repair(Cpu *first)
{
    u32 v, q, size = fault_size & 0x7F, o = fault_org;
    if (!o || fault_kind == FAULT_STEPS)
        return 0;
    if (o > 64 && size > 1 && (o & (size - 1)))     /* loaded as a halfword or byte before it became a float */
        size = o & 1 ? 1 : 2;
    if (fault_kind == FAULT_JUMP) {
        for (q = 0; q < test_hle_count && !same(test_hles[q].name, "osViGetCurrentFramebuffer"); q++) ;
        v = test_hles[q].addr;
    }
    else if (fault_kind == FAULT_VALUE && size != 4) v = rnd() & 63;
    else if (fault_kind == FAULT_VALUE) v = small_float();
    else if (fault_kind == FAULT_OTHER) v = 1 + (rnd() & 3);
    else if (size < 4) v = rnd() & 3;
    else if (fault_size & 0x80) v = rnd() & 7;
    else v = rnd() % 10 ? pointer() : rnd() & 7;
    if (o <= 32)
        first->r[o - 1] = (s32)v;
    else if (o <= 64)
        first->f[o - 33] = v;
    else {
        if (o >= (replay ? lowest_sp : FIRST_SP - 0x8000) && o < (replay ? (u32)first->r[29] : FIRST_SP) + 16)
            return 0;                   /* a local variable that was never set */
        for (q = 0; q < npokes && pokes[q].addr != o; q++) ;
        if (q == 256)
            return 0;
        pokes[q].addr = o;
        pokes[q].value = v;
        pokes[q].size = size ? size : 4;
        if (q == npokes)
            npokes++;
    }
    return 1;
}

/* Registers that the function does not declare as inputs hold junk: if it reads them, results differ. */
static void set_junk(const TestFn *f, Cpu *c, u32 value)
{
    u32 i;
    junk = value;
    for (i = 1; i < 32; i++) {
        if (i != 29 && i != 31 && !(f->in >> i & 1))
            c->r[i] = (s32)(value ^ i);
        if (!(f->in >> (32 + i) & 1))
            c->f[i] = (u64)value << 32 | (value ^ i << 8);
    }
    if (!(f->in >> 32 & 1))
        c->f[0] = (u64)value << 32 | value;
}

static int run_interp(const TestFn *f, Cpu *first, Cpu *c, u32 base, u32 value)
{
    u32 i;
    undo(base);
    steps = task_depth = ncalls[1] = 0;
    set_junk(f, first, value);
    *c = *first;
    trace = verbose > 2;
    waited = 0;
    if (setjmp(fault_jmp))
        return waited = fault_kind == FAULT_WAIT;
    for (i = 0; i < npokes; i++)
        im_write(pokes[i].addr, pokes[i].value, pokes[i].size);
    interp(c, interp_enter(c, f->addr));
    return 1;
}

/* What a run of the interpreter wrote and called */
typedef struct { Undo *log; u32 *now, n, ncalls; Call *calls; } State;
static State k1, k2;
static u32 state1[RAM_SIZE / 4], state2[RAM_SIZE / 4];
static u8 seen1[RAM_SIZE / 4], seen2[RAM_SIZE / 4];
static void save_state(State *s, u32 base)
{
    u32 i;
    s->n = journal_n - base;
    s->ncalls = ncalls[1];
    s->log = realloc(s->log, s->n * sizeof(Undo) + 1);
    s->now = realloc(s->now, s->n * 4 + 1);
    s->calls = realloc(s->calls, s->ncalls * sizeof(Call) + 1);
    memcpy(s->log, journal + base, s->n * sizeof(Undo));
    memcpy(s->calls, calls[1], s->ncalls * sizeof(Call));
    for (i = 0; i < s->n; i++)
        s->now[i] = IM(s->log[i].addr);
}
static void load_state(const State *s, u32 base)
{
    u32 i;
    memcpy(journal + base, s->log, s->n * sizeof(Undo));
    memcpy(calls[1], s->calls, s->ncalls * sizeof(Call));
    journal_n = base + s->n;
    ncalls[1] = s->ncalls;
    for (i = 0; i < s->n; i++)
        IM(s->log[i].addr) = s->now[i];
}

static const char *cover_file;
static void uncover(u32 n) { while (cover_n > n) cover[cover_new[--cover_n]] = 0; }

/* 1: equal, -1: different, 0: the interpreter did not get to the end, 2: what it does depends on undefined values.
 * given: registers and stack pointer of a captured state, or 0 for random ones. */
static int test_one(int n, u32 seed, const Cpu *given)
{
    const TestFn *f = &test_fns[n];
    static Cpu c, c2, first;
    static u32 path, tries, base, covered, nsteps, j, spent;
    static int result;
    static Check k;
    u32 i;
    covered = cover_n;
    npokes = 0;
    result = spent = 0;
    rng = (f->addr * 2654435761u) ^ (seed * 0x9E3779B9u) ^ 0x1234567;
    if (!rng)
        rng = 1;
    memset(&first, 0, sizeof first);
    if (given) {
        first = *given;
        stack_low = (u32)first.r[29] - 0x2000;      /* for the nested calls; exact after the first run */
        stack_high = (u32)first.r[29];
        for (i = 0; i < 32; i++) {
            first.org[i] = f->in >> i & 1 ? 1 + i : 0;
            first.size[i] = 4;
            first.forg[i] = f->in >> (32 + i) & 1 ? 33 + i : 0;
        }
    }
    for (i = 1; i < 32; i++) {
        if (!given && f->in >> i & 1) {
            u32 r = rnd() % 100;
            first.r[i] = (s32)(r < 55 ? rnd() & 7 : r < 65 ? rnd() & 0xFF : r < 70 ? rnd() : r < 75 ? small_float() : pointer());
            if (f->wide_in >> i & 1 && rnd() & 1)
                first.r[i] = (s64)((u64)rnd() << 32 | rnd());
            first.org[i] = 1 + i;
            first.size[i] = 4;
        }
    }
    for (i = 0; i < 32; i++) {
        if (!given && f->in >> (32 + i) & 1) {
            first.f[i] = small_float();
            if (f->wide_in >> (32 + i) & 1)
                first.f[i] = (u64)(0x3FF00000 | (rnd() & 0x803FFFFF)) << 32 | rnd();
            first.forg[i] = 33 + i;
        }
    }
    if (!given)
        first.r[29] = (s32)FIRST_SP;
    first.r[31] = (s32)RETURN_PC;
    first.fcsr = 0x01000800;
    if (!given && !setjmp(fault_jmp)) {
        for (i = 0; i < SCRATCH_SIZE; i += 4)
            im_write(SCRATCH + i, random_word(), 4);
        for (i = 16; i < 0x40; i += 4)
            im_write(FIRST_SP + i, random_word(), 4);
    }
    base = journal_n;
    for (tries = 0; ; tries++) {
        lowest_sp = (u32)first.r[29];
        uncover(covered);
        if (run_interp(f, &first, &c, base, JUNK))
            break;
        if (verbose > 1)
            printf("  fault %d at %08X address %08X from %08X size %X\n", fault_kind, fault_pc, fault_addr, fault_org, fault_size);
        if (tries > 80 || (spent += steps) > 1000000 || !repair(&first))
            goto end;
    }
    save_state(&k1, base);
    if (given) {
        stack_low = lowest_sp - 0x200;          /* anim_make_matrices works below its stack pointer */
        stack_high = (u32)first.r[29];
    }
    nsteps = steps;
    trace = 0;
    /* again with other junk: what differs depends on undefined values */
    path = cover_n;                     /* the compiled code sees the first junk, only that way counts */
    if (!run_interp(f, &first, &c2, base, ~JUNK) || ncalls[1] != k1.ncalls || steps != nsteps) {
        if (verbose > 1)
            printf("  %u steps, %u with other junk (fault %d at %08X)\n", nsteps, steps, fault_kind, fault_pc);
        uncover(path);
        if (given && verbose)
            printf("UNSET %s call %u: the way through the code depends on values that were never set\n", f->name, seed);
        quiet = 1;                  /* the way through the code depends on them: equal only if both see the same junk */
        k2.n = 0;
        undo(base);
        goto compare;
    }
    uncover(path);
    undefined_regs = 0;
    for (i = 0; i < 32; i++)
        undefined_regs |= (u64)(c.r[i] != c2.r[i]) << i |     /* a single leaves junk in the upper half of its register */
                          (u64)(f->wide >> (32 + i) & 1 ? c.f[i] != c2.f[i] : (u32)c.f[i] != (u32)c2.f[i]) << (32 + i);
    memset(undefined_args, 0, k1.ncalls);
    for (i = 0; i < k1.ncalls; i++)
        for (j = 0; j < 8; j++)
            undefined_args[i] |= (calls[1][i].w[j] != k1.calls[i].w[j]) << j;
    save_state(&k2, base);
    undo(base);
    /* words that either run wrote: compare the two end states */
    for (i = 0; i < k1.n; i++) state1[(k1.log[i].addr & 0x3FFFFF) >> 2] = k1.now[i];
    for (i = 0; i < k2.n; i++) state2[(k2.log[i].addr & 0x3FFFFF) >> 2] = k2.now[i];
    for (i = 0; i < k1.n; i++) seen1[(k1.log[i].addr & 0x3FFFFF) >> 2] = 1;
    for (i = 0; i < k2.n; i++) seen2[(k2.log[i].addr & 0x3FFFFF) >> 2] = 1;
    for (i = 0; i < k1.n; i++) { u32 a = (k1.log[i].addr & 0x3FFFFF) >> 2; undefined[a] = !seen2[a] || state1[a] != state2[a]; }
    for (i = 0; i < k2.n; i++) { u32 a = (k2.log[i].addr & 0x3FFFFF) >> 2; undefined[a] = !seen1[a] || state1[a] != state2[a]; }
    for (i = 0; given && verbose && i < k1.n; i++) {
        u32 a = k1.log[i].addr & ~3u;
        if (undefined[(a & 0x3FFFFF) >> 2] && !(a >= stack_low && a < stack_high + 16)) {
            printf("UNSET %s call %u: [%08X] is written from values that were never set\n", f->name, seed, a);
            break;
        }
    }
compare:
    /* now the generated code from the same start, then back to the interpreter's end state, and compare */
    if (!setjmp(fault_jmp)) {
        for (i = 0; i < npokes; i++)
            im_write(pokes[i].addr, pokes[i].value, pokes[i].size);
    }
    set_junk(f, &first, JUNK);
    before(&k, f, &first);
    undo(base);
    load_state(&k1, base);
    k.journal = base + npokes;
    k.calls = 0;
    result = after(&k, &c) ? 1 : quiet ? 2 : -1;
    quiet = 0;
    drop(&k);
    if (result < 0 && fn_failed[n] < 3)
        printf("     seed %u, %u repairs, %u steps\n", seed, tries, nsteps);
    for (i = 0; i < k1.n; i++) { u32 a = (k1.log[i].addr & 0x3FFFFF) >> 2; undefined[a] = seen1[a] = seen2[a] = 0; }
    for (i = 0; i < k2.n; i++) { u32 a = (k2.log[i].addr & 0x3FFFFF) >> 2; undefined[a] = seen1[a] = seen2[a] = 0; }
    undefined_regs = 0;
    memset(undefined_args, 0, k1.ncalls);
end:
    if (result != 1)
        uncover(covered);
    if (cover_file && result == 1)      /* the first passed test that gets to a function */
        for (i = covered; i < cover_n; i++) {
            u32 k0 = (itext_end[0] - itext_base[0]) >> 2, o = cover_new[i], m;
            m = find_fn(o < k0 ? itext_base[0] + 4 * o : itext_base[1] + 4 * (o - k0));
            if ((int)m >= 0)
                printf("REACH %s through %s call %u\n", test_fns[m].name, f->name, seed);
        }
    undo(0);
    return result;
}

/* The states of a capture file, one after the other. Memory stays at the state between tests. */
static void replay_file(const char *name, u32 part, u32 parts, char **names, u32 named)
{
    static u8 page[4096];
    static u32 pages[RAM_SIZE / 4096];
    static u64 value[64];
    static Cpu c;
    CaptureHead h;
    u32 i, j, k;
    FILE *f = fopen(name, "rb");
    if (!f) {
        perror(name);
        exit(1);
    }
    replay = 1;
    while (fread(&h, sizeof h, 1, f) == 1 && h.magic == CAPTURE_MAGIC) {
        int n = find_fn(h.address), hit = !named, r;
        if (fread(value, 8, h.args, f) != h.args || fread(pages, 4, h.pages, f) != h.pages)
            break;
        for (i = 0; i < h.pages; i++) {
            if (fread(page, 4096, 1, f) != 1)
                return;
            memcpy(im + 4096 * pages[i], page, 4096);
            memcpy(ram + 4096 * pages[i], page, 4096);
        }
        for (k = 0; k < named; k++)
            hit |= n >= 0 && same(names[k], test_fns[n].name);
        if (n < 0 || n % parts != part || !hit)
            continue;
        memcpy(im + 0x300, h.boot, 32);
        memcpy(ram + 0x300, h.boot, 32);
        memset(&c, 0, sizeof c);
        for (i = j = 0; i < 64; i++)
            if (h.registers >> i & 1) {
                if (i < 32)
                    c.r[i] = test_fns[n].wide_in >> i & 1 ? (s64)value[j++] : (s32)value[j++];
                else
                    c.f[i - 32] = value[j++];
            }
        c.r[29] = (s32)h.sp;
        r = test_one(n, h.call, &c);
        if (!r) {
            stop_wait = 1;
            r = test_one(n, h.call, &c);
            stop_wait = 0;
            if (r == 1 && waited)
                r = 3;
        }
        total[r == 1 || r == 3 ? 0 : r < 0 ? 1 : r == 2 ? 3 : 2]++;
        fn_passed[n] |= r == 1 || r == 3;
        if (verbose)
            printf("%s call %u: %s, %u steps\n", test_fns[n].name, h.call,
                r == 1 ? "same" : r == 3 ? "same until it waits" : r == 2 ? "undefined values" : r < 0 ? "DIFFERENT" : "not run to the end", steps);
    }
    fclose(f);
}

static void map_at(u32 a, u32 n, int file)
{
    if (mmap((void *)a, n, 3, (file < 0 ? MAP_PRIVATE | MAP_ANONYMOUS : MAP_SHARED) | MAP_FIXED, file, 0) != (void *)a) {
        perror("map");
        exit(1);
    }
}

int main(int argc, char **argv)
{
    static const int signals[] = { SIGSEGV, SIGBUS, SIGILL, SIGALRM, SIGFPE, SIGTRAP };
    static u8 stack[65536];
    u32 tests = 4, seed = 1, part = 0, parts = 1, i, k, named = 0, p = 0, q = 0, x = 0, words;
    stack_t ss = { .ss_sp = stack, .ss_size = sizeof stack };
    struct sigaction sa;
    keep_small = getenv("KEEP_SMALL") != 0;     /* for functions that make floats below the smallest normal one */
    char path[500], **names = calloc(argc, sizeof *names);
    FILE *f;
    if (argc < 3)
        return 2;
    im = mmap(0, RAM_SIZE, 3, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    k = open(getenv("ROM") ? getenv("ROM") : "roms/us.z64", O_RDONLY);
    if ((int)k >= 0) {
        cart_size = lseek(k, 0, SEEK_END);
        cart = mmap(0, cart_size, PROT_READ, MAP_PRIVATE, k, 0);
        if (cart == MAP_FAILED) cart = 0;
    }
    shared = mmap(0, sizeof *shared, 3, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    k = memfd_create("ram", 0);
    if (ftruncate(k, RAM_SIZE))
        return 1;
    map_at(0x80000000u, RAM_SIZE, k);
    map_at(0xA0000000u, RAM_SIZE, k);
    map_at(RC_ISLAND_START, (rc_island_length + 4095) & ~4095u, -1);
    island[0] = RC_ISLAND_START;
    island[1] = RC_ISLAND_START + rc_island_length;
    memcpy((void *)RC_ISLAND_START, rc_island_data, rc_island_length);
    for (i = 0; i < 2; i++) {
        snprintf(path, sizeof path, "%s/text%u.bin", argv[1], i);
        f = fopen(path, "rb");
        if (!f || fread(&itext_base[i], 4, 1, f) != 1 || fread(&itext_end[i], 4, 1, f) != 1) {
            perror(path);
            return 1;
        }
        itext[i] = malloc(itext_end[i] - itext_base[i]);
        if (fread(itext[i], 1, itext_end[i] - itext_base[i], f) != itext_end[i] - itext_base[i])
            return 1;
        fclose(f);
    }
    if (!same(argv[2], "-r")) {
        f = fopen(argv[2], "rb");
        if (!f || fread(im, 1, RAM_SIZE, f) != RAM_SIZE) {
            perror(argv[2]);
            return 1;
        }
        fclose(f);
        memcpy(ram, im, RAM_SIZE);
    }
    journal = malloc(sizeof(Undo) * JOURNAL_MAX);
    words = (itext_end[0] - itext_base[0] + itext_end[1] - itext_base[1]) / 4;
    cover = calloc(words, 1);
    cover_new = malloc(4 * words);
    fn_failed = calloc(test_fn_count, 4);
    fn_passed = calloc(test_fn_count, 1);
    nested_count = calloc(test_fn_count, 4);
    max_steps = 300000;
    sigaltstack(&ss, 0);
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = on_signal;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_NODEFER;
    for (i = 0; i < sizeof signals / sizeof *signals; i++)
        sigaction(signals[i], &sa, 0);
    setvbuf(stdout, 0, _IOLBF, 0);
    for (i = same(argv[2], "-r") ? 4 : 3; i < (u32)argc; i++) {
        if (same(argv[i], "-n")) tests = atoi(argv[++i]);
        else if (same(argv[i], "-s")) seed = atoi(argv[++i]);
        else if (same(argv[i], "-c")) nested_max = atoi(argv[++i]);
        else if (same(argv[i], "-m")) sscanf(argv[++i], "%u/%u", &part, &parts);
        else if (same(argv[i], "-x")) max_steps = atoi(argv[++i]);
        else if (same(argv[i], "-v")) verbose++;
        else if (same(argv[i], "-k")) cover_file = argv[++i];
        else names[named++] = argv[i];
    }
    if (cover_file && (f = fopen(cover_file, "rb"))) {
        if (fread(cover, 1, words, f) != words) return 1;
        fclose(f);
    }
    if (same(argv[2], "-r"))
        replay_file(argv[3], part, parts, names, named);
    for (i = 0; i < test_fn_count && !replay; i++) {
        int hit = !named;
        for (k = 0; k < named; k++)
            hit |= same(names[k], test_fns[i].name);
        if (!hit || i % parts != part || test_fns[i].addr == TASK_EXIT)
            continue;
        for (k = 0; k < tests; k++) {
            int r = test_one(i, seed + k, 0);
            total[r == 1 ? 0 : r < 0 ? 1 : r == 2 ? 3 : 2]++;
            fn_passed[i] |= r == 1;
            if (verbose)
                printf("%s seed %u: %s, %u steps\n", test_fns[i].name, seed + k,
                    r == 1 ? "same" : r == 2 ? "undefined values" : r < 0 ? "DIFFERENT" : "not run to the end", steps);
        }
    }
    for (i = 0; i < test_fn_count; i++) {
        p += fn_passed[i];
        q += fn_failed[i] != 0;
    }
    for (i = 0; i < words; i++)
        x += cover[i];
    printf("tests: %u same, %u different, %u not run to the end, %u depend on undefined values\n", total[0], total[1], total[2], total[3]);
    printf("%u results in v0 differ that no known caller uses\n", weak_results);
    if (nested_max)
        printf("calls inside them: %u the same\n", passed_nested);
    if (cover_file && (f = fopen(cover_file, "wb"))) {
        fwrite(cover, 1, words, f);
        fclose(f);
    }
    printf("functions: %u with a passed test, %u with a difference; %u instructions covered by passed tests\n", p, q, x);
    return failures != 0;
}
