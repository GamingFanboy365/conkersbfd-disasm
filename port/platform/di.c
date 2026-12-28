/* Disc drive, on the drive interface registers. Every command has a time limit; the caller's thread sleeps while it waits. */
#include <ogc/lwp_watchdog.h>
#include "gc.h"

static volatile u32 *const di = (volatile u32 *)0xCC006000;
enum { STATUS, COVER, CMD0, CMD1, CMD2, ADDRESS, LENGTH, CONTROL, IMMEDIATE };
#define RESET_REG (*(volatile u32 *)0xCC003024)

static int wait_end(u32 ms)
{
    u64 t = gettime();
    int slow = 0;
    while (di[CONTROL] & 1) {
        if (ticks_to_millisecs(gettime() - t) > ms) return -1;
        if (ticks_to_microsecs(gettime() - t) > 300) { LWP_YieldThread(); if (++slow > 50) usleep(200); }
    }
    return 0;
}

/* dma: buffer or 0 for an answer in the immediate register. 0 = done, 1 = the drive reports an error, -1 = no answer */
static int command(u32 c0, u32 c1, u32 c2, void *dma, u32 length, u32 ms)
{
    if (dma) DCInvalidateRange(dma, length);
    di[STATUS] = 0x54;                       /* clear the three interrupt flags, all masked */
    di[CMD0] = c0; di[CMD1] = c1; di[CMD2] = c2;
    di[ADDRESS] = (u32)MEM_VIRTUAL_TO_PHYSICAL(dma ? dma : 0);
    di[LENGTH] = dma ? length : 0;
    di[CONTROL] = dma ? 3 : 1;
    if (wait_end(ms)) return -1;
    if (dma) DCInvalidateRange(dma, length);
    return di[STATUS] & 4 ? 1 : 0;
}

static int error_code(void)
{
    if (command(0xE0000000, 0, 0, 0, 0, 500) < 0) return 0xFFFFFF;
    return di[IMMEDIATE] ? di[IMMEDIATE] : 0xFFFFFE;
}

void di_reset(void)
{
    u32 r = RESET_REG;
    di[STATUS] = 0x2A; di[COVER] = 0;
    RESET_REG = (r & ~4u) | 1;
    usleep(20);
    RESET_REG = r | 5;
    usleep(20);
    di[STATUS] = 0x54;
}

int di_inquiry(void *b) { return command(0x12000000, 0, 0x20, b, 0x20, 1000); }

void di_stop(void)
{
    if (di[CONTROL] & 1) { di[STATUS] = 1; wait_end(100); }     /* break */
    command(0xE3000000, 0, 0, 0, 0, 1000);
}

int di_open(u32 ms)
{
    static u8 id[32] __attribute__((aligned(32)));
    u64 t = gettime();
    int was_reset = 0, e;
    if (di[COVER] & 1) return 0x023A00;
    for (;;) {
        int r = command(0xA8000040, 0, 0x20, id, 0x20, 8000);
        if (r == 0) break;
        e = r < 0 ? 0xFFFFFF : error_code() & 0xFFFFFF;
        if (was_reset && (di[COVER] & 1 || e == 0x023A00)) return 0x023A00;
        if (ticks_to_millisecs(gettime() - t) > ms) return e;
        if (!was_reset) { di_reset(); was_reset = 1; }
        usleep(100000);
    }
    command(0xE4000000, 0, 0, 0, 0, 500);        /* no audio streaming */
    return 0;
}

int di_read(void *b, u32 n, u32 off, u32 ms)
{
    int r = command(0xA8000000, off >> 2, n, b, n, ms);
    if (r < 0) { di[STATUS] = 1; return 0xFFFFFF; }
    return r ? error_code() & 0xFFFFFF : 0;
}
