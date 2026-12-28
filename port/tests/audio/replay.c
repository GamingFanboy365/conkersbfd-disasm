/* Replays captured audio tasks and compares every byte the microcode wrote. Runs on Linux for PowerPC; N64 memory is mapped at
 * its own address.
 *
 * Capture, big-endian words, for each task: 'TASK', number, the 64-byte OSTask; then records 'R' << 24 | length, address, data
 * for memory the task read before writing it, 'W' << 24 | length, address, data for what it wrote; then 'END ', a count. */
#include "../../audio/audio_int.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

static u8 known[0x400000];
static u8 *cap; static size_t cap_size, cap_pos;
static u32 get(void) { u32 v; memcpy(&v, cap + cap_pos, 4); cap_pos += 4; return v; }

int main(int argc, char **argv)
{
    int repeat = 1, quiet = 0; const char *file = NULL, *pcm = NULL;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-n")) repeat = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-o")) pcm = argv[++i];
        else if (!strcmp(argv[i], "-q")) quiet = 1;
        else file = argv[i];
    }
    if (!file) { printf("usage: replay [-q] [-n repeats] [-o out.pcm] file.cap\n"); return 2; }
    FILE *f = fopen(file, "rb"), *o = pcm ? fopen(pcm, "wb") : NULL;
    if (!f) { perror(file); return 2; }
    fseek(f, 0, SEEK_END); cap_size = ftell(f); rewind(f);
    cap = malloc(cap_size);
    if (fread(cap, 1, cap_size, f) != cap_size) return 2;
    fclose(f);
    if (mmap((void *)0x80000000u, 0x400000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) != (void *)0x80000000u) {
        perror("mmap"); return 2;
    }
    u8 *ram = (u8 *)0x80000000u;
    u32 tasks = 0, bad_tasks = 0, pcm_bytes = 0, pcm_bad = 0, state_bytes = 0, state_bad = 0; int worst = 0;
    while (cap_pos + 72 <= cap_size) {
        if (get() != 0x5441534B) { printf("bad capture\n"); return 2; }
        u32 index = get();
        N64Task t; memcpy(&t, cap + cap_pos, 64); cap_pos += 64;
        size_t reads = cap_pos;
        for (int r = 0; r < repeat; r++) {
            cap_pos = reads;
            while ((cap[cap_pos]) == 'R') { u32 n = get() & 0xFFFFFF, a = get(); memcpy(ram + a, cap + cap_pos, n); cap_pos += n; }
            audio_run_task(&t);
        }
        /* output addresses of the list: saves that follow an interleave are the finished sound */
        const u32 *l = N64_PHYS(t.data_ptr); u32 n = t.data_size / 4;
        memset(known, 0, sizeof known);
        for (u32 i = 0; i + 2 < n; i += 2) {
            if (l[i] >> 24 == 0xD) { memset(known + (l[i + 3] & 0x3FFFFF), 1, 0x2E0); if (o) fwrite(N64_PHYS(l[i + 3]), 1, 0x2E0, o); }
            if (l[i] >> 24 == 5) memset(known + (l[i + 1 - 1] & 0x3FFFF8) + 10, 2, 6);   /* unused bytes of the resampler state */
        }
        int bad = 0;
        while (cap[cap_pos] == 'W') {
            u32 k = get() & 0xFFFFFF, a = get();
            for (u32 i = 0; i < k; i += 2) {
                int is = known[a + i];
                if (is == 2) continue;
                int d = *(s16 *)(ram + a + i) - (s16)(cap[cap_pos + i] << 8 | cap[cap_pos + i + 1]);
                if (is) pcm_bytes += 2; else state_bytes += 2;
                if (d) {
                    if (is) { pcm_bad++; if (abs(d) > worst) worst = abs(d); } else state_bad++;
                    if (!bad++ && !quiet) printf("task %u: first difference at %06x by %d\n", (unsigned)index, (unsigned)(a + i), d);
                }
            }
            cap_pos += k;
        }
        bad_tasks += bad != 0; tasks++;
        get(); get();
    }
    printf("%s: %u tasks, %u differ; sound: %u samples, %u differ, largest %d; states: %u halfwords, %u differ\n", file, (unsigned)tasks,
           (unsigned)bad_tasks, (unsigned)pcm_bytes / 2, (unsigned)pcm_bad, worst, (unsigned)state_bytes / 2, (unsigned)state_bad);
    return bad_tasks != 0;
}
