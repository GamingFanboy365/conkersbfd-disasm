/* The CPU side of the renderer on Linux (qemu-ppc-static) with the graphics chip left out: for instruction counts, and to compare
 * vertices with other tools.   count capture-without-extension [frames] [v = print every vertex] */
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <signal.h>
#include <ucontext.h>
#include <sys/mman.h>
#include "../../gx/gfx_int.h"

static union { u32 u[8]; f32 f[8]; } pipe_data __attribute__((aligned(32)));
WGPipe *const wgPipe = (WGPipe *)&pipe_data;
static int print;

void plat_log(const char *f, ...) { va_list a; va_start(a, f); vfprintf(stderr, f, a); va_end(a); }
void plat_fatal(const char *f, ...) { va_list a; va_start(a, f); vfprintf(stderr, f, a); va_end(a); exit(1); }
u64 plat_ticks_us(void) { return 0; }
GXRModeObj *scr_video_mode(int p) { static GXRModeObj m = { .fbWidth = 640, .xfbHeight = 480, .efbHeight = 480 }; (void)p; return &m; }
static GXDrawDoneCallback done;
static GXDrawSyncCallback sync_cb;
GXDrawDoneCallback GX_SetDrawDoneCallback(GXDrawDoneCallback c) { done = c; return 0; }
GXDrawSyncCallback GX_SetDrawSyncCallback(GXDrawSyncCallback c) { sync_cb = c; return 0; }
void GX_SetDrawDone(void) { if (done) done(); }
void GX_SetDrawSync(u16 t) { if (sync_cb) sync_cb(t); }
void *VIDEO_GetCurrentFramebuffer(void) { return 0; }

void __real_vtx_load(u32 phys, u32 first, u32 count);
void __wrap_vtx_load(u32 phys, u32 first, u32 count)
{
    __real_vtx_load(phys, first, count);
    if (!print) return;
    vtx_settle();
    printf("V %06X %u\n", phys, count);
    for (u32 i = first; i < first + count; i++) {
        const Vert *v = &vtx_slot[i];
        printf("%u %f %f %f %08X %08X\n", i, v->x, v->y, v->w, v->rgba, v->st);
    }
}

static void load(const char *name, const char *ext, void *to, size_t n)
{
    char s[512];
    snprintf(s, sizeof s, "%s.%s", name, ext);
    FILE *f = fopen(s, "rb");
    if (!f || fread(to, 1, n, f) != n) { fprintf(stderr, "cannot read %s\n", s); exit(1); }
    fclose(f);
}

/* privileged instructions inside inline functions of the library */
static void skip(int sig, siginfo_t *i, void *u) { (void)sig; (void)i; ((ucontext_t *)u)->uc_mcontext.regs->nip += 4; }

int main(int argc, char **argv)
{
    N64Task task;
    struct sigaction sa = { .sa_sigaction = skip, .sa_flags = SA_SIGINFO };
    int n = argc > 2 ? atoi(argv[2]) : 1;
    sigaction(SIGILL, &sa, 0);
    if (mmap((void *)0x80000000, 0x400000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) == MAP_FAILED) { perror("mmap"); return 1; }
    load(argv[1], "ram", (void *)0x80000000, 0x400000);
    load(argv[1], "task", &task, sizeof task);
    gfx_init();
    print = argc > 3;
    for (int i = 0; i < n; i++) gfx_run_task(&task);
    fprintf(stderr, "tris %u sent %u verts %u begins %u state %u pool %u\n", gfx_stats.tris, gfx_stats.tris_sent, gfx_stats.verts, gfx_stats.begins, gfx_stats.state, tex_pool_used);
    return 0;
}
