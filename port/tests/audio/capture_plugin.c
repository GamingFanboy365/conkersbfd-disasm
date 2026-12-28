/* mupen64plus RSP plugin for recording. Audio tasks run in the interpreter with the game's own microcode, everything else
 * goes to the installed RSP plugin. A program that drives the emulator sets g_cap to an open file and g_rec to 1.
 *   gcc -O2 -shared -fPIC -fvisibility=hidden -o capture.so capture_plugin.c -ldl */
#include "rsp.h"
#include <dlfcn.h>
#include <time.h>
#include <mupen64plus/m64p_types.h>
#include <mupen64plus/m64p_plugin.h>
#include <mupen64plus/m64p_common.h>
#define E __attribute__((visibility("default")))
static RSP_INFO I;
static void *lib;
static unsigned (*next)(unsigned);
static int (*st)(m64p_dynlib_handle, void *, void (*)(void *, int, const char *));
static void (*ini)(RSP_INFO, unsigned *);
static void (*cls)(void);
E FILE *g_cap;
E int g_rec = 0, g_hle = 0;
E unsigned g_tasks = 0;
E unsigned long long g_ops = 0;
static Rsp S;
static u8 rd_[0x400000 / 8], wr_[0x400000 / 8];
static struct {
    u32 a, n;
} W[4096];
static int nw;
#define T(b, i) (b[(i) >> 3] & (1 << ((i) & 7)))
#define SETB(b, i) (b[(i) >> 3] |= (1 << ((i) & 7)))
static u8 bt[0x400000]; /* 1 read before written, 2 written */
static void p32(u32 v) {
    u8 b[4];
    wb32(b, v);
    fwrite(b, 4, 1, g_cap);
}
static void dma(int w, u32 d, u32 m, u32 n, u8 *sp) {
    for (u32 i = 0; i < n; i++) {
        u32 a = (d + i) & 0x7fffff;
        if (w)
            I.RDRAM[a ^ 3] = sp[(m + i) & 4095];
        else
            sp[(m + i) & 4095] = I.RDRAM[a ^ 3];
    }
    if (g_rec && g_cap) {
        if (!w) { /* record parts not yet known */
            u32 i = 0;
            while (i < n) {
                while (i < n && bt[d + i])
                    i++;
                u32 j = i;
                while (j < n && !bt[d + j])
                    j++;
                if (j > i) {
                    p32(0x52000000 | (j - i));
                    p32(d + i);
                    for (u32 k = i; k < j; k++) {
                        fputc(I.RDRAM[(d + k) ^ 3], g_cap);
                        bt[d + k] = 1;
                    }
                }
                i = j;
            }
        } else
            for (u32 k = 0; k < n; k++) {
                bt[d + k] |= 2;
            }
        if (nw < 4096) {
            W[nw].a = d;
            W[nw].n = n;
            nw++;
        }
    }
}
E m64p_error PluginStartup(m64p_dynlib_handle h, void *c, void (*d)(void *, int, const char *)) {
    lib = dlopen("/usr/lib/x86_64-linux-gnu/mupen64plus/mupen64plus-rsp-hle.so", RTLD_NOW);
    st = dlsym(lib, "PluginStartup");
    next = dlsym(lib, "DoRspCycles");
    ini = dlsym(lib, "InitiateRSP");
    cls = dlsym(lib, "RomClosed");
    S.dma = dma;
    return st(h, c, d);
}
E m64p_error PluginShutdown(void) { return 0; }
E m64p_error PluginGetVersion(m64p_plugin_type *t, int *v, int *a, const char **n, int *c) {
    if (t)
        *t = M64PLUGIN_RSP;
    if (v)
        *v = 0x20000;
    if (a)
        *a = 0x20000;
    if (n)
        *n = "audio-lle";
    if (c)
        *c = 0;
    return 0;
}
E void InitiateRSP(RSP_INFO i, unsigned *c) {
    I = i;
    ini(i, c);
}
E void RomClosed(void) { cls(); }
E unsigned DoRspCycles(unsigned c) {
    u32 *T_ = (u32 *)(I.DMEM + 0xfc0);
    if (T_[0] != 2 || g_hle)
        return next(c);
    for (int i = 0; i < 4096; i++) {
        S.dmem[i] = I.DMEM[i ^ 3];
        S.imem[i] = I.IMEM[i ^ 3];
    }
    S.status = 0;
    S.sem = 0;
    S.count = 0;
    memset(S.r, 0, sizeof S.r);
    if (g_rec && g_cap) {
        p32(0x5441534b);
        p32(g_tasks);
        fwrite(S.dmem + 0xfc0, 64, 1, g_cap);
    }
    rsp_run(&S, *I.SP_PC_REG & 0xffc);
    g_ops += S.count;
    if (g_rec && g_cap) { /* written bytes: final contents */
        for (int k = 0; k < nw; k++) {
            u32 d = W[k].a, n = W[k].n, i = 0;
            while (i < n) {
                while (i < n && !(bt[d + i] & 2))
                    i++;
                u32 j = i;
                while (j < n && (bt[d + j] & 2))
                    j++;
                if (j > i) {
                    p32(0x57000000 | (j - i));
                    p32(d + i);
                    for (u32 q = i; q < j; q++) {
                        fputc(I.RDRAM[(d + q) ^ 3], g_cap);
                        bt[d + q] &= ~2;
                    }
                }
                i = j;
            }
        }
        for (int k = 0; k < nw; k++)
            memset(bt + W[k].a, 0, W[k].n);
        nw = 0;
        p32(0x454e4420);
        p32((u32)S.count);
    }
    for (int i = 0; i < 4096; i++) {
        I.DMEM[i ^ 3] = S.dmem[i];
    }
    g_tasks++;
    *I.SP_STATUS_REG |= 0x203;
    *I.MI_INTR_REG |= 1; /* halt, broke, task done; SP interrupt */
    I.CheckInterrupts();
    return c;
}
