/* RSP interpreter, test tool. Memory images are big-endian byte arrays. */
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
typedef uint8_t u8;
typedef int8_t s8;
typedef uint16_t u16;
typedef int16_t s16;
typedef uint32_t u32;
typedef int32_t s32;
typedef uint64_t u64;
typedef int64_t s64;
typedef struct {
    u8 dmem[4096], imem[4096];
    u32 r[32], pc;
    s16 v[32][8];
    s64 acc[8];
    u16 vcol, vcoh, vccl, vcch;
    u8 vce;
    u32 status, sem, memaddr, dramaddr;
    u64 count;
    void (*dma)(int write, u32 dram, u32 mem, u32 len, u8 *spmem);
} Rsp;
static u32 be32(const u8 *p) { return p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static void wb32(u8 *p, u32 v) {
    p[0] = v >> 24;
    p[1] = v >> 16;
    p[2] = v >> 8;
    p[3] = v;
}
static u32 dr(Rsp *s, u32 a, int n) {
    u32 v = 0;
    while (n--)
        v = v << 8 | s->dmem[a++ & 4095];
    return v;
}
static void dw(Rsp *s, u32 a, int n, u32 v) {
    for (int i = n - 1; i >= 0; i--) {
        s->dmem[(a + i) & 4095] = v;
        v >>= 8;
    }
}
static u8 vb(Rsp *s, int r, int b) { return b & 1 ? s->v[r][b >> 1] : s->v[r][b >> 1] >> 8; }
static void vwb(Rsp *s, int r, int b, u8 x) {
    u16 o = s->v[r][b >> 1];
    s->v[r][b >> 1] = b & 1 ? (o & 0xff00) | x : (o & 0xff) | x << 8;
}
static s16 clS(s64 v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : v; }
static s64 sx48(s64 v) { return (s64)((u64)v << 16) >> 16; }
/* clamp of the low part, unsigned (VMADL, VMADN) */
static s16 clU(s64 a) {
    s64 h = a >> 16;
    return h > 32767 ? -1 : h < -32768 ? 0 : (s16)a;
}
static void bad(const char *m, u32 w, u32 pc) {
    fprintf(stderr, "rsp: %s %08x at %03x\n", m, w, pc);
    exit(3);
}
static void vop(Rsp *s, u32 w) {
    int e = w >> 21 & 15, vt = w >> 16 & 31, vs = w >> 11 & 31, vd = w >> 6 & 31, f = w & 63;
    s16 T[8], S[8], R[8];
    for (int i = 0; i < 8; i++) {
        int k = e < 2 ? i : e < 4 ? (i & 6) | (e & 1) : e < 8 ? (i & 4) | (e & 3) : e & 7;
        T[i] = s->v[vt][k];
        S[i] = s->v[vs][i];
    }
#define A s->acc[i]
#define EACH for (int i = 0; i < 8; i++)
#define P ((s32)S[i] * T[i])
#define PU ((s64)(u16)S[i] * (u16)T[i])
#define PM ((s64)S[i] * (u16)T[i])
#define PN ((s64)(u16)S[i] * T[i])
#define LO(x) A = (A & ~0xffffLL) | (u16)(x)
    switch (f) {
    case 0:
        EACH {
            A = (s64)P * 2 + 0x8000;
            R[i] = clS(A >> 16);
        }
        break;
    case 1:
        EACH {
            A = (s64)P * 2 + 0x8000;
            s64 h = A >> 16;
            R[i] = h < 0 ? 0 : h > 32767 ? -1 : h;
        }
        break;
    case 4:
        EACH {
            A = PU >> 16;
            R[i] = A;
        }
        break;
    case 5:
        EACH {
            A = PM;
            R[i] = A >> 16;
        }
        break;
    case 6:
        EACH {
            A = PN;
            R[i] = A;
        }
        break;
    case 7:
        EACH {
            A = (s64)P * 65536;
            R[i] = clS(A >> 16);
        }
        break;
    case 8:
        EACH {
            A = sx48(A + (s64)P * 2);
            R[i] = clS(A >> 16);
        }
        break;
    case 9:
        EACH {
            A = sx48(A + (s64)P * 2);
            s64 h = A >> 16;
            R[i] = h < 0 ? 0 : h > 32767 ? -1 : h;
        }
        break;
    case 12:
        EACH {
            A = sx48(A + (PU >> 16));
            R[i] = clU(A);
        }
        break;
    case 13:
        EACH {
            A = sx48(A + PM);
            R[i] = clS(A >> 16);
        }
        break;
    case 14:
        EACH {
            A = sx48(A + PN);
            R[i] = clU(A);
        }
        break;
    case 15:
        EACH {
            A = sx48(A + (s64)P * 65536);
            R[i] = clS(A >> 16);
        }
        break;
    case 16:
        EACH {
            int c = s->vcol >> i & 1;
            s32 x = S[i] + T[i] + c;
            LO(x);
            R[i] = clS(x);
        }
        s->vcol = s->vcoh = 0;
        break;
    case 17:
        EACH {
            int c = s->vcol >> i & 1;
            s32 x = S[i] - T[i] - c;
            LO(x);
            R[i] = clS(x);
        }
        s->vcol = s->vcoh = 0;
        break;
    case 19:
        EACH {
            s32 x = S[i] < 0 ? -T[i] : S[i] ? T[i] : 0;
            LO(x);
            R[i] = clS(x);
        }
        break;
    case 20: {
        u16 c = 0;
        EACH {
            u32 x = (u16)S[i] + (u16)T[i];
            c |= (x >> 16) << i;
            LO(x);
            R[i] = x;
        }
        s->vcol = c;
        s->vcoh = 0;
    } break;
    case 21: {
        u16 c = 0, n = 0;
        EACH {
            s32 x = (u16)S[i] - (u16)T[i];
            c |= (x < 0) << i;
            n |= (x != 0) << i;
            LO(x);
            R[i] = x;
        }
        s->vcol = c;
        s->vcoh = n;
    } break;
    case 29:
        EACH R[i] = e == 8 ? A >> 32 : e == 9 ? A >> 16 : e == 10 ? A : 0;
        break;
    case 32:
    case 33:
    case 34:
    case 35: {
        u16 cc = 0;
        EACH {
            int c = s->vcol >> i & 1, n = s->vcoh >> i & 1, q;
            if (f == 32)
                q = S[i] < T[i] || (S[i] == T[i] && c && n);
            else if (f == 33)
                q = S[i] == T[i] && !n;
            else if (f == 34)
                q = S[i] != T[i] || n;
            else
                q = S[i] > T[i] || (S[i] == T[i] && !(c && n));
            R[i] = q ? S[i] : T[i];
            LO(R[i]);
            cc |= q << i;
        }
        s->vccl = cc;
        s->vcch = 0;
        s->vcol = s->vcoh = 0;
    } break;
    case 39:
        EACH {
            R[i] = s->vccl >> i & 1 ? S[i] : T[i];
            LO(R[i]);
        }
        s->vcol = s->vcoh = 0;
        break;
    case 40:
        EACH {
            R[i] = S[i] & T[i];
            LO(R[i]);
        }
        break;
    case 41:
        EACH {
            R[i] = ~(S[i] & T[i]);
            LO(R[i]);
        }
        break;
    case 42:
        EACH {
            R[i] = S[i] | T[i];
            LO(R[i]);
        }
        break;
    case 43:
        EACH {
            R[i] = ~(S[i] | T[i]);
            LO(R[i]);
        }
        break;
    case 44:
        EACH {
            R[i] = S[i] ^ T[i];
            LO(R[i]);
        }
        break;
    case 45:
        EACH {
            R[i] = ~(S[i] ^ T[i]);
            LO(R[i]);
        }
        break;
    case 51: {
        EACH LO(T[i]);
        EACH R[i] = s->v[vd][i];
        R[vs & 7] = T[vs & 7];
    } break;
    case 55:
        return;
    default:
        bad("vector op", w, s->pc);
    }
    memcpy(s->v[vd], R, 16);
}
static u32 rd16(u32 a) { return a & ~7; }
static void rsp_step(Rsp *s, u32 pc, int *br, u32 *tgt, int *halt) {
    u32 w = be32(s->imem + (pc & 4092));
    u32 *r = s->r;
    int op = w >> 26, rs = w >> 21 & 31, rt = w >> 16 & 31, rd = w >> 11 & 31, sa = w >> 6 & 31;
    s32 im = (s16)w;
    s->count++;
    s->pc = pc;
#define BR(c)                                                                                                                    \
    if (c) {                                                                                                                     \
        *br = 1;                                                                                                                 \
        *tgt = pc + 4 + im * 4;                                                                                                  \
    }
    switch (op) {
    case 0:
        switch (w & 63) {
        case 0:
            r[rd] = r[rt] << sa;
            break;
        case 2:
            r[rd] = r[rt] >> sa;
            break;
        case 3:
            r[rd] = (s32)r[rt] >> sa;
            break;
        case 4:
            r[rd] = r[rt] << (r[rs] & 31);
            break;
        case 6:
            r[rd] = r[rt] >> (r[rs] & 31);
            break;
        case 7:
            r[rd] = (s32)r[rt] >> (r[rs] & 31);
            break;
        case 8:
            *br = 1;
            *tgt = r[rs];
            break;
        case 9:
            *br = 1;
            *tgt = r[rs];
            r[rd] = (pc + 8) & 4095;
            break;
        case 13:
            *halt = 1;
            break;
        case 32:
        case 33:
            r[rd] = r[rs] + r[rt];
            break;
        case 34:
        case 35:
            r[rd] = r[rs] - r[rt];
            break;
        case 36:
            r[rd] = r[rs] & r[rt];
            break;
        case 37:
            r[rd] = r[rs] | r[rt];
            break;
        case 38:
            r[rd] = r[rs] ^ r[rt];
            break;
        case 39:
            r[rd] = ~(r[rs] | r[rt]);
            break;
        case 42:
            r[rd] = (s32)r[rs] < (s32)r[rt];
            break;
        case 43:
            r[rd] = r[rs] < r[rt];
            break;
        default:
            bad("special", w, pc);
        }
        break;
    case 1:
        if ((rt & 15) > 1)
            bad("regimm", w, pc);
        {
            int c = (rt & 1) ? (s32)r[rs] >= 0 : (s32)r[rs] < 0;
            if (rt & 16)
                r[31] = (pc + 8) & 4095;
            BR(c)
        }
        break;
    case 3:
        r[31] = (pc + 8) & 4095;
    case 2:
        *br = 1;
        *tgt = w << 2;
        break;
    case 4:
        BR(r[rs] == r[rt]) break;
    case 5:
        BR(r[rs] != r[rt]) break;
    case 6:
        BR((s32)r[rs] <= 0) break;
    case 7:
        BR((s32)r[rs] > 0) break;
    case 8:
    case 9:
        r[rt] = r[rs] + im;
        break;
    case 10:
        r[rt] = (s32)r[rs] < im;
        break;
    case 11:
        r[rt] = r[rs] < (u32)im;
        break;
    case 12:
        r[rt] = r[rs] & (u16)im;
        break;
    case 13:
        r[rt] = r[rs] | (u16)im;
        break;
    case 14:
        r[rt] = r[rs] ^ (u16)im;
        break;
    case 15:
        r[rt] = w << 16;
        break;
    case 32:
        r[rt] = (s8)dr(s, r[rs] + im, 1);
        break;
    case 33:
        r[rt] = (s16)dr(s, r[rs] + im, 2);
        break;
    case 35:
        r[rt] = dr(s, r[rs] + im, 4);
        break;
    case 36:
        r[rt] = dr(s, r[rs] + im, 1);
        break;
    case 37:
        r[rt] = dr(s, r[rs] + im, 2);
        break;
    case 40:
        dw(s, r[rs] + im, 1, r[rt]);
        break;
    case 41:
        dw(s, r[rs] + im, 2, r[rt]);
        break;
    case 43:
        dw(s, r[rs] + im, 4, r[rt]);
        break;
    case 16: {
        int c = rd & 15;
        if (rs == 0) {
            u32 v = 0;
            switch (c) {
            case 4:
                v = s->status;
                break;
            case 7:
                v = s->sem;
                s->sem = 1;
                break;
            case 5:
            case 6:
            case 11:
                v = 0;
                break;
            default:
                bad("mfc0", w, pc);
            }
            r[rt] = v;
        } else {
            u32 v = r[rt];
            switch (c) {
            case 0:
                s->memaddr = v;
                break;
            case 1:
                s->dramaddr = v;
                break;
            case 2:
            case 3: {
                u32 len = ((v & 0xfff) | 7) + 1;
                if (v >> 12)
                    bad("dma skip", v, pc);
                u32 m = s->memaddr & 0xff8;
                s->dma(c == 3, s->dramaddr & 0xfffff8, m, len, (s->memaddr & 0x1000) ? s->imem : s->dmem);
            } break;
            case 4: /*status*/
                if (v & 0x4000)
                    s->status |= 1 << 9;
                if (v & 0x1000)
                    s->status |= 1 << 8;
                break;
            case 7:
                s->sem = 0;
                break;
            default:
                bad("mtc0", w, pc);
            }
        }
    } break;
    case 18:
        if (rs & 16)
            vop(s, w);
        else {
            int e = sa >> 1;
            switch (rs) {
            case 0:
                r[rt] = (s16)(vb(s, rd, e) << 8 | vb(s, rd, (e + 1) & 15));
                break;
            case 4:
                vwb(s, rd, e, r[rt] >> 8);
                if (e < 15)
                    vwb(s, rd, e + 1, r[rt]);
                break;
            default:
                bad("cop2", w, pc);
            }
        }
        break;
    case 50:
    case 58: {
        int e = sa >> 1, k = rd, o = w & 127;
        if (o & 64)
            o -= 128;
        int ld = op == 50;
        static const u8 sc[12] = {0, 1, 2, 3, 4, 4, 3, 3, 4, 4, 4, 4};
        u32 a = r[rs] + (o << sc[k]);
        if (k < 4) {
            int n = 1 << k;
            for (int i = 0; i < n; i++) {
                if (ld) {
                    if (e + i < 16)
                        vwb(s, rt, e + i, s->dmem[(a + i) & 4095]);
                } else
                    s->dmem[(a + i) & 4095] = vb(s, rt, (e + i) & 15);
            }
        } else if (k == 4) {
            int n = 16 - (a & 15);
            for (int i = 0; i < n; i++) {
                if (ld) {
                    if (e + i < 16)
                        vwb(s, rt, e + i, s->dmem[(a + i) & 4095]);
                } else
                    s->dmem[(a + i) & 4095] = vb(s, rt, (e + i) & 15);
            }
        } else if (k == 5) {
            int n = a & 15;
            u32 b = a & ~15;
            for (int i = 0; i < n; i++) {
                int j = 16 - n + i + e;
                if (ld) {
                    if (j < 16)
                        vwb(s, rt, j, s->dmem[(b + i) & 4095]);
                } else
                    s->dmem[(b + i) & 4095] = vb(s, rt, j & 15);
            }
        } else
            bad("lwc2", w, pc);
    } break;
    default:
        bad("op", w, pc);
    }
    r[0] = 0;
}
static void rsp_run(Rsp *s, u32 pc) {
    int br = 0, halt = 0;
    u32 t = 0;
    while (!halt) {
        int b2 = 0;
        u32 t2 = 0;
        rsp_step(s, pc & 4092, &b2, &t2, &halt);
        pc = br ? t : pc + 4;
        br = b2;
        t = t2;
        if (s->count > 200000000)
            bad("runaway", 0, pc);
    }
}
