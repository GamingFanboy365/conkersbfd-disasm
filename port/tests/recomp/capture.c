/* Saves the state at calls of recompiled functions in the running game, for difftest -r. Linked into the test host
 * (port/tests/host) when the code is generated with recomp.py --capture.
 *
 *   CAPTURE         file for the states
 *   CAPTURE_COUNTS  file for the number of calls of each function
 *   CAPTURE_MAX     states per function (default 6), taken at calls 1, 4, 16, 64, ...
 *   CAPTURE_FN      only these functions: hex addresses joined with commas; then every call from CAPTURE_FROM on
 *   CAPTURE_SKIP    file with the numbers (place in abi.json) of functions that are only counted
 *
 * A record: Head, `args` values, page numbers, pages. Only the memory pages that differ from the record before are in it. */
#include "rc.h"
#include "capture.h"
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define RAM ((const u8 *)0x80000000u)
extern u32 rt_boot_vars[8];
void N_inflate_init_fixed(void) __attribute__((weak));
u32 *rc_left;                       /* calls to go before the next rc_enter */
static u32 *due;                    /* the call number of that one */
static u32 max, from, taken[CAPTURE_FNS];
static u32 skip[CAPTURE_FNS / 32];
static const char *only;
static FILE *out;
static u8 *last;

static void __attribute__((constructor)) start(void)
{
    const char *f = getenv("CAPTURE_COUNTS"), *p = getenv("CAPTURE");
    int fd = f ? open(f, O_RDWR | O_CREAT | O_TRUNC, 0666) : -1;
    u32 size = CAPTURE_FNS * 8, i;
    FILE *list;
    if (fd >= 0 && ftruncate(fd, size))
        exit(2);
    rc_left = mmap(0, size, 3, fd >= 0 ? MAP_SHARED : MAP_PRIVATE | MAP_ANONYMOUS, fd, 0);
    due = rc_left + CAPTURE_FNS;
    only = getenv("CAPTURE_FN");
    max = getenv("CAPTURE_MAX") ? atoi(getenv("CAPTURE_MAX")) : 6;
    from = only && getenv("CAPTURE_FROM") ? atoi(getenv("CAPTURE_FROM")) : 1;
    for (i = 0; i < CAPTURE_FNS; i++)
        rc_left[i] = due[i] = from;
    if (getenv("CAPTURE_SKIP") && (list = fopen(getenv("CAPTURE_SKIP"), "r")))
        while (fscanf(list, "%u", &i) == 1)
            skip[i / 32] |= 1u << i % 32;
    if (p) {
        out = fopen(p, "wb");
        last = calloc(1, CAPTURE_RAM);
    }
}

void rc_enter(u32 n, u32 address, u64 registers, const u64 *values)
{
    static u32 pages[CAPTURE_RAM / 4096], tables;
    CaptureHead h;
    u32 i, sp;
    char name[12];
    __asm__("mr %0,14" : "=r"(sp));
    if (N_inflate_init_fixed && !tables) {      /* generated without the runtime's inflate: the boot code makes its tables */
        tables = 1;
        N_inflate_init_fixed();
    }
    h.call = due[n];
    if (skip[n / 32] >> n % 32 & 1) {
        due[n] += 0x40000000;
        rc_left[n] = 0x40000000;
        return;
    }
    if (only) {
        sprintf(name, "%08x", address);
        due[n] += taken[n] + 1 < max && strstr(only, name) ? 1 : 0x40000000;
    } else
        due[n] += taken[n] + 1 < max ? 3 * due[n] : 0x40000000;
    rc_left[n] = due[n] - h.call;
    if (!out || (only && !strstr(only, name)) || taken[n]++ >= max)
        return;
    h.magic = CAPTURE_MAGIC;
    h.address = address;
    h.sp = sp;
    h.registers = registers;
    h.args = __builtin_popcountll(registers);
    memcpy(h.boot, rt_boot_vars, sizeof h.boot);
    h.pages = 0;
    for (i = 3; i < CAPTURE_RAM / 4096; i++)
        if (memcmp(last + 4096 * i, RAM + 4096 * i, 4096)) {
            memcpy(last + 4096 * i, RAM + 4096 * i, 4096);
            pages[h.pages++] = i;
        }
    fwrite(&h, sizeof h, 1, out);
    fwrite(values, 8, h.args, out);
    fwrite(pages, 4, h.pages, out);
    for (i = 0; i < h.pages; i++)
        fwrite(RAM + 4096 * pages[i], 4096, 1, out);
    fflush(out);
}
