/* The GameCube controller in the game: signs in texts, the rumble notice, and the camera on the C-stick. The pictures of the buttons
 * and the two spoken lines with "Z" are changed by port/tools/gcmod.py. */
#include "rc.h"
#include "rt.h"
#include <string.h>

/* fields of the game's records; the runtime is compiled without strict aliasing */
#define LW(a, o)  (*(u32 *)(uintptr_t)((a) + (o)))
#define LHU(a, o) (*(u16 *)(uintptr_t)((a) + (o)))
#define LBU(a, o) (*(u8 *)(uintptr_t)((a) + (o)))
#define LF(a, o)  (*(float *)(uintptr_t)((a) + (o)))

#define SIGN_Z 0xAE             /* the character that is drawn as the Z button */
#define SIGN_L 0xAF
#define TWO_BYTES 0xBC          /* starts a character of the double font: two more bytes follow */

/* The L trigger does what Z did, so the texts show its sign. The string stays changed, which is right: every text says it. */
static const char skip_text[] = "\xAE  Skip cutscene";      /* our own line: here the sign is the Start button */
static void z_to_l(u32 string)
{
    if (string < 0x80000400 || string >= N64_RAM_END || !strcmp(N64_PTR(string), skip_text)) return;
    for (u8 *p = N64_PTR(string); *p; p++) {
        if (*p == SIGN_Z) *p = SIGN_L;
        else if (*p == TWO_BYTES) { if (!p[1] || !p[2]) return; p += 2; }
    }
}
void hook_text_draw_string(u32 a0, u32 x, u32 y, u32 string) { (void)a0; (void)x; (void)y; z_to_l(string); }
void hook_text_measure(u32 string, u32 a1, u32 a2, u32 a3)   { (void)a1; (void)a2; (void)a3; z_to_l(string); }

/* The menu counts down from 0xF0 for "Insert rumble pak" and shows it in full from 0xB4 on. The text is gone (patch.def): at that
 * moment the first player's controller shakes for a third of a second, which shows that it works. */
#define NOTICE_TIME  0x8008FEFCu
#define PLAYER_PAD   0x80084060u
void hook_front_end_state_menu(u32 a0, u32 a1, u32 a2, u32 a3)
{
    static s16 before;
    s16 now = *(s16 *)N64_PTR(NOTICE_TIME);
    (void)a0; (void)a1; (void)a2; (void)a3;
    if (before > 0xB4 && now <= 0xB4 && now > 0) rt_shake(W8(PLAYER_PAD), 333);
    before = now;
}

/* --- camera ------------------------------------------------------------------------------------------------------------
 * The C-stick is the four C buttons, and the camera stays the game's own: left and right turn it, up changes the distance, down puts it
 * behind Conker. A stick can do one thing more than buttons: it turns the camera as fast as it is pushed. */
#define FRAME_TIME    0x800BE9A4u       /* float, 1 = 1/30 s */
#define C_LEFT   2
#define C_RIGHT  1
#define TURN_MOST  10.0f                /* the game's own limit */

static int stick_x(u32 player)
{
    u32 pad = W8(PLAYER_PAD + (player & 3));
    return pad < 4 ? rt_pad(pad)->c_x : 0;
}

/* The function adds half the direction to the speed at +0x6C4 and turns the camera by it. The speed is set here so that its result is
 * the one for the stick, reached in a few frames. */
void hook_camera_turn_by_buttons(u32 c, u32 a1, u32 a2, u32 a3)
{
    u32 held = LW(c, 0x36C);
    int x = stick_x(LBU(c, 0x23D));
    float dt = LF(FRAME_TIME, 0);
    (void)a1; (void)a2; (void)a3;
    if (!x || !(LHU(held, 0) & (C_LEFT | C_RIGHT)) || LW(c, 0x84) & 0x200000 || LW(c, 0x698)) return;
    float want = x / 100.0f, now = LF(c, 0x6C4), k = 0.35f * dt;
    want *= 0.35f + 0.65f * (want < 0 ? -want : want);
    now += (want * TURN_MOST - now) * (k > 1 ? 1 : k);
    LF(c, 0x6C4) = now - (LHU(held, 0) & C_RIGHT ? 0.5f : -0.5f) * dt;
}

/* --- skipping cutscenes -------------------------------------------------------------------------------------------------
 * The game lets a player skip a scene with L once it has been seen. A new game also begins with a long opening before Conker can be played:
 * there Start shows a notice for five seconds, and Start again while it is there goes on to the game. */
#define LEVEL            0x800BE9F0u
#define SCENE(slot)      (0x800C35E8u + (slot))
#define PRESSED          0x800BE710u    /* u16, first player's buttons that went down in this frame */
#define SCENE_TIME(slot) (0x800C35B0u + 4 * (slot))
#define SCENE_END(slot)  (0x800C3640u + 4 * (slot))
#define NO_SKIP          0x800C3C9Cu    /* the scene has the command that forbids it */
#define HAS_NEXT         0x800C3C99u    /* the scene starts another one */
#define FROM_CHAPTERS    0x800D2E40u    /* the game was started from the chapter list: all scenes can be skipped */
#define MENU_LEAVES      0x8008FD84u
#define FRONT_END_STATE  0x800E0B94u    /* 0 = the game */
#define PAUSE_WAIT       0x8008FEECu    /* s8, frames in which Start does not pause */
#define BUTTON_START     0x1000
#define BUTTON_L         0x20
#define START_SIGN       0x800915FCu    /* texture record of the character 0xAE: 16 x 32 for Z, the same number of bytes as 32 x 16 */
#define NOTICE_MS        5000
#define FN_WAS_SEEN      0x1501D2C4u
#define FN_TEXT_PRINTF   0x15042D94u
#define FN_TEXT_COLOR    0x1504332Cu

register u32 n64_sp __asm__("r14");     /* the game's stack pointer, see rc.h */

static u64 notice_until;                /* the notice is shown until then */
static u8 notice_wanted;                /* set by every frame of the opening */

/* The scenes before the first moment of play: the opening titles with the throne, and Conker waking up. */
static int is_opening(u32 level, u32 scene)
{
    return scene == 1 && (level == 24 || level == 41);
}

static int skip_opening(void)
{
    static u8 skipping;                 /* Start was pressed for the scene before this one */
    u64 now = rt_count64();
    int start = LHU(PRESSED, 0) & BUTTON_START;

    *(s8 *)N64_PTR(PAUSE_WAIT) = 40;    /* also for the 30 frames of the fade */
    if (LBU(SCENE(0), 0) == 1 && LW(LEVEL, 0) == 24 && LW(SCENE_TIME(0), 0) < 8) skipping = 0;      /* a new game */
    if (start && now < notice_until) { notice_until = 0; skipping = 1; }
    else if (start) notice_until = now + (u64)NOTICE_MS * 46875;
    notice_wanted = 1;
    if (skipping && LW(LEVEL, 0) == 41) { skipping = 0; return 1; }     /* the last scene of the opening */
    return skipping;
}

/* The fades are over the picture by now, so the notice is also seen on the black of the titles. */
void hook_front_end_draw_overlay(u32 a0, u32 a1, u32 a2, u32 a3)
{
    u32 sp = n64_sp - 0x80;
    (void)a0; (void)a1; (void)a2; (void)a3;
    if (notice_wanted && rt_count64() < notice_until) {
        LW(START_SIGN, 4) = 32;
        LW(START_SIGN, 8) = 16 << 16 | 2;
        rc_call(FN_TEXT_COLOR, sp, 255, 255, 255, 255);
        rc_call(FN_TEXT_PRINTF, sp, 0x94, 0x14, 0x81, (u32)(uintptr_t)skip_text);
    }
    notice_wanted = 0;
}

/* The original's tests, with the opening put before them. */
u32 hle_cutscene_can_skip(u32 slot)
{
    u32 level = LW(LEVEL, 0), pressed = LHU(PRESSED, 0), scene = LBU(SCENE(slot), 0);
    if (level == 0x1D) {
        if (LBU(MENU_LEAVES, 0)) { LBU(MENU_LEAVES, 0) = 0; return 1; }
        return scene == 5;
    }
    if (level == 0x21)
        return pressed & BUTTON_START && rt_boot_vars[3] == 1 && (s32)LW(SCENE_TIME(slot), 0) >= 0x12D;
    if (LBU(FRONT_END_STATE, 0) == 0 && is_opening(level, scene) && skip_opening()) return 1;
    if (!(pressed & BUTTON_L) || LBU(NO_SKIP, 0)) return 0;
    if (LBU(FROM_CHAPTERS, 0)) return 1;
    if (!rc_call(FN_WAS_SEEN, n64_sp - 0x80, level, scene, 0, 0)) return 0;
    return LBU(HAS_NEXT, 0) || (s32)LW(SCENE_TIME(slot), 0) + 30 < (s32)LW(SCENE_END(slot), 0);
}
