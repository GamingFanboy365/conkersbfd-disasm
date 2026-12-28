/* fuzz rom.z64 out.cap tasks seed: runs random command lists through the ROM's own microcode in the interpreter and writes them
 * as a capture for replay. Environment: ONLY=n limits the lists to one case below; TAME=1 leaves out full-scale noise and
 * unstable filters. The capture holds the microcode: keep it out of the repository. */
#include "rsp.h"
static u8 ram[0x400000], bt[0x400000];
static FILE *o;
static struct {
    u32 a, n;
} W[4096];
static int nw;
static Rsp S;
static u32 seed;
static u32 rnd(void) {
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return seed;
}
static u32 R(u32 n) { return rnd() % n; }
static void p32(u32 v) {
    u8 b[4];
    wb32(b, v);
    fwrite(b, 4, 1, o);
}
static void dma(int w, u32 d, u32 m, u32 n, u8 *sp) {
    for (u32 i = 0; i < n; i++) {
        u32 a = (d + i) & 0x3fffff;
        if (w)
            ram[a] = sp[(m + i) & 4095];
        else
            sp[(m + i) & 4095] = ram[a];
    }
    if (!w) {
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
                    fputc(ram[d + k], o);
                    bt[d + k] = 1;
                }
            }
            i = j;
        }
    } else
        for (u32 k = 0; k < n; k++)
            bt[d + k] |= 2;
    W[nw].a = d;
    W[nw].n = n;
    nw++;
}
static u32 cur;
static void rfill(u32 a, u32 n, int mode) {
    s16 v = 0;
    for (u32 i = 0; i < n; i += 2) {
        u32 r = rnd();
        s16 x = mode == 0 ? r : mode == 1 ? (s16)r >> 4 : mode == 2 ? (r & 0x10000 ? 32767 : -32768) : (v += ((s16)r >> 5));
        ram[a + i] = x >> 8;
        ram[a + i + 1] = x;
    }
}
static u32 blk(u32 n, int mode) {
    if (getenv("TAME") && mode != 3)
        mode = 1;
    u32 a = cur;
    cur += (n + 15) & ~7;
    rfill(a, (n + 7) & ~7, mode);
    return a;
}
static u32 *L;
static u8 *lp;
static void c(u32 a, u32 b) {
    wb32(lp, a);
    wb32(lp + 4, b);
    lp += 8;
}
static s16 lvl(void) {
    static const s16 t[] = {0, 1, 2, 3, 0x7fff, -32768, 0x7ffe, 100, 0x4000};
    return R(3) ? (s16)rnd() : t[R(9)];
}
int main(int ac, char **av) {
    FILE *f = fopen(av[1], "rb");
    static u8 rom[0x40000];
    fread(rom, 1, sizeof rom, f);
    fclose(f);
    o = fopen(av[2], "wb");
    int N = atoi(av[3]);
    seed = atoi(av[4]) * 2654435761u + 1;
    S.dma = dma;
    static const u32 buf[7] = {0, 0x170, 0x4e0, 0x650, 0x7c0, 0x930, 0};
    for (int t = 0; t < N; t++) {
        cur = 0x80000;
        lp = ram + 0x40000;
        memcpy(ram + 0x290d0, rom + 0x290d0, 0x4100);
        if (getenv("ONLY") ? atoi(getenv("ONLY")) == 11 : R(3) == 0) {
            c(0x08000000, blk(0x440, R(4)));
            int q = 1 + R(2);
            while (q--) {
                u32 b = blk(0x488, R(4));
                if (R(2)) {
                    static const s16 g[][2] = {{0x10, 0}, {0, 0x8000}, {1, 0x2345}, {0x100, 0}};
                    int k = R(4);
                    ram[b] = g[k][0] >> 8;
                    ram[b + 1] = g[k][0];
                    ram[b + 2] = g[k][1] >> 8;
                    ram[b + 3] = g[k][1];
                }
                c(0x07000000 | (R(16) * 2), b);
            }
        }
        for (int i = 0; i < 6; i++) {
            if (R(8) == 0)
                c(0x02000000 | buf[i], 0x170);
            else
                c(0x04170000 | buf[i], blk(0x170, R(4)));
        }
        c(0x02000000 | 0x2e0, 0x200);
        for (int k = 0, n = 1 + R(12); k < n; k++) {
            int bi = R(6);
            static int only = -2;
            if (only == -2)
                only = getenv("ONLY") ? atoi(getenv("ONLY")) : -1;
            switch (only >= 0 ? only : R(11)) {
            case 0:
                c(buf[bi], (rnd() << 16) | (1 + R(200)));
                if (R(4) == 0)
                    lp[-1] = R(256), lp[-2] = R(256);
                break;
            case 1: {
                u32 b = blk(0x100, 1);
                c(0x0b000100, b);
                if (R(3) == 0)
                    c(0x0f000000, blk(32, R(4)));
                u32 fr = 1 + R(20), src = blk(fr * 9 + 16, R(2) * 0);
                for (u32 i = 0; i < fr * 9 + 16; i++)
                    if (ram[src + i] > 0)
                        ram[src + i] = (ram[src + i] & 0xff);
                /* headers: predictor 0-7 */ u32 al = R(8);
                for (u32 i = 0; i < fr; i++)
                    ram[src + al + i * 9] = (R(13) << 4) | R(8);
                if (R(10) == 0)
                    ram[src + al] = (R(16) << 4) | R(8);
                u32 dst = 0x170, end = dst + 32 + fr * 32;
                u32 sp = (end - fr * 9 - al - 16) & ~7;
                c(0x04000000 | ((fr * 9 + al + 7) & ~7) << 12 | sp, src);
                /* decode reads from an offset of 0-15 only, so the source sits at the start of the buffer */
                c(0x04000000 | ((fr * 9 + al + 7) & ~7) << 12 | 0, src);
                u32 fl = R(3);
                if (fl == 2)
                    c(0x0f000000, blk(32, R(4)));
                c(0x01000000 | blk(32, R(4)), fl << 28 | (fr * 32) << 16 | al << 12 | dst);
                c(0x06000000 | ((fr * 32 + 32) << 12) | dst, blk(fr * 32 + 40, 0));
                for (int i = 1; i < 3; i++)
                    c(0x04170000 | buf[i], blk(0x170, R(4)));
            } break;
            case 2:
                c(0x09060000 | (u16)lvl(), (u32)(u16)lvl() << 16 | (u16)lvl());
                for (int q = 0; q < 2; q++) {
                    u32 r = R(4);
                    u32 rt = r == 0 ? 0 : r == 1 ? rnd() : (s32)rnd() >> (8 + R(8));
                    c(0x09040000 - (q << 18) | (u16)lvl(), rt);
                }
                {
                    u32 st = blk(80, 0);
                    c(0x03010000 | (u16)lvl(), st);
                    int q = R(4);
                    while (q--)
                        c(0x03000000, st);
                }
                break;
            case 3: {
                u32 st = blk(80, 0); /* running voice */
                c(0x03000000, st);
            } break;
            case 4:
            case 5: {
                int b1 = R(2);
                c(0x05000000 | blk(16, R(4)),
                  R(2) << 30 | (R(3) ? R(b1 ? 0x8000 : 0x10000) : 0x8000) << 14 | ((b1 ? 0x2e8 : 0x178) + R(8) * 2) << 2 | b1);
            }
                for (int i = 0; i < 2; i++)
                    if (R(2))
                        c(0x04170000 | buf[i], blk(0x170, R(4)));
                break;
            case 6:
                c(0x0a000000 | (buf[R(5)] + R(8) * 2), buf[R(6)] << 16 | 0x170);
                break;
            case 7:
                c(0x0c000000 | (u16)lvl(), buf[bi] << 16 | buf[R(6)]);
                break;
            case 8: {
                u32 b = blk(32, 1 + R(2) * 2);
                memset(ram + b, 0, 16);
                s16 k = R(0x4000);
                for (int i = 0, v = k; i < 8; i++) {
                    ram[b + 16 + i * 2] = v >> 8;
                    ram[b + 17 + i * 2] = v;
                    v = v * k >> 14;
                }
                if (!getenv("TAME") && R(4) == 0)
                    rfill(b + 16, 16, 0);
                c(0x0b000020, b);
                c(0x0e000000 | R(2) << 16 | (getenv("TAME") || R(2) ? 0x4000 - k : R(0x10000)), R(2) << 24 | blk(8, R(4)));
                if (lp[-4])
                    c(0x04170000 | buf[0], blk(0x170, R(4)));
            } break;
            case 9: {
                u32 b = blk(32, 0);
                memset(ram + b, 0, 32);
                for (int q = 0; q < 20; q += q == 2 ? 14 : 2) {
                    int v = R(65535) - 32767;
                    ram[b + q] = v >> 8;
                    ram[b + q + 1] = v;
                }
                if (!ram[b + 2])
                    ram[b + 2] = 1;
                c(0x0b000020, b);
                static const u32 bb[] = {0, 0x4e0, 0x650, 0x7c0, 0x930};
                c(0x0e000000 | R(2) << 16 | bb[R(5)], blk(8, R(4)));
            } break;
            case 10:
                c(0x02000000 | buf[bi], R(3) ? 0x170 : 16 + R(0x160));
                break;
            }
        }
        for (int i = 0; i < 6; i++)
            c(0x06170000 | buf[i], blk(0x170, 0));
        u32 out = blk(0x2e0, 0);
        c(0x0d000000, 0);
        c(0x062e0000, out);
        u32 n = lp - (ram + 0x40000);
        p32(0x5441534b);
        p32(t);
        u8 T[64] = {0};
        u32 tk[16] = {2, 0, 0x290d0, 0xd0, 0x291a0, 0, 0x2c960, 0x800, 0, 0, 0, 0, 0x40000, n, 0, 0x400};
        for (int i = 0; i < 16; i++)
            wb32(T + i * 4, tk[i]);
        fwrite(T, 64, 1, o);
        memcpy(S.dmem + 0xfc0, T, 64);
        memcpy(S.imem, ram + 0x290d0, 0xd0);
        S.count = 0;
        S.status = S.sem = 0;
        memset(S.r, 0, sizeof S.r);
        rsp_run(&S, 0);
        for (int k = 0; k < nw; k++) {
            u32 d = W[k].a, m = W[k].n, i = 0;
            while (i < m) {
                while (i < m && !(bt[d + i] & 2))
                    i++;
                u32 j = i;
                while (j < m && (bt[d + j] & 2))
                    j++;
                if (j > i) {
                    p32(0x57000000 | (j - i));
                    p32(d + i);
                    for (u32 q = i; q < j; q++) {
                        fputc(ram[d + q], o);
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
        p32(S.count);
    }
    fclose(o);
}
