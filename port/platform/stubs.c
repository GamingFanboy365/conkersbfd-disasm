/* Empty functions for parts that are left out: make STUBS="gfx audio rt" */
#include "../include/port.h"
#ifdef STUB_GFX
void gfx_init(void) {}
void gfx_run_task(const N64Task *t) { (void)t; }
void gfx_present(u32 a) { (void)a; }
void gfx_sync_to_ram(u32 a, u32 n) { (void)a; (void)n; }
#endif
#ifdef STUB_AUDIO
void audio_init(void) {}
void audio_run_task(const N64Task *t) { (void)t; }
u32 ai_set_frequency(u32 hz) { return hz; }
s32 ai_set_next_buffer(u32 a, u32 n) { (void)a; (void)n; return 0; }
u32 ai_get_length(void) { return 0; }
int ai_is_full(void) { return 0; }
#endif
#ifdef STUB_RT
void rt_boot(void) {}
void rt_run(void) { plat_fatal("built without the game"); }
void rt_wait(volatile int *done) { while (!*done) plat_idle(); }
void rt_vblank(void) {}
#endif
