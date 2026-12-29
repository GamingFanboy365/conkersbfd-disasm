/* Text screens: 46x26 letters, doubled 5x7 dots so that they stay readable on an interlaced TV. No GX, no interrupts needed. */
#include <stdio.h>
#include <string.h>
#include "gc.h"
#include "font.h"

static u32 *fb;
static int stride, lines, left, top;
static u32 back;

/* Y, Cb, Cr of the colours in gc.h */
static const u8 colours[][3] = { { 235, 128, 128 }, { 150, 128, 128 }, { 190, 70, 70 }, { 130, 90, 220 }, { 215, 40, 140 }, { 190, 160, 60 } };

GXRModeObj *scr_video_mode(int ask)
{
    static GXRModeObj *chosen;
    if (chosen) return chosen;
    u32 tv = VIDEO_GetCurrentTvMode();
    int prog = VIDEO_HaveComponentCable() && (SYS_GetProgressiveScan() || ask & SCR_ASK_PROGRESSIVE);
    int pal60 = !(ask & SCR_ASK_50HZ) && (SYS_GetEuRGB60() || tv == VI_EURGB60 || ask & SCR_ASK_60HZ);
    GXRModeObj *m;
    switch (tv) {
    case VI_PAL:
    case VI_EURGB60: m = prog ? &TVEurgb60Hz480Prog : pal60 ? &TVEurgb60Hz480IntDf : &TVPal576IntDfScale; break;
    case VI_MPAL:    m = prog ? &TVMpal480Prog : &TVMpal480IntDf; break;
    default:         m = prog ? &TVNtsc480Prog : &TVNtsc480IntDf;
    }
    if (ask) chosen = m;
    return m;
}

void scr_attach(void *xfb, GXRModeObj *m)
{
    fb = MEM_K0_TO_K1(xfb);
    stride = VIDEO_PadFramebufferWidth(m->fbWidth) / 2;
    lines = m->xfbHeight;
    /* the picture is drawn past the cache: lines still in it (zeros from the program's start) would overwrite it later */
    DCFlushRange(xfb, stride * lines * 4);
    left = (m->fbWidth - SCR_COLS * 12) / 2 & ~1;
    top = (lines - SCR_ROWS * 16) / 2;
    back = SCR_BLACK;
}

void scr_open(void *xfb, GXRModeObj *m, u32 background)
{
    scr_attach(xfb, m);
    back = background;
    for (int i = 0; i < stride * lines; i++) fb[i] = back;
    VIDEO_Configure(m);
    VIDEO_SetNextFramebuffer(xfb);
    VIDEO_SetBlack(FALSE);
    VIDEO_Flush();
}

void scr_text(int col, int row, int colour, const char *s)
{
    const u8 *c = colours[colour];
    u32 on = (u32)c[0] << 24 | c[1] << 16 | c[0] << 8 | c[2];
    if (!fb || row < 0 || row >= SCR_ROWS) return;
    for (; *s && col < SCR_COLS; s++, col++) {
        const u8 *g = font5x7[*s < 32 || *s > 126 ? 0 : *s - 32];
        u32 *p = fb + (top + row * 16) * stride + (left + col * 12) / 2;
        for (int y = 0; y < 16; y++, p += stride)       /* a dot is 2x2 pixels = one YCbYCr word */
            for (int x = 0; x < 6; x++)
                p[x] = x < 5 && y < 14 && g[x] >> (y / 2) & 1 ? on : back;
    }
}

void scr_printf(int col, int row, int colour, const char *fmt, ...)
{
    char s[96];
    va_list a;
    va_start(a, fmt);
    vsnprintf(s, sizeof s, fmt, a);
    va_end(a);
    scr_text(col, row, colour, s);
}

void scr_wait_frames(int n)
{
    /* the beam position register, so that it also works after a crash */
    while (n--) {
        while (VIDEO_GetCurrentLine() < 100) ;
        while (VIDEO_GetCurrentLine() >= 100) ;
    }
}

/* Text over the running game: written into the picture that has just begun to be shown, far below the beam */
static char note[SCR_COLS + 1];
static volatile int note_frames;

void scr_message(const char *text, int seconds)
{
    u32 level = IRQ_Disable();
    int n = strlen(text), pad = (SCR_COLS - n) / 2;
    memset(note, ' ', SCR_COLS);
    if (pad >= 0) memcpy(note + pad, text, n); else memcpy(note, text, SCR_COLS);
    note_frames = seconds * 60;
    IRQ_Restore(level);
}

int scr_draw_message(void)
{
    if (!note_frames) return 0;
    note_frames--;
    void *xfb = VIDEO_GetCurrentFramebuffer();
    if (!xfb) return 0;
    scr_attach((void *)((u32)MEM_VIRTUAL_TO_PHYSICAL(xfb) | 0x80000000u), scr_video_mode(0));
    scr_text(0, SCR_ROWS - 3, C_YELLOW, note);
    return 1;
}
