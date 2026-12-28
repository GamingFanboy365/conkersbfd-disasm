/* Sound output for the Linux test host: the queue is played by the clock of the host, or written to a file for tests. */
#include "audio_int.h"
#ifndef AUDIO_GC

#define DMA_HZ 48043
void (*ai_host_sink)(const u32 *block, u32 frames);     /* set by a test that wants the sound */
static u64 start_us, blocks_done;

static void run(void)
{
    u64 due = (plat_ticks_us() - start_us) * DMA_HZ / 1000000 / AI_BLOCK;
    while (blocks_done <= due) {
        const u32 *b = ring_next_block();
        if (ai_host_sink) ai_host_sink(b, AI_BLOCK);
        blocks_done++;
    }
}

void ai_hw_flush(const void *p, u32 length) { (void)p; (void)length; }

u32 ai_hw_frames(void)
{
    if (!start_us) return 0;
    run();
    u64 played = (plat_ticks_us() - start_us) * DMA_HZ / 1000000;
    return blocks_done * AI_BLOCK > played ? (u32)(blocks_done * AI_BLOCK - played) : 0;
}

void audio_init(void) { if (!start_us) { ring_init(DMA_HZ); start_us = plat_ticks_us(); blocks_done = 0; } }
void audio_stop(void) { start_us = 0; }

u32 ai_set_frequency(u32 hz)
{
    u32 divider = (48681812 + hz / 2) / hz, real = 48681812 / divider;
    audio_init();
    ring_set_input_rate(real);
    return real;
}

s32 ai_set_next_buffer(u32 n64_addr, u32 length) { return ring_push(N64_PHYS(n64_addr), length / 4); }
u32 ai_get_length(void) { return ring_frames_left() * 4; }
int ai_is_full(void) { return ring_is_full(); }
#endif
