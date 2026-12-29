/* N64 system functions: time, cartridge, RSP tasks, video, sound output, controllers, EEPROM. */
#include <string.h>
#include "rt.h"

#define P32(a) ((u32 *)N64_PTR(a))

/* --- time: the N64 counts at 46.875 MHz, 375 steps in 8 microseconds --- */
u64 rt_count64(void) { return plat_ticks_us() * 375 / 8; }

u32 hle_osGetCount(void)
{
    static u32 n;                   /* the game takes random numbers from the low bits, and microseconds are coarse */
    n = n * 5 + 3;
    return (u32)rt_count64() + (n >> 8 & 31);
}
u64 hle_osGetTime(void) { return rt_count64(); }

#define TIMERS 8
static struct { u64 due, interval; u32 n64, mq, msg; } timers[TIMERS];
static int timer_count;

int rt_timers(void)
{
    int sent = 0;
    if (!timer_count) return 0;
    u64 now = rt_count64();
    for (int i = 0; i < timer_count; i++) {
        if (timers[i].due > now) continue;
        u32 mq = timers[i].mq, msg = timers[i].msg;
        if (timers[i].interval) timers[i].due = now + timers[i].interval;
        else { timers[i] = timers[--timer_count]; i--; }
        rt_post(mq, msg);
        sent = 1;
    }
    return sent;
}

u32 hle_osSetTimer(u32 t, u64 countdown, u64 interval, u32 mq, u32 msg)
{
    int i;
    for (i = 0; i < timer_count; i++) if (timers[i].n64 == t) break;
    if (i == TIMERS) plat_fatal("too many timers");
    if (i == timer_count) timer_count++;
    timers[i].n64 = t; timers[i].mq = mq; timers[i].msg = msg; timers[i].interval = interval;
    timers[i].due = rt_count64() + (countdown ? countdown : interval);
    return 0;
}

/* --- cartridge --- */
u32 hle_osPiStartDma(u32 mb, u32 pri, u32 write, u32 rom, u32 ram, u32 size, u32 mq)
{
    (void)pri;
    if (write) plat_fatal("write to the cartridge");
    u32 *m = P32(mb);               /* OSIoMesg: type and priority, reply queue, memory, cartridge, size */
    m[0] = 11u << 16; m[1] = mq; m[2] = ram; m[3] = rom; m[4] = size;
    if (size) rom_read(rom & 0x0FFFFFFE, N64_PHYS(ram), (size + 1) & ~1u);
    return hle_osSendMesg(mq, mb, 0);
}
u32 hle_osPiRawStartDma(u32 write, u32 rom, u32 ram, u32 size)
{
    if (write) plat_fatal("write to the cartridge");
    rom_read(rom & 0x0FFFFFFE, N64_PHYS(ram), size);
    return 0;
}
u32 hle_osEPiRawStartDma(u32 handle, u32 write, u32 rom, u32 ram, u32 size)
{
    (void)handle;
    return hle_osPiRawStartDma(write, rom, ram, size);
}

static u32 rom_word(u32 rom)
{
    static u32 word[8] __attribute__((aligned(32)));
    rom &= 0x0FFFFFFC;
    if (rom < 0x1000) return W32(N64_ROM_HEAD + rom);
    rom_read(rom, word, 4);
    return word[0];
}
u32 hle_osPiRawReadIo(u32 rom, u32 out) { *P32(out) = rom_word(rom); return 0; }
u32 hle_osPiReadIo(u32 rom, u32 out)    { *P32(out) = rom_word(rom); return 0; }

void hle_cart_read_small(u32 rom, u32 ram, u32 size)
{
    if (size) rom_read(rom & 0x0FFFFFFE, N64_PHYS(ram), (size + 1) & ~1u);
}

/* --- RSP: a task runs to its end inside osSpTaskStartGo, so there is nothing to yield --- */
static u32 task;
void hle_osSpTaskLoad(u32 t) { task = t; }
void hle_osSpTaskStartGo(u32 t)
{
    const N64Task *k = N64_PTR(t);
    if (t != task) plat_fatal("RSP task %08x was not loaded", (unsigned)t);
    if (k->type == 1) { gfx_run_task(k); rt_event(EV_DP); }
    else audio_run_task(k);
    rt_event(EV_SP);
}

/* --- video --- */
volatile u32 rt_vblanks;            /* written by rt_vblank only */
static u32 vblanks_seen, vi_now, vi_next, vi_queue, vi_msg, vi_every, vi_left;
static int eeprom_wait;

void rt_vblank(void) { rt_vblanks++; }

int rt_retrace(void)
{
    u32 missed = rt_vblanks - vblanks_seen;
    if (!missed) return 0;
    if (missed > 8) vblanks_seen = rt_vblanks - 8;  /* after a long wait for the disc the game need not catch up */
    const N64Queue *q = N64_PTR(vi_queue);
    if (vi_queue && q->size > 4 && q->count + 3 >= q->size) return 0;  /* leave room for the SP and DP messages */
    vblanks_seen++;
    vi_now = vi_next;
    if (eeprom_wait && --eeprom_wait == 0) plat_save_eeprom();
    if (vi_queue && --vi_left == 0) { vi_left = vi_every; rt_post(vi_queue, vi_msg); }
    return 1;
}

void hle_osCreateViManager(u32 pri) { (void)pri; vblanks_seen = rt_vblanks; }
void hle_osViSetEvent(u32 mq, u32 msg, u32 every) { vi_queue = mq; vi_msg = msg; vi_every = vi_left = every ? every : 1; }
void hle_osViSwapBuffer(u32 fb) { vi_next = fb; gfx_present(fb); }
u32  hle_osViGetCurrentFramebuffer(void) { return vi_now; }
u32  hle_osViGetNextFramebuffer(void)    { return vi_next; }

/* --- sound output --- */
u32 hle_osAiSetFrequency(u32 hz) { return ai_set_frequency(hz); }
u32 hle_osAiSetNextBuffer(u32 a, u32 n) { return (u32)ai_set_next_buffer((a & 0x1FFFFFFF) | 0x80000000, n); }
u32 hle_osAiGetStatus(void) { return ai_is_full() ? 0x80000001u : 0; }

/* csp_player_load waits in a loop for the audio thread to stop a player, up to two million times */
u32 hle_alCSPGetState(u32 player)
{
    u32 state = *P32(player + 0x2C);
    if (state && !rt_poll()) plat_idle();
    return *P32(player + 0x2C);
}

/* --- controllers --- */
static PadState pads[4];

u32 hle_osContInit(u32 mq, u32 bits, u32 status)
{
    u8 present = 0, *s = N64_PTR(status);
    (void)mq;
    plat_read_pads(pads);
    for (int i = 0; i < 4; i++, s += 4) {
        int on = pads[i].present;
        s[0] = 0; s[1] = on ? 5 : 0;                /* type: standard controller */
        s[2] = on && pads[i].rumble_present;        /* status: something is plugged in */
        s[3] = on ? 0 : 8;                          /* error: no answer */
        if (on) present |= 1 << i;
    }
    W8(bits) = present;
    hle_osCreateMesgQueue(N64_EEPROM_QUEUE, N64_EEPROM_MESG, 1);
    return 0;
}
PadState *rt_pad(u32 pad) { return &pads[pad & 3]; }

static u64 shake_end;
static int shake_pad;
void rt_shake(u32 pad, u32 ms)
{
    if (pad > 3) return;
    shake_pad = pad;
    shake_end = rt_count64() + (u64)ms * 46875;
    plat_rumble(pad, 1);
}

u32 hle_osContStartReadData(u32 mq)
{
    (void)mq;
    plat_read_pads(pads);
    if (shake_end && rt_count64() >= shake_end) { shake_end = 0; plat_rumble(shake_pad, 0); }
    rt_event(EV_SI);
    return 0;
}
void hle_osContGetReadData(u32 out)
{
    u8 *p = N64_PTR(out);
    for (int i = 0; i < 4; i++, p += 6) {
        p[4] = pads[i].present ? 0 : 8;
        if (!pads[i].present) continue;             /* like the original: the rest is left alone */
        p[0] = pads[i].buttons >> 8; p[1] = pads[i].buttons;
        p[2] = pads[i].stick_x; p[3] = pads[i].stick_y;
    }
}

/* OSPfs: status, queue, channel. A controller that can rumble looks like one with a rumble pak: not a memory pak. */
u32 hle_osPfsInitPak(u32 mq, u32 pfs, u32 ch)
{
    P32(pfs)[0] = 0; P32(pfs)[1] = mq; P32(pfs)[2] = ch;
    return ch < 4 && pads[ch].rumble_present ? 11 : 1;
}
u32 hle_osMotorInit(u32 mq, u32 pfs, u32 ch)
{
    P32(pfs)[0] = 0; P32(pfs)[1] = mq; P32(pfs)[2] = ch;
    return ch < 4 && pads[ch].rumble_present ? 0 : 11;
}
u32 hle_osMotorStart(u32 pfs) { if (P32(pfs)[2] < 4) plat_rumble(P32(pfs)[2], 1); return 0; }
u32 hle_osMotorStop(u32 pfs)  { if (P32(pfs)[2] < 4) plat_rumble(P32(pfs)[2], 0); return 0; }

/* --- EEPROM: 256 blocks of 8 bytes, written back half a second after the last change --- */
u32 hle_osEepromProbe(u32 mq) { (void)mq; return 2; }
u32 hle_osEepromRead(u32 mq, u32 block, u32 out)
{
    (void)mq;
    memcpy(N64_PTR(out), plat_eeprom + (block & 255) * 8, 8);
    return 0;
}
u32 hle_osEepromWrite(u32 mq, u32 block, u32 in)
{
    (void)mq;
    memcpy(plat_eeprom + (block & 255) * 8, N64_PTR(in), 8);
    eeprom_wait = 30;
    return 0;
}

/* --- addresses --- */
u32 hle_osVirtualToPhysical(u32 a) { return a & 0x1FFFFFFF; }
u32 hle___osProbeTLB(u32 a)        { return a & 0x1FFFFFFF; }
