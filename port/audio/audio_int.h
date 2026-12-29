/* Internal interface of port/audio. */
#ifndef AUDIO_INT_H
#define AUDIO_INT_H
#include "../include/port.h"

#if (defined(GEKKO) || defined(__gamecube__)) && !defined(AUDIO_GC)
#define AUDIO_GC 1                /* GameCube compiler: paired singles and libogc */
#endif

#define SUBFRAME 184              /* samples per channel in one pass of a command list */

static inline s32 sat16(s32 v)
{
    if ((s16)v != v) v = (v >> 31) ^ 0x7FFF;
    return v;
}

/* Volume parameters set by command 9, in the order of the voice state's last 16 bytes */
typedef struct {
    s16 target_l, rate_l; u16 rate_l_frac;
    s16 target_r, rate_r; u16 rate_r_frac;
    s16 dry, wet;
} EnvParam;

/* audio_fast.c: used with AUDIO_FAST, which the GameCube build sets. Without it all results are exact. */
#if defined(AUDIO_GC) && !defined(AUDIO_EXACT)
#undef AUDIO_FAST
#define AUDIO_FAST 1
#elif defined(AUDIO_EXACT)
#undef AUDIO_FAST
#endif
void audio_ps_begin(u32 *save);
void audio_ps_end(const u32 *save);
void fast_env(const s16 *s, s16 *bus, s64 left, s64 right, s32 rate_l, s32 rate_r, const EnvParam *p, const s16 *ramp);
void fast_mix(s16 *d, const s16 *s, s32 gain);
u32  fast_resample(s16 *out, const s16 *in, const s16 *table, u32 pos, u32 step);
void fast_adpcm(s16 *out, const u8 *in, const s16 *book, int frames);     /* GameCube only, like the next */
s32  ps_one_pole(s16 *p, const s16 *factors, s32 y, int groups);
void fast_window(s32 *out, const s16 *bank, const s16 *window, u32 col);

/* mp3_synth.c: tables = the microcode's data segment + 0x2C0, state = 0x440 bytes, block = 8-byte head and 18 x 32
 * sub-band samples, replaced by 576 output samples. */
void mp3_synth(const u8 *tables, s16 *state, s16 *block, u32 offset);

/* ai_ring.c: resampler and queue between the game's rate and the DMA rate */
#define AI_BLOCK 240              /* frames in a DMA block: 5 ms at 48 kHz, 960 bytes, a multiple of 32 */
#define AI_BLOCKS 32              /* 30 KB. Two are in the hands of the hardware, one is being filled. */
#define AI_RESERVE 1060           /* frames of the game's rate that are always kept back: 48 ms */
#define AI_NORMAL 124             /* frames above the reserve at a push when all runs evenly; the game's limit is 249 */
void ring_init(u32 out_hz);                         /* clears everything; the caller has the DMA stopped */
void ring_set_input_rate(u32 hz);
int  ring_push(const s16 *stereo, u32 frames);      /* 0 when queued, -1 when there is no room */
int  ring_is_full(void);
u32  ring_frames_left(void);                        /* sound left without the reserve, in frames of the game's rate */
/* The next block for the hardware. Called by the DMA interrupt: integer code only, never waits. */
const u32 *ring_next_block(void);
extern volatile u32 ring_underruns;

/* ai_gc.c or ai_host.c */
u32  ai_hw_frames(void);                            /* frames the hardware still has to play */
void ai_hw_flush(const void *p, u32 length);        /* makes a block visible to the DMA */
void audio_stop(void);                              /* stops the DMA, for a return to the loader */
void audio_hwtest(void);                            /* plays test tones through the whole output path; needs no game data */
#endif
