/* mupen64plus RSP plugin that passes everything on to the installed HLE plugin and looks at the graphics tasks on the way:
 * FRAMES  file, one line per task: number, vertical blanks since the task before (the scheduler's count), front end state, level, audio tasks so far
 * DUMP, DUMP_DIR  writes ref_<n>.bin: 4 MB of memory and the 64-byte task
 * NOPICTURE  draws nothing: the video plugin does not see the display list, only its interrupt is raised (Rice crashes on some lists) */
#include <dlfcn.h>
#include <mupen64plus/m64p_types.h>
#include <mupen64plus/m64p_plugin.h>
#include <mupen64plus/m64p_common.h>
#include "script.h"
#define API __attribute__((visibility("default")))

API int frames;
static int audio;
static void *hle;
static RSP_INFO info;

API m64p_error PluginStartup(m64p_dynlib_handle h, void *c, void (*d)(void *, int, const char *))
{
    hle = dlopen(getenv("RSP_PLUGIN") ? getenv("RSP_PLUGIN") : "/usr/lib/x86_64-linux-gnu/mupen64plus/mupen64plus-rsp-hle.so", RTLD_NOW);
    if (!hle) { fprintf(stderr, "%s\n", dlerror()); exit(2); }
    return ((m64p_error (*)(void *, void *, void *))dlsym(hle, "PluginStartup"))(h, c, d);
}
API m64p_error PluginShutdown(void) { return ((m64p_error (*)(void))dlsym(hle, "PluginShutdown"))(); }
API m64p_error PluginGetVersion(m64p_plugin_type *t, int *v, int *a, const char **n, int *c)
{
    return ((m64p_error (*)(m64p_plugin_type *, int *, int *, const char **, int *))dlsym(hle, "PluginGetVersion"))(t, v, a, n, c);
}
static void no_picture(void) { *info.MI_INTR_REG |= 0x20; info.CheckInterrupts(); }
API void InitiateRSP(RSP_INFO i, unsigned *c)
{
    info = i;
    if (getenv("NOPICTURE")) i.ProcessDlistList = no_picture;
    ((void (*)(RSP_INFO, unsigned *))dlsym(hle, "InitiateRSP"))(i, c);
}
API void RomClosed(void) { ((void (*)(void))dlsym(hle, "RomClosed"))(); }

/* the emulator keeps memory as 32-bit words in the byte order of the PC */
static unsigned word(unsigned a) { return *(unsigned *)(info.RDRAM + (a & 0x3FFFFC)); }
static void write8(unsigned a, unsigned v) { info.RDRAM[(a & 0x3FFFFF) ^ 3] = v; }
static void put(const void *from, unsigned bytes, FILE *f)
{
    for (unsigned i = 0; i < bytes / 4; i++) { unsigned x = __builtin_bswap32(((const unsigned *)from)[i]); fwrite(&x, 4, 1, f); }
}

API unsigned DoRspCycles(unsigned cycles)
{
    static unsigned (*run)(unsigned);
    static FILE *log;
    if (!run) run = (unsigned (*)(unsigned))dlsym(hle, "DoRspCycles");
    if (*(unsigned *)(info.DMEM + 0xFC0) != 1) { audio++; return run(cycles); }
    frames++;
    if (!log && getenv("FRAMES")) log = fopen(getenv("FRAMES"), "w");
    if (log) { fprintf(log, "%d %u %u %u %d\n", frames, word(0x8003B238) >> 24, word(0x800E0B94) >> 24, word(0x800BE9F0), audio); fflush(log); }
    if (in_list(getenv("DUMP"), frames)) {
        char name[300];
        snprintf(name, sizeof name, "%s/ref_%d.bin", getenv("DUMP_DIR") ? getenv("DUMP_DIR") : ".", frames);
        FILE *f = fopen(name, "wb");
        if (f) { put(info.RDRAM, 0x400000, f); put(info.DMEM + 0xFC0, 64, f); fclose(f); }
    }
    script_poke(frames, write8);
    return run(cycles);
}
