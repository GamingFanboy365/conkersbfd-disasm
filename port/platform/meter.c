/* Where the time of a picture goes. Always counts, one line of text per second; X + Y + Z held shows it on the screen, the
 * same again hides it and writes the last ten minutes to the SD card as CONKSPnn.TXT.
 * The functions of the other parts are timed from outside, through the linker's --wrap.
 *   game  everything of the CPU that is not one of the others (interrupts and the ROM loader's CPU time count where they happen)
 *   draw  renderer on the CPU      gx  waiting for the graphics chip      snd  sound microcode      idle  nothing to do
 *   rom   time in which the game's threads waited for the ROM; it overlaps with the others */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ogc/lwp_watchdog.h>
#include "gc.h"
#include "../include/port.h"

#define LINE 160
#define LINES 600
#define LEVEL (*(volatile u32 *)0x800BE9F4)     /* the game's level number */

static char (*text)[LINE];
static u32 text_at;
static volatile int shown, dirty;
static char now[3][120];

static u64 t_draw, t_gx, t_snd, t_idle, t_chip, second_start, draw_start;
static u64 last_present;
static volatile u64 chip_done;
static u32 frames, longest, over33, over50;
static GXDrawDoneCallback real_done;

extern void __real_gfx_run_task(const N64Task *t);
extern void __real_audio_run_task(const N64Task *t);
extern void __real_gfx_present(u32 a);
extern GXDrawDoneCallback __real_GX_SetDrawDoneCallback(GXDrawDoneCallback cb);

static void done(void)
{
    chip_done = gettime();
    if (draw_start) t_chip += chip_done - draw_start;
    if (real_done) real_done();
}
GXDrawDoneCallback __wrap_GX_SetDrawDoneCallback(GXDrawDoneCallback cb)
{
    GXDrawDoneCallback old = real_done;
    real_done = cb;
    __real_GX_SetDrawDoneCallback(done);
    return old;
}

void __wrap_gfx_run_task(const N64Task *t)
{
    u64 a = gettime(), b, wait = 0;
    __real_gfx_run_task(t);
    b = gettime();
    if (chip_done > a && chip_done < b) wait = chip_done - a;   /* it begins with waiting for the picture before */
    t_gx += wait;
    t_draw += b - a - wait;
    draw_start = a + wait;
}

void __wrap_audio_run_task(const N64Task *t)
{
    u64 a = gettime();
    __real_audio_run_task(t);
    t_snd += gettime() - a;
}

volatile u32 meter_pictures;

void meter_idle(u64 ticks) { t_idle += ticks; }

static unsigned tenths(u64 ticks) { return frames ? (unsigned)(ticks_to_microsecs(ticks) / 100 / frames) : 0; }
#define T(x) (x) / 10, (x) % 10

static void second(u64 t)
{
    static RomStats old;
    static u32 count;
    u64 all = t - second_start, busy = t_draw + t_gx + t_snd + t_idle;
    unsigned fps = (unsigned)(frames * 10000ull / ticks_to_millisecs(all));
    unsigned ms = tenths(all), game = tenths(all > busy ? all - busy : 0), draw = tenths(t_draw), gx = tenths(t_gx), snd = tenths(t_snd),
             idle = tenths(t_idle), chip = tenths(t_chip), most = longest / 100;
    unsigned miss = rom_stats.misses - old.misses, wait = (rom_stats.wait_us - old.wait_us) / 1000, kb = rom_stats.device_kb - old.device_kb,
             late = rom_stats.late_sound - old.late_sound, dev = (rom_stats.device_us - old.device_us) / 1000;
    old = rom_stats;
    if (text) {
        snprintf(text[text_at % LINES], LINE, "%4u %2X %3u.%u %3u.%u %3u.%u %3u.%u %3u.%u %3u.%u %3u.%u %3u.%u %3u.%u %2u %2u %3u %4u %4u %4u %u\r\n", (unsigned)count, (unsigned)LEVEL & 0xFF,
                 T(fps), T(ms), T(most), T(game), T(draw), T(gx), T(snd), T(idle), T(chip), (unsigned)over33 % 100, (unsigned)over50 % 100, miss % 1000, wait % 10000, kb % 10000, dev % 10000, late % 1000);
        text_at++;
    }
    u32 level = IRQ_Disable();
    snprintf(now[0], sizeof now[0], "fps %u.%u  ms %u.%u max %u.%u  level %X  ", T(fps), T(ms), T(most), (unsigned)LEVEL & 0xFF);
    snprintf(now[1], sizeof now[1], "game %u.%u draw %u.%u gx %u.%u snd %u.%u    ", T(game), T(draw), T(gx), T(snd));
    snprintf(now[2], sizeof now[2], "idle %u.%u chip %u.%u rom %ums %uKB late %u   ", T(idle), T(chip), wait, kb, late);
    dirty = 1;
    IRQ_Restore(level);
    count++;
    frames = longest = over33 = over50 = 0;
    t_draw = t_gx = t_snd = t_idle = t_chip = 0;
    second_start = t;
}

void __wrap_gfx_present(u32 a)
{
    u64 t = gettime();
    __real_gfx_present(a);
    meter_pictures++;
    if (!second_start) { second_start = last_present = t; text = malloc(LINE * LINES); return; }
    u32 us = ticks_to_microsecs(t - last_present);
    last_present = t;
    frames++;
    if (us > longest) longest = us;
    if (us > 34500) over33++;       /* later than the second picture change: slower than 30 a second */
    if (us > 51000) over50++;
    if (ticks_to_millisecs(t - second_start) >= 1000) second(t);
}

/* at every retrace, after the message */
void meter_draw(void)
{
    if (!shown) return;
    void *xfb = VIDEO_GetCurrentFramebuffer();
    if (!xfb) return;
    scr_attach((void *)((u32)MEM_VIRTUAL_TO_PHYSICAL(xfb) | 0x80000000u), scr_video_mode(0));
    for (int i = 0; i < 3; i++) scr_text(0, i, C_GREEN, now[i]);
}

/* runs in the ROM loader's thread: nothing else reads the card meanwhile */
static void write_log(void)
{
    static const char *part[LINES + 3];
    char where[48], message[80];
    u32 n = 0, from = text_at > LINES ? text_at - LINES : 0;
    static char head[80];
    snprintf(head, sizeof head, "build %s, %u retraces a second\r\n", build_id, scr_video_mode(0) == &TVPal576IntDfScale ? 50 : 60);
    part[n++] = head;
    part[n++] = "per picture, in ms:\r\n sec lv   fps    all   max   game  draw    gx   snd  idle  chip >33 >50 miss wait   KB  dev late\r\n";
    for (u32 i = from; i < text_at; i++) part[n++] = text[i % LINES];
    int e = sd_save_text("CONKSP", part, n, where, sizeof where);
    snprintf(message, sizeof message, e ? "Speed log not saved" : "%s", where);
    scr_message(message, 5);
    plat_log("meter: %s", message);
}

void meter_buttons(u16 held)
{
    static int before;
    int on = (held & (PAD_BUTTON_X | PAD_BUTTON_Y | PAD_TRIGGER_Z)) == (PAD_BUTTON_X | PAD_BUTTON_Y | PAD_TRIGGER_Z);
    if (on && !before) {
        shown = !shown;
        if (!shown && text) rom_card_job(write_log);
    }
    before = on;
}
