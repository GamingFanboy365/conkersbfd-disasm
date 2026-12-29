/* Start of the port on the GameCube: video, ROM, save, then the game. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <ogc/lwp_watchdog.h>
#include "gc.h"
#include "bars.h"
#include "../include/port.h"

#include <tuxedo/thread.h>
#ifndef BUILD_ID
#define BUILD_ID "?"
#endif
const char build_id[] = BUILD_ID;
static KThread *main_thread;
extern void audio_stop(void) __attribute__((weak));

u64 plat_ticks_us(void) { return ticks_to_microsecs(gettime()); }

#ifdef TEST_CRASH
static volatile int test_hang;
#endif

/* The loader thread is below the game's priority and gets the CPU here. An answer or an interrupt is noticed within 100 us. */
void plat_idle(void)
{
    u64 t = gettime();
#ifdef TEST_CRASH
    while (test_hang) ;
#endif
    usleep(100);
    meter_idle(gettime() - t);
}

static volatile int game_runs, fifty;
static void retrace(u32 count)
{
    static int part;
    (void)count;
    if (game_runs) {
        rt_vblank();
        if (fifty && ++part == 5) { part = 0; rt_vblank(); }    /* the game's clock is 60 pictures a second */
    }
    scr_draw_message();
    meter_draw();
}

/* --- reset button, or B + X + Start held for a second: end cleanly --- */
static volatile int reset_pressed;
static void reset_irq(u32 irq, void *context) { (void)irq; (void)context; reset_pressed = 1; }

/* Called 20 times a second. The game counts as stopped after 20 s without a new picture (60 s before the first one).
 * Time in which it waits for the ROM does not count, however slow the card is, nor the time while the card is out.
 * One read that gets no answer for 120 s means that the loader itself has stopped. */
static void look_for_hang(void)
{
    static u32 pictures, reads;
    static int quiet, stuck;
    if (!game_runs || rom_waits || pictures != meter_pictures) { pictures = meter_pictures; quiet = stuck = 0; return; }
    if (reads != rom_stats.misses) { reads = rom_stats.misses; stuck = 0; }
    if (rom_reading()) stuck++; else { stuck = 0; quiet++; }
    if (quiet > (pictures ? 20 : 60) * 20 || stuck > 120 * 20) crash_hang(main_thread);
}

static void *watch_main(void *arg)
{
    int held = 0;
    for (;;) {
        usleep(50000);
        u16 buttons = pads_held();
        meter_buttons(buttons);
#ifdef TEST_CRASH       /* L + R + pad down: crash, L + R + pad up: hang; tests the reports */
        if ((buttons & 0x64) == 0x64) *(volatile u32 *)0x50000000 = 1;
        if ((buttons & 0x68) == 0x68) test_hang = 1;
#ifdef SD_MODEL         /* L + R + pad left: a very slow card, 0.4 s per command; L + R + pad right: the card is out for 40 s */
        extern u32 model_access_us;
        extern int model_gone;
        static int out;
        if ((buttons & 0x61) == 0x61 && model_access_us != 400000) { model_access_us = 400000; plat_log("test: slow card"); }
        if ((buttons & 0x62) == 0x62 && !out) { out = model_gone = 1; plat_log("test: card out"); }
        if (out && out < 800 && ++out == 800) { model_gone = 0; plat_log("test: card back"); }
#endif
#endif
        look_for_hang();
        u16 want = PAD_BUTTON_B | PAD_BUTTON_X | PAD_BUTTON_START;
        held = (buttons & want) == want ? held + 1 : 0;
        if (!reset_pressed && held < 20) continue;
        plat_log("main: reset");
        for (int i = 0; save_busy() && i < 160; i++) usleep(50000); /* a save under way: at most 8 s */
        if (!reset_pressed) meter_save();
        for (int i = 0; rom_card_busy() && i < 60; i++) usleep(50000);
        game_runs = 0;
        pads_stop();
        if (audio_stop) audio_stop();
        VIDEO_SetBlack(TRUE);
        VIDEO_Flush();
        VIDEO_WaitVSync();
        VIDEO_WaitVSync();
        if (src_kind == SRC_DISC) di_stop();
        if (reset_pressed) SYS_ResetSystem(SYS_HOTRESET, 0, 0);
        exit(0);        /* back to the loader if it left a return stub, else reset */
    }
    return arg;
}

/* --- start screen --- */
#define START_PICTURE ((void *)0x80200000)      /* N64 memory is free until the game starts */

static void title(const char *what)
{
    scr_open(START_PICTURE, scr_video_mode(0), SCR_BLACK);
    scr_text(0, 0, C_YELLOW, "Conker's Bad Fur Day - GameCube port");
    scr_text(0, 1, C_GREY, "build " BUILD_ID);
    scr_text(0, 3, C_WHITE, what);
}

static void progress(u32 done)
{
    static u64 start;
    if (!done) {
        start = gettime();
        title("New game file on the card. Making sure that it");
        scr_text(0, 4, C_WHITE, "was copied without errors. Only this one time.");
    }
    u32 s = ticks_to_secs(gettime() - start), mb = done >> 20;
    scr_printf(0, 6, C_CYAN, "%u of 64 MB, %u s, about %u s left   ", (unsigned)mb, (unsigned)s, mb ? (unsigned)(s * (64 - mb) / mb) : 0);
}

static void no_rom(int wrong)
{
    if (wrong) {
        title("This file is damaged or changed.");
        scr_printf(0, 4, C_WHITE, "%s", src_name);
        scr_text(0, 6, C_WHITE, "Copy it to the card again.");
    } else {
        title("The game's data was not found.");
        scr_text(0, 4, C_WHITE, "Copy the conker.gcm you have built, or your");
        scr_text(0, 5, C_WHITE, "own US ROM of the game (64 MB, .z64, .v64 or");
        scr_text(0, 6, C_WHITE, ".n64), to the SD card, into the folder conker");
        scr_text(0, 7, C_WHITE, "or beside this program.");
        for (int i = 0; i < 4; i++) scr_text(0, 9 + i, C_RED, src_problem[i]);
    }
    scr_text(0, 14, C_YELLOW, "A: try again    START: exit");
    plat_log(wrong ? "main: wrong ROM" : "main: no ROM");
    for (;;) {
        VIDEO_WaitVSync();
        PAD_ScanPads();
        if (PAD_ButtonsDown(0) & PAD_BUTTON_A) break;
        if (PAD_ButtonsDown(0) & PAD_BUTTON_START) exit(0);
    }
    title("Looking for the game's data...");
}

static void prepare_memory(void)
{
#ifdef PORT_STRICT      /* memory holds anything at power-on: a pattern shows who relies on zeros */
    u32 lo = (u32)SYS_GetArena1Lo() + 31, hi = (u32)SYS_GetArena1Hi();
    for (u32 a = lo & ~31u; a + 4 <= hi; a += 4) *(u32 *)a = 0xBAD0BAD0;
#else
    memset((void *)0x80003100, 0, 0x80400000 - 0x80003100);
#endif
}

/* called by libogc at the start of SYS_Init, before it touches any hardware */
void __SYS_PreInit(void) { bars(5); }
void early_bar(unsigned step) { bars_program(step); }        /* 3 and 4: before and after the processor's set-up, early.S */

extern u32 early_l2;     /* 0: the wait for the L2 cache never ended, ~0: libogc's own start */
static volatile int start_retraces;
static void count_retrace(u32 n) { (void)n; start_retraces++; }

int main(void)
{
    static lwp_t watcher;
    char how[48];
    int e, ask;
    main_thread = KThreadGetSelf();
    bars(6);
    crash_init();
    prepare_memory();
    bars(7);
    VIDEO_Init();
    VIDEO_SetPostRetraceCallback(count_retrace);
    bars(8);
    for (u64 t = gettime(); ticks_to_millisecs(gettime() - t) < 200; ) ;
    if (!start_retraces) { bars(9); for (;;) ; }        /* libogc shows a picture from its interrupt only */
    PAD_Init();
    mmu_init();
    /* the pads need a few pictures before they answer. B: progressive, X: 60 Hz, Y: 50 Hz (PAL consoles) */
    for (int i = 0; i < 8; i++) { VIDEO_WaitVSync(); PAD_ScanPads(); }
    ask = PAD_ButtonsHeld(0);
    ask = (ask & PAD_BUTTON_B ? SCR_ASK_PROGRESSIVE : 0) | (ask & PAD_BUTTON_X ? SCR_ASK_60HZ : 0) | (ask & PAD_BUTTON_Y ? SCR_ASK_50HZ : 0);
    scr_video_mode(ask);
    fifty = scr_video_mode(0) == &TVPal576IntDfScale;
    title("Looking for the game's data...");
    SYS_SetResetCallback(reset_irq);
    plat_log("main: start %s", early_l2 == ~0u ? "by libogc" : early_l2 ? "ok, L2 cache on" : "ok, L2 cache off: its reset did not end");
    plat_log("main: build " BUILD_ID ", %d Hz, %u KB free", fifty ? 50 : 60, (unsigned)(SYS_GetArena1Size() >> 10));
    for (;;) {
        while (src_find()) no_rom(0);
        src_mode_text(how, sizeof how);
        plat_log("main: %s, %s", src_name, how);
        scr_printf(0, 4, C_WHITE, "%-45s", src_name);
        scr_printf(0, 5, C_GREY, "%-45s", how);
        if ((e = rom_start(progress)) == 0) break;
        if (e != -2) plat_fatal("not enough memory for the ROM cache");
        no_rom(1);
    }
    save_start();
    LWP_CreateThread(&watcher, watch_main, NULL, NULL, 16 * 1024, 90);
    gfx_init();
    audio_init();
    VIDEO_SetBlack(TRUE);           /* until the game's first picture; its memory is the start picture's */
    VIDEO_Flush();
    VIDEO_WaitVSync();
    VIDEO_SetPostRetraceCallback(retrace);
    rt_boot();
    game_runs = 1;
    rt_run();
}
