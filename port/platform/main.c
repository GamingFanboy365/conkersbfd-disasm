/* Start of the port on the GameCube: video, ROM, save, then the game. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <ogc/lwp_watchdog.h>
#include "gc.h"
#include "../include/port.h"

#ifndef BUILD_ID
#define BUILD_ID "?"
#endif
extern void pads_stop(void);
extern void audio_stop(void) __attribute__((weak));

u64 plat_ticks_us(void) { return ticks_to_microsecs(gettime()); }

/* The loader thread is below the game's priority and gets the CPU here. An answer or an interrupt is noticed within 100 us. */
void plat_idle(void)
{
    u64 t = gettime();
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

static void *watch_main(void *arg)
{
    int held = 0;
    for (;;) {
        PADStatus s[4];
        usleep(50000);
        PAD_Read(s);
        if (!s[0].err) meter_buttons(s[0].button);
        u16 want = PAD_BUTTON_B | PAD_BUTTON_X | PAD_BUTTON_START;
        held = !s[0].err && (s[0].button & want) == want ? held + 1 : 0;
        if (!reset_pressed && held < 20) continue;
        for (int i = 0; save_busy() && i < 60; i++) usleep(50000);  /* a save under way: at most 3 s */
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
        title("First start with this ROM file:");
        scr_text(0, 4, C_WHITE, "checking all of it once.");
    }
    u32 s = ticks_to_secs(gettime() - start), mb = done >> 20;
    scr_printf(0, 6, C_CYAN, "%u of 64 MB, %u s, about %u s left   ", (unsigned)mb, (unsigned)s, mb ? (unsigned)(s * (64 - mb) / mb) : 0);
}

static void no_rom(int wrong)
{
    if (wrong) {
        title("This ROM file is damaged or changed.");
        scr_printf(0, 4, C_WHITE, "%s", src_name);
        scr_text(0, 6, C_WHITE, "Its SHA-1 is not that of the US version.");
    } else {
        title("No ROM found.");
        scr_text(0, 5, C_WHITE, "Copy your own US ROM of the game (64 MB,");
        scr_text(0, 6, C_WHITE, ".z64, .v64 or .n64) to the SD card, into");
        scr_text(0, 7, C_WHITE, "the folder conker or beside this program.");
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
    title("Looking for the ROM...");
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

int main(void)
{
    static lwp_t watcher;
    char how[48];
    int e, ask;
    prepare_memory();
    VIDEO_Init();
    PAD_Init();
    crash_init();
    mmu_init();
    /* the pads need a few pictures before they answer. B: progressive, X: 60 Hz, Y: 50 Hz (PAL consoles) */
    for (int i = 0; i < 8; i++) { VIDEO_WaitVSync(); PAD_ScanPads(); }
    ask = PAD_ButtonsHeld(0);
    ask = (ask & PAD_BUTTON_B ? SCR_ASK_PROGRESSIVE : 0) | (ask & PAD_BUTTON_X ? SCR_ASK_60HZ : 0) | (ask & PAD_BUTTON_Y ? SCR_ASK_50HZ : 0);
    scr_video_mode(ask);
    fifty = scr_video_mode(0) == &TVPal576IntDfScale;
    title("Looking for the ROM...");
    SYS_SetResetCallback(reset_irq);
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
