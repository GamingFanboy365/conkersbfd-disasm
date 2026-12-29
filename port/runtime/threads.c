/* N64 threads and message queues.
 *
 * As on the N64, one thread runs at a time and it is always the ready one with the highest priority. The difference:
 * a thread is only interrupted inside an operating system call. Interrupts count what happened, and rt_poll, called by
 * the system functions, passes it on. In the US build the only loop that waits for another thread without a system call
 * is in csp_player_load; it calls alCSPGetState, which is replaced in os.c.
 *
 * OSThread and OSMesgQueue stay in N64 memory in their own layout (cart_read looks into the running thread). A thread has
 * two stacks: the N64 one in N64 memory for the values the recompiled code keeps there, and a native one from here. */
#include <stdio.h>
#include <string.h>
#include "rt.h"

#define THREADS 6
#define GUARD   0x57AC6A4Du
#define STACK_TOTAL (STACK_GAME + STACK_SCHEDULER + STACK_AUDIO + STACK_IDLE)
/* native stack sizes; the numbers that were measured are in port/runtime/README.md */
#define STACK_IDLE      0x2000
#define STACK_GAME      0x10000
#define STACK_SCHEDULER 0x8000      /* also runs gfx_run_task and audio_run_task */
#define STACK_AUDIO     0x4000

typedef struct {
    u32 n64, sp, n64_sp, entry, arg, stamp;
    u8 *stack; u32 size;
    volatile int *wait;
} Thread;

void rt_switch(u32 *save_sp, u32 new_sp);

static u8 stacks[STACK_TOTAL] __attribute__((aligned(32)));
static u32 stacks_used;
static Thread threads[THREADS];
static int thread_count;
static Thread *cur;                 /* running, NULL before rt_run */
static u32 stamp, main_sp;
static struct { u32 mq, msg; } events[EV_COUNT];

#define N64T(a) ((N64Thread *)N64_PTR(a))
#define N64Q(a) ((N64Queue *)N64_PTR(a))

static Thread *find(u32 t)
{
    for (int i = 0; i < thread_count; i++)
        if (threads[i].n64 == t) return &threads[i];
    plat_fatal("thread %08x is not known", (unsigned)t);
}

void rt_threads_init(void)
{
    thread_count = 0; stacks_used = 0; cur = NULL; stamp = 0;
    memset(events, 0, sizeof events);
}

u32 rt_thread_sp(void)  { return cur->n64_sp; }
u32 rt_current_id(void) { return cur ? N64T(cur->n64)->id : 0; }

/* --- stacks --- */
void rt_check_stacks(void)
{
    for (int i = 0; i < thread_count; i++) {
        const u32 *g = (const u32 *)threads[i].stack;
        for (int k = 0; k < 8; k++)
            if (g[k] != GUARD) plat_fatal("native stack of thread %u ran over", (unsigned)N64T(threads[i].n64)->id);
    }
}

void rt_stack_report(void)
{
    for (int i = 0; i < thread_count; i++) {
        const u32 *g = (const u32 *)threads[i].stack;
        u32 n = 0;
        while (n < threads[i].size / 4 && g[n] == GUARD) n++;
        plat_log("stack of thread %u: %u of %u bytes used", (unsigned)N64T(threads[i].n64)->id,
                 (unsigned)(threads[i].size - n * 4), (unsigned)threads[i].size);
        if (&threads[i] == cur || !threads[i].sp) continue;
        const u32 *frame = (const u32 *)(uintptr_t)threads[i].sp;       /* a waiting thread: its call chain */
        char text[160];
        int at = 0;
        for (int k = 0; k < 14; k++) {
            frame = (const u32 *)(uintptr_t)frame[0];
            if (frame < g || frame >= g + threads[i].size / 4) break;
            at += snprintf(text + at, sizeof text - at, " %x", (unsigned)frame[1]);
        }
        text[at] = 0;
        plat_log("  waits at%s", text);
    }
}

/* --- switching --- */
static void thread_body(void)
{
    rc_call(cur->entry, cur->n64_sp, cur->arg, 0, 0, 0);
    N64T(cur->n64)->state = ST_STOPPED;                 /* an N64 thread that returns is destroyed */
    rt_poll();
    plat_fatal("a finished thread was started again");
}

static void prepare(Thread *t)
{
    u32 *top = (u32 *)(t->stack + t->size - 16);
    for (u32 *p = (u32 *)t->stack; p < top + 4; p++) *p = GUARD;
    top[0] = 0; top[1] = (u32)(uintptr_t)thread_body;
    u32 *frame = top - 240 / 4;
    memset(frame, 0, 240);
    frame[0] = (u32)(uintptr_t)top;
    t->sp = (u32)(uintptr_t)frame;
}

/* gives the processor to the ready thread with the highest priority; the running one goes on if none is higher */
static void schedule(void)
{
    Thread *best = NULL;
    if (!cur) return;
    if (N64T(cur->n64)->state == ST_RUNNING) best = cur;
    for (int i = 0; i < thread_count; i++) {
        Thread *t = &threads[i];
        if (t == cur || N64T(t->n64)->state != ST_RUNNABLE) continue;
        if (best) {
            s32 a = N64T(t->n64)->pri, b = N64T(best->n64)->pri;
            if (a < b || (a == b && (best == cur || (s32)(t->stamp - best->stamp) > 0))) continue;
        }
        best = t;
    }
    if (!best) plat_fatal("no thread can run");
    if (best == cur) return;
    Thread *old = cur;
    if (((const u32 *)old->stack)[0] != GUARD || ((const u32 *)old->stack)[7] != GUARD) rt_check_stacks();
    if (N64T(old->n64)->state == ST_RUNNING) { N64T(old->n64)->state = ST_RUNNABLE; old->stamp = ++stamp; }
    N64T(best->n64)->state = ST_RUNNING;
    cur = best;
    W32(N64_RUNNING_THREAD) = best->n64;
    rt_switch(&old->sp, best->sp);
}

static void ready(u32 t)
{
    N64T(t)->state = ST_RUNNABLE;
    N64T(t)->queue = 0;
    find(t)->stamp = ++stamp;
}

/* As the N64's setting: exceptions off, round to nearest, very small results become 0 (bit NI). All N64 threads run on this
 * one thread of the machine and nothing changes the mode later. */
static void set_fpu_mode(void)
{
    union { u64 i; f64 f; } mode = { 4 };
    __asm__ volatile("mtfsf 0xff, %0" : : "f"(mode.f));
}

void rt_run(void)
{
    Thread *t = &threads[0];
    set_fpu_mode();
    cur = t;
    N64T(t->n64)->state = ST_RUNNING;
    W32(N64_RUNNING_THREAD) = t->n64;
    rt_switch(&main_sp, t->sp);
    plat_fatal("rt_run came back");
}

/* wait queues: linked through OSThread.next, highest priority first, 0 at the end */
static void enqueue(u32 *head, u32 t)
{
    while (*head && (s32)N64T(*head)->pri >= (s32)N64T(t)->pri) head = &N64T(*head)->next;
    N64T(t)->next = *head;
    *head = t;
}

static void dequeue(u32 t)
{
    u32 q = N64T(t)->queue;
    if (!q) return;
    for (u32 *p = (u32 *)N64_PTR(q); *p; p = &N64T(*p)->next)
        if (*p == t) { *p = N64T(t)->next; break; }
    N64T(t)->queue = 0;
}

static void block_on(u32 *head)
{
    N64T(cur->n64)->state = ST_WAITING;
    N64T(cur->n64)->queue = (u32)(uintptr_t)head;
    enqueue(head, cur->n64);
    schedule();
}

static int wake(u32 *head)
{
    u32 t = *head;
    if (!t) return 0;
    *head = N64T(t)->next;
    ready(t);
    return 1;
}

int rt_poll(void)
{
    int n = 0;
#ifdef RT_STRICT
    rt_check_stacks();
#endif
    for (int i = 0; i < thread_count; i++)
        if (threads[i].wait && *threads[i].wait) { threads[i].wait = NULL; ready(threads[i].n64); n = 1; }
    n |= rt_timers();
    n |= rt_retrace();
    schedule();
    return n;
}

void rt_wait(volatile int *done)
{
    if (!cur || cur == &threads[0]) { while (!*done) plat_idle(); return; }
    while (!*done) {
        cur->wait = done;
        N64T(cur->n64)->state = ST_WAITING;
        schedule();
    }
}

/* --- thread functions --- */
void hle_osCreateThread(u32 t, u32 id, u32 entry, u32 arg, u32 sp, u32 pri)
{
    Thread *th = NULL;
    for (int i = 0; i < thread_count; i++) if (threads[i].n64 == t) th = &threads[i];
    if (!th) {
        if (thread_count == THREADS) plat_fatal("too many threads");
        th = &threads[thread_count];
        th->size = id == 3 ? STACK_GAME : id == 4 ? STACK_AUDIO : id == 0x14 ? STACK_SCHEDULER : STACK_IDLE;
        if (stacks_used + th->size > sizeof stacks) plat_fatal("no stack left for thread %u", (unsigned)id);
        th->stack = stacks + stacks_used;
        stacks_used += th->size;
        thread_count++;
    } else if (th == cur) plat_fatal("thread %u makes itself again", (unsigned)id);
    th->n64 = t; th->entry = entry; th->arg = arg; th->n64_sp = sp - 0x10; th->wait = NULL;
    prepare(th);
    N64Thread *n = N64T(t);
    n->next = 0; n->pri = pri; n->queue = 0; n->tlnext = 0; n->state = ST_STOPPED; n->flags = 0; n->id = id; n->fp = 0;
}

void hle_osStartThread(u32 t)
{
    if (N64T(t)->state == ST_STOPPED || N64T(t)->state == ST_WAITING) {
        if (N64T(t)->state == ST_WAITING) { dequeue(t); find(t)->wait = NULL; }
        ready(t);
    }
    schedule();
}

void hle_osStopThread(u32 t)
{
    if (!t) t = cur->n64;
    dequeue(t);
    find(t)->wait = NULL;
    N64T(t)->state = ST_STOPPED;
    schedule();
}

void hle_osDestroyThread(u32 t) { hle_osStopThread(t); }

void hle_osSetThreadPri(u32 t, u32 pri)
{
    if (!t) t = cur->n64;
    N64T(t)->pri = pri;
    if (N64T(t)->state == ST_WAITING && N64T(t)->queue) {
        u32 *head = (u32 *)N64_PTR(N64T(t)->queue), q = N64T(t)->queue;
        dequeue(t);
        enqueue(head, t);
        N64T(t)->queue = q;
    }
    rt_poll();
}

u32 hle_osGetThreadPri(u32 t) { return N64T(t ? t : cur->n64)->pri; }

/* --- messages --- */
void hle_osCreateMesgQueue(u32 mq, u32 msg, u32 count)
{
    N64Queue *q = N64Q(mq);
    q->mtqueue = q->fullqueue = 0;
    q->count = q->first = 0;
    q->size = count;
    q->msg = msg;
}

static inline void put(N64Queue *q, u32 msg)
{
    s32 i = q->first + q->count;
    if (i >= q->size) i -= q->size;
    ((u32 *)N64_PTR(q->msg))[i] = msg;
    q->count++;
}

/* also used by the runtime itself before a thread runs */
void rt_post(u32 mq, u32 msg)
{
    static u32 quiet;
    N64Queue *q = N64Q(mq);
    if (!mq) return;
    if (q->count >= q->size) {                          /* the N64 drops it too */
        if (mq != quiet) plat_log("message %08x lost, queue %08x is full", (unsigned)msg, (unsigned)mq);
        quiet = mq;
        return;
    }
    put(q, msg);
    wake(&q->mtqueue);
}

u32 hle_osSendMesg(u32 mq, u32 msg, u32 flag)
{
    N64Queue *q = N64Q(mq);
    rt_poll();
    while (q->count >= q->size) {
        if (!flag) return (u32)-1;
        block_on(&q->fullqueue);
    }
    put(q, msg);
    if (wake(&q->mtqueue)) schedule();
    return 0;
}

u32 hle_osJamMesg(u32 mq, u32 msg, u32 flag)
{
    N64Queue *q = N64Q(mq);
    rt_poll();
    while (q->count >= q->size) {
        if (!flag) return (u32)-1;
        block_on(&q->fullqueue);
    }
    q->first = (q->first ? q->first : q->size) - 1;
    ((u32 *)N64_PTR(q->msg))[q->first] = msg;
    q->count++;
    if (wake(&q->mtqueue)) schedule();
    return 0;
}

u32 hle_osRecvMesg(u32 mq, u32 msg, u32 flag)
{
    N64Queue *q = N64Q(mq);
    rt_poll();
    while (q->count == 0) {
        if (!flag) return (u32)-1;
        block_on(&q->mtqueue);
    }
    if (msg) *(u32 *)N64_PTR(msg) = ((u32 *)N64_PTR(q->msg))[q->first];
    if (++q->first >= q->size) q->first = 0;
    q->count--;
    if (wake(&q->fullqueue)) schedule();
    if (rt_current_id() == 4) W32(N64_AI_LEN) = ai_get_length();    /* audio thread */
    return 0;
}

void hle_osSetEventMesg(u32 event, u32 mq, u32 msg)
{
    if (event < EV_COUNT) { events[event].mq = mq; events[event].msg = msg; }
}

void rt_event(int event) { rt_post(events[event].mq, events[event].msg); }
