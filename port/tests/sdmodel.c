/* Software model of an SD card on an EXI adapter, for tests in Dolphin, which has no such adapter. Linked with --wrap for the
 * libogc EXI functions; answers on one channel. The card's contents are the file sd.img of the disc image; writes stay in RAM.
 * It speaks SPI mode byte by byte, so libogc's own SD code, libfat and port/platform/sd.c all run unchanged against it. */
#include <string.h>
#include <malloc.h>
#include <ogc/lwp_watchdog.h>
#include "../platform/gc.h"

#ifndef MODEL_CHANNEL
#define MODEL_CHANNEL 1
#endif
int model_sdhc, model_absent;           /* set by the file name sdhc.img; card pulled out */
u32 model_access_us = 420, model_gap_us = 3, model_slow_us = 0, model_slow_every = 97; /* as measured on a console with a 2 GB card; slow_us: now and then a slow one */
u32 model_commands, model_blocks;
int model_dma_ok = 0;                   /* DMA gave wrong data on the console */

static u32 img_at, img_size;
static int cs, ready, speed = 4;
static u8 cmdbuf[6];
static int cmdlen, app;
static u8 outq[1200];                   /* more than one block of 1024 and its checksum */
static int outn, outp;
static int reading, writing;            /* 1 single, 2 multi */
static u32 sector;
static u32 blocklen = 1024;             /* command 16; a 2 GB card may start with 1024. SDHC cards always use 512 */
static u64 busy_until;
static u8 wbuf[515];
static int wn;
static u32 nread;
static int after_block;
static u8 next[1024];

static u16 crc16(const u8 *p, int n)
{
    static u16 table[256];
    u32 c = 0;
    if (!table[1])
        for (int i = 0; i < 256; i++) {
            u32 v = i << 8;
            for (int k = 0; k < 8; k++) v = v & 0x8000 ? v << 1 ^ 0x1021 : v << 1;
            table[i] = v;
        }
    while (n--) c = (c << 8 & 0xFFFF) ^ table[(c >> 8 ^ *p++) & 0xFF];
    return c;
}

/* contents */
#define LINES 32
static u8 cache[LINES][0x8000] __attribute__((aligned(32)));
static u32 tag[LINES], used[LINES], tick;
#define OVER 8192
static struct { u32 s; u8 *d; } over[OVER];
static int overs;

static void find(void)
{
    u32 *f = *(u32 **)0x80000038;
    if (img_size || !f || (u32)f < 0x80000000) return;
    for (u32 i = 1; i < f[2]; i++) {
        const char *n = (char *)(f + 3 * f[2]) + (f[i * 3] & 0xFFFFFF);
        if (!strncmp(n, "sd", 2) && strstr(n, ".img")) { img_at = f[i * 3 + 1]; img_size = f[i * 3 + 2]; model_sdhc = n[2] == 'h'; }
    }
    memset(tag, 0xFF, sizeof tag);
    if (img_size) di_open(20000);
}

static void load(u32 s, u8 *d)
{
    for (int i = 0; i < overs; i++) if (over[i].s == s) { memcpy(d, over[i].d, 512); return; }
    if (s >= img_size / 512) { memset(d, 0, 512); return; }
    u32 t = s >> 6, v = 0;
    for (u32 i = 0; i < LINES; i++) {
        if (tag[i] == t) { v = i; goto have; }
        if (used[i] < used[v]) v = i;
    }
    di_read(cache[v], 0x8000, img_at + t * 0x8000, 5000);
    tag[v] = t;
have:
    used[v] = ++tick;
    memcpy(d, cache[v] + (s & 63) * 512, 512);
}

static void store(u32 s, const u8 *d)
{
    int i;
    for (i = 0; i < overs && over[i].s != s; i++) ;
    if (i == overs) { if (overs == OVER) return; over[overs].s = s; over[overs++].d = memalign(32, 512); }
    memcpy(over[i].d, d, 512);
}

static void push(const void *p, int n) { memcpy(outq + outn, p, n); outn += n; }
static void push1(u8 v) { push(&v, 1); }
static void delay(u32 us) { busy_until = gettime() + microsecs_to_ticks(us); }
static void push_block(const u8 *d, int n)
{
    u16 c = crc16(d, n);
    push1(0xFE); push(d, n); push1(c >> 8); push1(c);
}

static void do_command(void)
{
    u32 c = cmdbuf[0] & 63, arg = (u32)cmdbuf[1] << 24 | cmdbuf[2] << 16 | cmdbuf[3] << 8 | cmdbuf[4];
    u8 r1 = ready ? 0 : 1;
    int was_app = app;
    model_commands++;
    app = 0;
    outn = outp = after_block = 0;
    push1(0xFF);
    switch (c) {
    case 0: blocklen = 1024; ready = 0; reading = writing = 0; push1(1); return;
    case 1: ready = 1; push1(0); return;
    case 8: if (model_sdhc) { push1(r1); push("\0\0\1", 3); push1(arg); } else push1(r1 | 4); return;
    case 55: app = 1; push1(r1); return;
    case 41: if (was_app) { ready = 1; push1(0); } else push1(r1 | 4); return;
    case 58: push1(r1); push1(model_sdhc ? 0xC0 : 0x80); push("\xFF\x80\0", 3); return;
    case 16: if (arg && arg <= 1024) blocklen = arg; push1(r1); return;
    case 59: case 23: push1(r1); return;             /* 23 after 55: number of blocks to erase before a write */
    case 13: push1(r1); push1(0); if (was_app) { u8 z[64] = { 0 }; push_block(z, 64); } return;
    case 51: { u8 z[8] = { 0, 0x25 }; push1(r1); push_block(z, 8); return; }
    case 9: {
        u32 blocks = img_size / 512;
        u8 z[16] = { 0x00, 0x26, 0x00, 0x32, 0x5B, 0x59, 0x80, 0, 0, 0, 0x7F, 0x80, 0x0A, 0x40, 0, 1 };
        if (model_sdhc) { u32 k = blocks / 1024 - 1; z[0] = 0x40; z[1] = 0x0E; z[5] = 0x59; z[6] = 0; z[7] = k >> 16; z[8] = k >> 8; z[9] = k; }
        else { u32 k = blocks / 512 - 1; z[6] |= k >> 10; z[7] = k >> 2; z[8] = k << 6 | 0x2D; z[9] = 0xB0 | 3; z[10] = 0xFF; }
        push1(r1); push_block(z, 16); return; }
    case 10: push1(r1); push_block((const u8 *)"\1MDMODEL\x10\0\0\0\1\1\x42\1", 16); return;
    case 17: case 18: sector = model_sdhc ? arg : arg / 512; reading = c - 16; push1(r1); delay(model_access_us + (++nread % model_slow_every == 0 ? model_slow_us : 0)); load(sector, next); return;
    case 24: case 25: sector = model_sdhc ? arg : arg / 512; writing = c - 23; wn = 0; push1(r1); return;
    case 12: reading = 0; push1(0xFF); push1(0); push("\0\0\0", 3); return;
    default: push1(r1 | 4);
    }
}

int model_gone;                 /* a test sets this: the card is out */
static u8 model_byte(u8 in)
{
    if (model_gone) { ready = 0; return 0xFF; }
    u8 out = 0xFF;
    if (!cs || model_absent) return 0xFF;
    if (outp < outn) out = outq[outp++];
    else if (after_block) { after_block = 0; if (reading == 2) { delay(model_gap_us); load(sector, next); } }
    else if (gettime() < busy_until) out = writing ? 0 : 0xFF;
    else if (reading) {
        u8 *d = next;                   /* read from the disc image beforehand, within the card's own delay */
        sector++;
        model_blocks++;
        outn = outp = 0;
        push_block(d, model_sdhc ? 512 : blocklen);     /* with another length than 512 the reader gets nonsense, as on a console */
        if (reading == 1) reading = 0;
        out = outq[outp++];
        after_block = 1;
    }
    if (writing && !cmdlen) {
        if (wn == 0 && in == 0xFD) { writing = 0; delay(200); }
        else if (wn || in == (writing == 2 ? 0xFC : 0xFE)) {
            wbuf[wn++] = in;
            if (wn == 515) {
                store(sector++, wbuf + 1);
                outn = outp = 0; push1(5); delay(800); wn = 0;
                if (writing == 1) writing = 0;
            }
        }
        if (wn || in == 0xFF) return out;
    }
    if (cmdlen || (in & 0xC0) == 0x40) {
        cmdbuf[cmdlen++] = in;
        if (cmdlen == 6) { cmdlen = 0; do_command(); }
    }
    return out;
}

/* a little less than on the console, which makes up for the time this program itself needs */
static void bus(u32 bytes, u64 from) { u64 e = from + bytes * (speed == 5 ? 1300 : 2430) / 100 / 1 / 1 ; while (gettime() < e) ; }

/* register-level access of port/platform/sd.c */
u32 model_in(int n) { u64 t = gettime(); u32 v = 0; for (int i = 0; i < n; i++) v = v << 8 | model_byte(0xFF); bus(n, t); return v; }
void model_out(u32 v, int n) { u64 t = gettime(); for (int i = 0; i < n; i++) model_byte(v >> (24 - 8 * i)); bus(n, t); }
void model_dma(void *p, u32 n)
{
    u64 t = gettime();
    u8 *u = p;
    for (u32 i = 0; i < n; i++) u[i] = model_byte(model_dma_ok ? 0xFF : 0x40);
    DCFlushRange(p, n);
    bus(n, t);
}

#define WRAP(r, name, args, call, mine) r __real_##name args; r __wrap_##name args { if (chn != MODEL_CHANNEL) return __real_##name call; find(); mine }
WRAP(s32, EXI_ProbeEx, (s32 chn), (chn), return model_absent ? 0 : 1;)
/* running time once a minute: shows how long a test really was, whatever the speed of the emulator */
static void minute(syswd_t w, void *arg)
{
    static int n;
    (void)w, (void)arg;
    SYS_Report("model: %d min\n", ++n);
}
static s32 get_id(u32 *id)
{
    static syswd_t alarm;
    static struct timespec t = {60, 0};
    static int on;
    if (!on++ && SYS_CreateAlarm(&alarm) == 0) SYS_SetPeriodicAlarm(alarm, &t, &t, minute, NULL);
    *id = 0xFFFFFFFF;
    return 1;
}
WRAP(s32, EXI_GetID, (s32 chn, s32 dev, u32 *id), (chn, dev, id), return get_id(id);)
WRAP(s32, EXI_Lock, (s32 chn, s32 dev, EXICallback cb), (chn, dev, cb), return 1;)
WRAP(s32, EXI_LockSync, (s32 chn, s32 dev), (chn, dev), return 1;)
WRAP(s32, EXI_Unlock, (s32 chn), (chn), return 1;)
WRAP(s32, EXI_Select, (s32 chn, s32 dev, s32 f), (chn, dev, f), cs = 1; speed = f; return 1;)
WRAP(s32, EXI_SelectSD, (s32 chn, s32 dev, s32 f), (chn, dev, f), cs = 0; speed = f; return 1;)
WRAP(s32, EXI_Deselect, (s32 chn), (chn), cs = 0; cmdlen = 0; return 1;)
WRAP(s32, EXI_Attach, (s32 chn, EXICallback cb), (chn, cb), return 1;)
WRAP(s32, EXI_Detach, (s32 chn), (chn), return 1;)
WRAP(s32, EXI_GetState, (s32 chn), (chn), return 0;)
WRAP(s32, EXI_ImmEx, (s32 chn, void *data, u32 n, u32 mode), (chn, data, n, mode),
     u8 *p = data; u64 t = gettime(); for (u32 i = 0; i < n; i++) { u8 v = model_byte(mode ? p[i] : 0xFF); if (!mode) p[i] = v; }
     bus(n, t); if (n > 4) { t = gettime(); while (gettime() < t + n * 12) ; } return 1;)
