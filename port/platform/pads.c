/* GameCube controllers as N64 controllers.
 *   A, B, Start, D-pad: the same     L or R trigger: Z     Z: R     Y or X: L     C-stick: the four C buttons */
#include <ogc/lwp_watchdog.h>
#include "gc.h"
#include "../include/port.h"

enum { N_A = 0x8000, N_B = 0x4000, N_Z = 0x2000, N_START = 0x1000, N_UP = 0x800, N_DOWN = 0x400, N_LEFT = 0x200, N_RIGHT = 0x100,
       N_L = 0x20, N_R = 0x10, N_CUP = 8, N_CDOWN = 4, N_CLEFT = 2, N_CRIGHT = 1 };

static PadState last[4];
static u8 wants_rumble[4], failed[4];
static u32 motors;
static volatile u16 pad1_buttons;
static volatile u64 pad1_time;

/* Both sticks move in an octagon: corners at (straight, 0) and (corner, corner). A point in it keeps its place relative to
 * the corners. The GameCube values are a little less than most controllers reach, so that the full N64 range is always reached. */
#define GC_STRAIGHT 90.0f
#define GC_CORNER   64.0f
#define N64_STRAIGHT 80.0f
#define N64_CORNER   68.0f
#define DEAD         0.12f

static void stick(int gx, int gy, s8 *ox, s8 *oy)
{
    float x = gx < 0 ? -gx : gx, y = gy < 0 ? -gy : gy, big = x > y ? x : y, small = x > y ? y : x;
    float b = small / GC_CORNER, a = (big - small) / GC_STRAIGHT, m = a + b, k;
    if (m <= DEAD) { *ox = *oy = 0; return; }
    k = ((m > 1 ? 1 : m) - DEAD) / (1 - DEAD) / m;
    a *= k; b *= k;
    big = a * N64_STRAIGHT + b * N64_CORNER + 0.5f;
    small = b * N64_CORNER + 0.5f;
    int ix = x > y ? big : small, iy = x > y ? small : big;
    *ox = gx < 0 ? -ix : ix;
    *oy = gy < 0 ? -iy : iy;
}

/* one axis of the C-stick: on beyond 44, off again below 32, and only if the stick does not point much more the other way */
static u16 c_axis(int v, int other, u16 plus, u16 minus, u16 before)
{
    int a = v < 0 ? -v : v, o = other < 0 ? -other : other;
    u16 bit = v < 0 ? minus : plus;
    return a > (before & bit ? 32 : 44) && a * 2 > o ? bit : 0;
}

void plat_read_pads(PadState out[4])
{
    PADStatus s[4];
    u32 reset = 0;
    motors = PAD_Read(s);
    if (s[0].err != PAD_ERR_TRANSFER) { pad1_buttons = s[0].err ? 0 : s[0].button; pad1_time = gettime(); }
    for (int i = 0; i < 4; i++) {
        PadState *p = &last[i];
        if (s[i].err == PAD_ERR_NO_CONTROLLER) {
            reset |= PAD_CHAN0_BIT >> i;
            *p = (PadState){ 0 };
        } else if (s[i].err == PAD_ERR_NONE) {
            u16 g = s[i].button, n = 0, before = p->buttons;
            if (g & PAD_BUTTON_A) n |= N_A;
            if (g & PAD_BUTTON_B) n |= N_B;
            if (g & PAD_BUTTON_START) n |= N_START;
            if (g & PAD_BUTTON_UP) n |= N_UP;
            if (g & PAD_BUTTON_DOWN) n |= N_DOWN;
            if (g & PAD_BUTTON_LEFT) n |= N_LEFT;
            if (g & PAD_BUTTON_RIGHT) n |= N_RIGHT;
            if (g & PAD_TRIGGER_Z) n |= N_R;
            if (g & (PAD_BUTTON_X | PAD_BUTTON_Y)) n |= N_L;
            /* pressed a third of the way is enough, not only the click at the end */
            if (g & (PAD_TRIGGER_L | PAD_TRIGGER_R) || s[i].triggerL > (before & N_Z ? 50 : 70) || s[i].triggerR > (before & N_Z ? 50 : 70)) n |= N_Z;
            n |= c_axis(s[i].substickX, s[i].substickY, N_CRIGHT, N_CLEFT, before);
            n |= c_axis(s[i].substickY, s[i].substickX, N_CUP, N_CDOWN, before);
            p->buttons = n;
            stick(s[i].stickX, s[i].stickY, &p->stick_x, &p->stick_y);
            p->present = 1;
            p->rumble_present = (motors & PAD_CHAN0_BIT >> i) != 0;
            failed[i] = 0;
        } else if (++failed[i] > 30) *p = (PadState){ 0 };      /* a disturbed transfer: the last state stays valid for a while */
        out[i] = *p;
    }
    if (reset) PAD_Reset(reset);
}

void plat_rumble(int pad, int on)
{
    if (pad < 0 || pad > 3 || wants_rumble[pad] == on || !last[pad].rumble_present) return;
    wants_rumble[pad] = on;
    PAD_ControlMotor(pad, on ? PAD_MOTOR_RUMBLE : PAD_MOTOR_STOP);
}

void pads_stop(void) { for (int i = 0; i < 4; i++) PAD_ControlMotor(i, PAD_MOTOR_STOP_HARD); }

/* Buttons of pad 1 for the reset and meter combinations. Reading twice takes new states away from the game, so this
 * reads itself only when the game has not done so for a while. */
u16 pads_held(void)
{
    PADStatus p[4];
    if (ticks_to_millisecs(gettime() - pad1_time) < 200) return pad1_buttons;
    PAD_Read(p);
    if (p[0].err != PAD_ERR_TRANSFER) pad1_buttons = p[0].err ? 0 : p[0].button;
    return pad1_buttons;
}
