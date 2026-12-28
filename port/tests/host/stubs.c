/* Stand-ins for the renderer and the audio part: count tasks, use up sound at the right speed, print the game's state. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "host.h"

#pragma weak host_status
#pragma weak gfx_init
#pragma weak gfx_run_task
#pragma weak gfx_present
#pragma weak gfx_sync_to_ram
#pragma weak audio_init
#pragma weak audio_run_task
#pragma weak ai_set_frequency
#pragma weak ai_set_next_buffer
#pragma weak ai_get_length
#pragma weak ai_is_full

void host_status(void)
{
    printf("[%u] frame %u front end %u level %u audio %u present %u thread %u\n", (unsigned)rt_vblanks, (unsigned)host_tasks[1], W8(0x800E0B94),
           (unsigned)W32(0x800BE9F0), (unsigned)host_tasks[2], (unsigned)host_presents, (unsigned)rt_current_id());
}

void gfx_init(void) {}
void gfx_present(u32 fb) { (void)fb; host_presents++; }
void gfx_sync_to_ram(u32 a, u32 n) { (void)a; (void)n; }

static void dump(u32 task)
{
    char name[300];
    const char *dir = getenv("DUMP_DIR");
    snprintf(name, sizeof name, "%s/task_%u.bin", dir ? dir : ".", (unsigned)host_tasks[1]);
    FILE *f = fopen(name, "wb");
    if (!f) { perror(name); return; }
    /* 4 MB of N64 memory (the first 12 KB as zeros), then the address of the task */
    static const char zero[0x3000];
    fwrite(zero, 1, sizeof zero, f);
    fwrite(N64_PTR(0x80003000), 1, 0x400000 - 0x3000, f);
    fwrite(&task, 4, 1, f);
    fclose(f);
}

void gfx_run_task(const N64Task *t)
{
    static const char *list;
    static u32 load, asked;
    if (!asked) { asked = 1; list = getenv("DUMP"); load = host_env("LOAD_US", 0); }
    host_tasks[1]++;
    if (load) host_advance(load);
    for (const char *s = list; s && *s; s = strchr(s, ',') ? strchr(s, ',') + 1 : NULL)
        if (strtoul(s, NULL, 0) == host_tasks[1]) dump((u32)(uintptr_t)t);
    /* the display list has to end */
    const u32 *d = N64_PHYS(t->data_ptr);
    if (t->data_size < 16 || d[t->data_size / 4 - 2] != 0xDF000000) plat_log("display list %08x, %u bytes, has no end", (unsigned)t->data_ptr, (unsigned)t->data_size);
}

void audio_init(void) {}
void audio_run_task(const N64Task *t) { host_tasks[t->type < 8 ? t->type : 0]++; }

/* sound output: two buffers, played at the set rate */
static u32 rate = 22050, len[2], count;
static u64 started;
static void play(void)
{
    u64 now = plat_ticks_us();
    while (count) {
        u64 us = (u64)len[0] * 250000 / rate;
        if (now - started < us) return;
        started += us; len[0] = len[1]; count--;
    }
}
u32 ai_set_frequency(u32 hz) { rate = hz; return hz; }
s32 ai_set_next_buffer(u32 a, u32 n)
{
    (void)a;
    play();
    if (count == 2) return -1;
    if (!count) started = plat_ticks_us();
    len[count++] = n;
    return 0;
}
u32 ai_get_length(void)
{
    play();
    if (!count) return 0;
    u32 used = (plat_ticks_us() - started) * rate / 250000;
    return used < len[0] ? (len[0] - used) & ~7u : 0;
}
int ai_is_full(void) { play(); return count == 2; }
