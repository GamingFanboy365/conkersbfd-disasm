/* Where the time of a picture goes. Always counts, one line of text per second; X + Y + Z held shows it on the screen, the
 * same again hides it and writes the last ten minutes to the SD card as CONKERnn.TXT. This is also done without being asked after
 * 2 and after 10 minutes (or at a change of level in the minute after that), when the player leaves the program, and as a part of every crash report.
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
#define SLOW 16
#define PARTS 6
#define LEVEL (*(volatile u32 *)0x800BE9F4)     /* the game's level number */

static char (*text)[LINE];
static u32 text_at;
static volatile int shown, dirty;
static char now[3][120];

static u64 t_draw, t_gx, t_snd, t_idle, t_chip, second_start, draw_start;
static u64 last_present;
static volatile u64 chip_done;
static u32 seconds_played, range[7];
static u32 log_due;     /* the automatic log is written at the next change of level, when the game loads anyway, or at the latest in this second */
typedef struct { u32 second, level, us, part[PARTS]; } Slow;    /* draw, gx, snd, idle, ROM wait, card reads */
static Slow slowest[SLOW];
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

/* for the log: seconds of play, level, picture number. 0 = the game does not run yet */
int meter_place(char *s, int n)
{
    return second_start ? snprintf(s, n, "%us L%X #%u ", (unsigned)seconds_played, (unsigned)LEVEL & 0xFF, (unsigned)meter_pictures) : 0;
}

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
    static u64 card_before;
    unsigned card = (card_cpu_us - card_before) / 1000;
    card_before = card_cpu_us;
    old = rom_stats;
    if (text) {
        snprintf(text[text_at % LOG_SECONDS], LINE, "%4u %2X %3u.%u %3u.%u %3u.%u %3u.%u %3u.%u %3u.%u %3u.%u %3u.%u %3u.%u %2u %2u %3u %4u %4u %4u %4u %u\r\n", (unsigned)count, (unsigned)LEVEL & 0xFF,
                 T(fps), T(ms), T(most), T(game), T(draw), T(gx), T(snd), T(idle), T(chip), (unsigned)over33 % 100, (unsigned)over50 % 100, miss % 1000, wait % 10000, kb % 10000, dev % 10000, card % 10000, late % 1000);
        text_at++;
    }
    seconds_played = count + 1;
    if (seconds_played == 120 || seconds_played == 600) log_due = seconds_played + 60;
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

/* one picture: how it compares, and the 16 slowest in order */
static void picture(u32 us)
{
    static u64 before[PARTS];
    static u32 level;
    static const u16 limit[6] = { 17, 34, 51, 68, 100, 200 };
    u64 sum[PARTS] = { t_draw, t_gx, t_snd, t_idle, rom_stats.wait_us, card_cpu_us };
    Slow p = { seconds_played, LEVEL & 0xFF, us, { 0 } };
    int k = 0;
    if (log_due && (level != p.level || seconds_played >= log_due)) { log_due = 0; meter_save(); }
    level = p.level;
    while (k < 6 && us > limit[k] * 1000u + 500) k++;
    range[k]++;
    for (int i = 0; i < PARTS; i++) {
        u64 d = sum[i] < before[i] ? sum[i] : sum[i] - before[i];       /* the first four start again every second */
        p.part[i] = i < 4 ? ticks_to_microsecs(d) : d;
        before[i] = sum[i];
    }
    for (k = SLOW; k > 0 && slowest[k - 1].us < us; k--) if (k < SLOW) slowest[k] = slowest[k - 1];
    if (k < SLOW) slowest[k] = p;
}

void __wrap_gfx_present(u32 a)
{
    u64 t = gettime();
    __real_gfx_present(a);
    meter_pictures++;
    if (!second_start) { second_start = last_present = t; text = malloc(LINE * LOG_SECONDS); return; }
    u32 us = ticks_to_microsecs(t - last_present);
    last_present = t;
    frames++;
    if (us > longest) longest = us;
    picture(us);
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

/* The whole report as pieces of text: speed, slowest pictures, log. METER_PARTS pieces are enough */
int meter_report(const char **part, int seconds)
{
    static char head[480], slow[SLOW][100];
    int n = 0, k;
    u32 lines = text_at > LOG_SECONDS ? LOG_SECONDS : text_at;
    if ((int)lines > seconds) lines = seconds;
    snprintf(head, sizeof head, "build %s, %u retraces a second, %u s of play, level %X\r\n"
             "pictures: up to 17 ms %u, 34 ms %u, 51 ms %u, 68 ms %u, 100 ms %u, 200 ms %u, longer %u\r\n"
             "ROM: %u waits, %u ms, worst %u ms, %u KB read, CPU time for it %u ms, late for the sound %u\r\n\r\n"
             "slowest pictures, ms: at second, level, all, draw, gx, snd, idle, rom wait, card\r\n",
             build_id, scr_video_mode(0) == &TVPal576IntDfScale ? 50 : 60, (unsigned)seconds_played, (unsigned)LEVEL & 0xFF,
             (unsigned)range[0], (unsigned)range[1], (unsigned)range[2], (unsigned)range[3], (unsigned)range[4], (unsigned)range[5], (unsigned)range[6],
             (unsigned)rom_stats.misses, (unsigned)(rom_stats.wait_us / 1000), (unsigned)(rom_stats.max_wait_us / 1000), (unsigned)rom_stats.device_kb,
             (unsigned)(card_cpu_us / 1000), (unsigned)rom_stats.late_sound);
    part[n++] = head;
    for (k = 0; k < SLOW && slowest[k].us; k++) {
        Slow *p = &slowest[k];
        int at = snprintf(slow[k], sizeof slow[k], "%5u %2X %5u", (unsigned)p->second, (unsigned)p->level, (unsigned)p->us / 1000);
        for (int i = 0; i < PARTS; i++) at += snprintf(slow[k] + at, sizeof slow[k] - at, " %5u", (unsigned)p->part[i] / 1000);
        snprintf(slow[k] + at, sizeof slow[k] - at, "\r\n");
        part[n++] = slow[k];
    }
    n += log_all(part + n);
    part[n++] = "\r\nper picture, in ms; card: CPU time for card reads in this second:\r\n sec lv   fps    all   max   game  draw    gx   snd  idle  chip >33 >50 miss wait   KB  dev card late\r\n";
    if (text) for (u32 i = text_at - lines; i < text_at; i++) part[n++] = text[i % LOG_SECONDS];
    return n;
}

const char *meter_parts[METER_PARTS];
static volatile int by_hand;

/* runs in the ROM loader's thread: nothing else reads the card meanwhile */
static void write_log(void)
{
    char where[48], message[80];
    u64 t = gettime();
    int e = sd_save_text("CONKER", meter_parts, meter_report(meter_parts, LOG_SECONDS), where, sizeof where);
#ifdef TEST_CRASH
    for (int i = 0, n = meter_report(meter_parts, LOG_SECONDS); i < n; i++) SYS_Report("%s", meter_parts[i]);
#endif
    snprintf(message, sizeof message, e ? "Log not saved" : "%s", where);
    if (by_hand) scr_message(message, 5);
    by_hand = 0;
    plat_log("meter: %s, %u ms", message, (unsigned)ticks_to_millisecs(gettime() - t));
}

/* also called when the player leaves the program */
void meter_save(void) { rom_card_job(write_log); }

void meter_buttons(u16 held)
{
    static int before;
    int on = (held & (PAD_BUTTON_X | PAD_BUTTON_Y | PAD_TRIGGER_Z)) == (PAD_BUTTON_X | PAD_BUTTON_Y | PAD_TRIGGER_Z);
    if (on && !before) {
        shown = !shown;
        if (!shown) { by_hand = 1; meter_save(); }
    }
    before = on;
}
