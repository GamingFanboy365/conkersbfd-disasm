/* Sound output on the GameCube: the audio interface reads blocks from memory by DMA at 48 kHz (really 54 MHz / 1124). */
#include "audio_int.h"
#ifdef AUDIO_GC
#include <gccore.h>
#include <math.h>
#include <string.h>

#define DMA_HZ 48043
#define DMA_BYTES (AI_BLOCK * 4)

static int running;

/* The hardware has just started on the block it was given last; it wants the address of the one after it. */
static void dma_callback(void) { AUDIO_InitDMA((u32)ring_next_block(), DMA_BYTES); }

void ai_hw_flush(const void *p, u32 length) { DCFlushRange((void *)p, length); }

u32 ai_hw_frames(void)
{
    if (!running) return 0;
    u32 left = AUDIO_GetDMABytesLeft() / 4;         /* of the block that plays; the next one is already handed over */
    return left + AI_BLOCK;
}

void audio_init(void)
{
    if (running) return;
    AUDIO_Init(NULL);
    AUDIO_SetDSPSampleRate(AI_SAMPLERATE_48KHZ);
    ring_init(DMA_HZ);
    AUDIO_RegisterDMACallback(dma_callback);
    /* The DMA runs from here on and plays silence, so there is no click when the first sound comes. */
    AUDIO_InitDMA((u32)ring_next_block(), DMA_BYTES);
    AUDIO_StartDMA();
    running = 1;
}

void audio_stop(void)
{
    if (!running) return;
    AUDIO_StopDMA();
    AUDIO_RegisterDMACallback(NULL);
    running = 0;
}

/* As osAiSetFrequency: the N64 divides its 48,681,812 Hz video clock by a whole number. */
u32 ai_set_frequency(u32 hz)
{
    u32 divider = (48681812 + hz / 2) / hz, real = 48681812 / divider;
    audio_init();
    ring_set_input_rate(real);
    return real;
}

/* Runs on the audio thread, so it can write to the log; the interrupt only counts. */
s32 ai_set_next_buffer(u32 n64_addr, u32 length)
{
    static u32 seen;
    static u64 last;
    const u64 now = plat_ticks_us();
    if (ring_underruns != seen) {
        seen = ring_underruns;
        if (seen <= 40) plat_log("audio: ran dry (%u), %u ms since the last buffer", (unsigned)seen, (unsigned)((now - last) / 1000));
    }
    last = now;
    return ring_push(N64_PHYS(n64_addr), length / 4);
}
u32 ai_get_length(void) { return ring_frames_left() * 4; }
int ai_is_full(void) { return ring_is_full(); }

/* Left 440 Hz, right 660 Hz, then both, one second each, as if the game had made them at 22,047 Hz */
void audio_hwtest(void)
{
    static s16 pcm[736 * 2];
    f32 a = 0, b = 0;
    const int was_running = running;
    ai_set_frequency(22050);
    for (int n = 0; n < 90; n++) {
        for (int i = 0; i < 736; i++) {
            /* Each part starts and ends softly, so any click that is heard is a fault. */
            const f32 at = (f32)(n % 30 * 736 + i) / (30 * 736), edge = at < 0.05f ? at * 20 : at > 0.95f ? (1 - at) * 20 : 1;
            a += 440.0f / 22047.0f; b += 660.0f / 22047.0f;
            if (a >= 1) a -= 1;
            if (b >= 1) b -= 1;
            pcm[i * 2] = n < 30 || n >= 60 ? (s16)(6000 * edge * sinf(6.2831853f * a)) : 0;
            pcm[i * 2 + 1] = n >= 30 ? (s16)(6000 * edge * sinf(6.2831853f * b)) : 0;
        }
        while (ring_frames_left() > 248) VIDEO_WaitVSync();
        ring_push(pcm, 736);
    }
    while (ring_frames_left() > 0) VIDEO_WaitVSync();
    for (int i = 0; i < 8; i++) VIDEO_WaitVSync();  /* the reserve plays, then the fade to silence */
    if (!was_running) audio_stop();
}
#endif
