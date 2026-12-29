/* Saves to the memory card in slot A, reads back, and shows the pads as the game sees them. */
#include <string.h>
#include "../platform/gc.h"
#include "../include/port.h"
static u32 xfb[640 * 576 / 2] __attribute__((aligned(32)));
static void retrace(u32 n) { (void)n; scr_draw_message(); }
void rt_wait(volatile int *done) { while (!*done) usleep(100); }
int main(void)
{
    PadState p[4], old = { 0 };
    VIDEO_Init(); PAD_Init(); crash_init();
    scr_open(xfb, scr_video_mode(0), SCR_BLACK);
    VIDEO_SetPostRetraceCallback(retrace);
    save_start();
    plat_log("eeprom starts with %02X %02X %02X", plat_eeprom[0], plat_eeprom[1], plat_eeprom[2047]);
    for (int i = 0; i < 3; i++) {
        for (int k = 0; k < 2048; k++) plat_eeprom[k] = plat_eeprom[k] == 0xFF ? k : plat_eeprom[k] + 1;
        plat_save_eeprom();
        usleep(100000);
        while (save_busy()) usleep(10000);
        /* the first time without a file it asks: wait for X + Y + up */
        for (int k = 0; k < 100 && !i; k++) { usleep(50000); save_buttons(pads_held()); }
        while (save_busy()) usleep(10000);
    }
    plat_log("SAVES DONE");
    for (int f = 0; f < 900; f++) {
        VIDEO_WaitVSync();
        plat_read_pads(p);
        if (memcmp(&p[0], &old, sizeof old)) plat_log("%04X %4d %4d present %d%d%d%d rumble %d", p[0].buttons, p[0].stick_x, p[0].stick_y, p[0].present, p[1].present, p[2].present, p[3].present, p[0].rumble_present);
        old = p[0];
        if (f == 100) plat_rumble(0, 1);
        if (f == 160) plat_rumble(0, 0);
    }
    plat_log("ALL DONE");
    for (;;) VIDEO_WaitVSync();
}
