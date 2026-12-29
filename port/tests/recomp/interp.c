/* Reference MIPS interpreter: VR4300 user-level instructions, big-endian, FR = 1. Written for clarity, not speed. */
#include "interp.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

u8 *im, *itext[2], *cover;
u32 itext_base[2], itext_end[2], steps, max_steps, *cover_new, cover_n;
Undo *journal;
u32 journal_n;
jmp_buf fault_jmp;
u32 junk, island[2], lowest_sp;
int keep_small;                 /* do not flush: qemu ignores the PowerPC flag that does it */
int trace;
int fault_kind, fault_size;
u32 fault_org, fault_pc, fault_addr;
static Cpu *C;

static void __attribute__((noreturn)) fault(int kind, u32 org, int size, u32 addr)
{
    fault_kind = kind;
    fault_org = org;
    fault_size = size;
    fault_addr = addr;
    fault_pc = C->pc;
    longjmp(fault_jmp, 1);
}

/* Data access: memory at 0x8.. and 0xA.., read-only data inside the game segment */
static u8 *at(u32 a, int n, int write)
{
    u32 p = a & 0xDFFFFFFFu;
    if (p >= 0x80000300u && p <= 0x80400000u - n)
        return im + (p & 0x3FFFFF);
    if (!write && a >= island[0] && a <= island[1] - n)
        return itext[1] + (a - itext_base[1]);
    return 0;
}

u32 im_read(u32 a, int n)
{
    u8 *p = at(a, n, 0);
    u32 v = 0;
    if (!p)
        fault(FAULT_ADDRESS, 0, 0, a);
    while (n--)
        v = v << 8 | *p++;
    return v;
}

void im_write(u32 a, u32 v, int n)
{
    u8 *p = at(a, n, 1);
    u32 w = a & 0x3FFFFC;
    if (!p)
        fault(FAULT_ADDRESS, 0, 0, a);
    if ((a & (n - 1)) != 0)
        fault(FAULT_ALIGN, 0, 0, a);
    if (journal_n >= JOURNAL_MAX)
        fault(FAULT_STEPS, 0, 0, a);
    journal[journal_n].addr = 0x80000000u | w;
    journal[journal_n++].old = *(u32 *)(im + w);
    while (n--) {
        p[n] = v;
        v >>= 8;
    }
}

static u32 below[16], below_n;      /* assembly functions store under the stack pointer first and then lower it */

/* Checked effective address. base 0: a constant address, never the test's fault. */
static u32 ea(u32 base, s32 off, int n, int align, int write)
{
    u32 a = (u32)C->r[base] + off, p = a & 0xDFFFFFFFu;
    if (write && base == 29 && off < 0)
        below[below_n++ & 15] = a & ~3u;
    if (a & (align - 1))
        fault(FAULT_ALIGN, C->org[base], C->size[base], a);
    if (!at(a, n, write) || (p < 0x80003100u && !(p >= 0x80000300u && p < 0x80000320u) && p >= 0x80000000u))
        fault(FAULT_ADDRESS, C->org[base], C->size[base], a);
    return a;
}

typedef union { u32 w[2]; u64 l; f64 d; f32 f[2]; } Reg;
static f32 fs(int r) { Reg u; u.l = C->f[r]; return u.f[1]; }
static f64 fd(int r) { Reg u; u.l = C->f[r]; return u.d; }
static void setw(int r, u32 x) { C->f[r] = (C->f[r] & ~0xFFFFFFFFull) | x; }
static void sets(int r, f32 x)
{
    Reg u;
    if (x - x != 0)             /* infinity or NaN: overflow */
        fault(FAULT_VALUE, C->forg[r], 4, 0);
    if (!keep_small && fabsf(x) < 1.17549435e-38f && C->fcsr & 0x1000000)      /* too small for a normal number: flushed to zero */
        x = copysignf(0, x);
    u.f[0] = x;
    setw(r, u.w[0]);
}
static void setd(int r, f64 x)
{
    Reg u;
    if (x - x != 0)
        fault(FAULT_VALUE, C->forg[r], 4, 0);
    if (!keep_small && fabs(x) < 2.2250738585072014e-308 && C->fcsr & 0x1000000)
        x = copysign(0, x);
    u.d = x;
    C->f[r] = u.l;
}

static f64 round_mode(f64 x, int mode)
{
    f64 r = floor(x), d = x - r;
    switch (mode) {
    case 0: return d > 0.5 || (d == 0.5 && fmod(r, 2.0) != 0) ? r + 1 : r;
    case 1: return x < 0 && d != 0 ? r + 1 : r;
    case 2: return d != 0 ? r + 1 : r;
    }
    return r;
}

static void to_word(int d, int s, f64 x, int mode)
{
    f64 r = round_mode(x, mode);
    C->fcsr &= ~0x3F000u;
    if (r < -2147483648.0 || r > 2147483647.0) {
        if (C->fcsr & 0x800)            /* the exception is enabled */
            fault(FAULT_VALUE, C->forg[s], 4, 0);
        C->fcsr |= 0x10040;
        setw(d, 0x7FFFFFFF);
    } else {
        if (r != x)
            C->fcsr |= 0x1004;
        setw(d, (u32)(s32)r);
    }
}

static int is_ptr(u32 v) { v &= 0xDFFFFFFFu; return v >= 0x80003100u && v < 0x80400000u; }

static u32 fetch(u32 pc)
{
    int s = pc >= itext_base[1] && pc < itext_end[1];
    u32 c, o = pc - itext_base[s];
    if ((pc & 3) || pc < itext_base[s] || pc >= itext_end[s])
        fault(FAULT_JUMP, 0, 0, pc);
    c = (s ? (itext_end[0] - itext_base[0]) >> 2 : 0) + (o >> 2);
    if (!cover[c]) {
        cover[c] = 1;
        cover_new[cover_n++] = c;
    }
    return *(u32 *)(itext[s] + o);
}

static void step(u32 w);

/* The instruction in the delay slot of the jump at pc */
static void slot(u32 pc)
{
    C->pc = pc + 4;
    step(fetch(pc + 4));
    C->r[0] = 0;
}

static void jump(u32 target)
{
    C->pc = target == RETURN_PC ? target : interp_enter(C, target);
}

static void branch(u32 w, int taken, int likely)
{
    u32 pc = C->pc;
    if (taken || !likely)
        slot(pc);
    C->pc = taken ? pc + 4 + ((s32)(s16)w << 2) : pc + 8;
}

static void call(u32 pc, u32 target)
{
    slot(pc);
    if (interp_call(C, target))
        C->pc = pc + 8;
    else
        jump(target);
}

#define RS (w >> 21 & 31)
#define RT (w >> 16 & 31)
#define RD (w >> 11 & 31)
#define SA (w >> 6 & 31)
#define IMM ((s32)(s16)w)
#define SETO(d, v, o, n) do { s64 v_ = (v); u32 o_ = (o); u8 n_ = (n); int d_ = (d); \
        if (d_) { c->r[d_] = v_; c->org[d_] = o_; c->size[d_] = n_; } } while (0)
#define SET(d, v) SETO(d, v, 0, 0)
#define W32(x) ((s64)(s32)(u32)(x))

/* Result of an addition: which operand to blame for a bad address */
static void set_sum(Cpu *c, u32 w, u32 v)
{
    int s = RS, t = RT;
    if (is_ptr((u32)c->r[s]) && c->org[t])
        SETO(RD, W32(v), c->org[t], c->size[t] | 0x80);
    else if (is_ptr((u32)c->r[t]) && c->org[s])
        SETO(RD, W32(v), c->org[s], c->size[s] | 0x80);
    else if (c->org[s])
        SETO(RD, W32(v), c->org[s], c->size[s]);
    else
        SETO(RD, W32(v), c->org[t], c->size[t]);
}

static void cop1(u32 w)
{
    Cpu *c = C;
    int sub = RS, t = RT, s = RD, d = SA, fn = w & 63, two = fn < 4 || fn >= 48, D = sub == 17;
    f64 a, b = 0;
    u32 o;
    switch (sub) {
    case 0: SETO(t, W32(c->f[s]), c->forg[s], 4); return;
    case 1: SET(t, (s64)c->f[s]); return;
    case 2: SET(t, W32(s == 31 ? (c->fcsr & ~0x800000u) | (c->cc ? 0x800000 : 0) : 0xB00)); return;
    case 4: setw(s, (u32)c->r[t]); c->forg[s] = c->org[t]; return;
    case 5: c->f[s] = c->r[t]; c->forg[s] = 0; return;
    case 6:
        if (s == 31) {
            c->fcsr = (u32)c->r[t];
            c->cc = c->fcsr >> 23 & 1;
        }
        return;
    case 20:
        c->forg[d] = c->forg[s];
        if (fn == 32) { sets(d, (f32)(s32)(u32)c->f[s]); return; }
        if (fn == 33) { setd(d, (f64)(s32)(u32)c->f[s]); return; }
        fault(FAULT_OTHER, 0, 0, w);
    case 16: case 17: break;
    default: fault(FAULT_OTHER, 0, 0, w);
    }
    if (fn == 6) {
        c->f[d] = c->f[s];
        c->forg[d] = c->forg[s];
        return;
    }
    a = D ? fd(s) : fs(s);
    /* NaN, infinity and denormal operands stop the VR4300 with an exception */
#define BAD(x) ((x) - (x) != 0 || (!keep_small && (x) != 0 && fabs(x) < (D ? 2.2250738585072014e-308 : 1.17549435e-38)))
    if (BAD(a))
        fault(FAULT_VALUE, c->forg[s], 4, 0);
    if (two) {
        b = D ? fd(t) : fs(t);
        if (BAD(b) || (fn == 3 && b == 0))
            fault(FAULT_VALUE, c->forg[t], 4, 0);
    }
    if (fn >= 48) {
        c->cc = (fn & 4 && a < b) || (fn & 2 && a == b);
        return;
    }
    o = c->forg[s] ? c->forg[s] : two ? c->forg[t] : 0;
    c->forg[d] = o;
    switch (fn) {
    case 0: if (D) setd(d, a + b); else sets(d, (f32)a + (f32)b); return;
    case 1: if (D) setd(d, a - b); else sets(d, (f32)a - (f32)b); return;
    case 2: if (D) setd(d, a * b); else sets(d, (f32)a * (f32)b); return;
    case 3: if (D) setd(d, a / b); else sets(d, (f32)a / (f32)b); return;
    case 4:
        if (a < 0)
            fault(FAULT_VALUE, o, 4, 0);
        if (D) setd(d, sqrt(a)); else sets(d, sqrtf((f32)a));
        return;
    case 5: if (D) setd(d, fabs(a)); else sets(d, fabsf((f32)a)); return;
    case 7: if (D) setd(d, -a); else sets(d, -(f32)a); return;
    case 12: case 13: case 14: case 15: to_word(d, s, a, fn - 12); return;
    case 32: sets(d, (f32)a); return;
    case 33: setd(d, a); return;
    case 36: to_word(d, s, a, c->fcsr & 3); return;
    }
    fault(FAULT_OTHER, 0, 0, w);
}

static u64 load64(u32 a) { return (u64)im_read(a, 4) << 32 | im_read(a + 4, 4); }
static void store64(u32 a, u64 v) { im_write(a, (u32)(v >> 32), 4); im_write(a + 4, (u32)v, 4); }

/* lwl, lwr, ldl, ldr and their stores, byte by byte: n bytes in the register, left or right part */
static void part(Cpu *c, u32 w, int n, int left, int store)
{
    u32 a = ea(RS, IMM, 1, 1, store), i, count = left ? n - (a & (n - 1)) : (a & (n - 1)) + 1;
    u64 v = (u64)c->r[RT];
    for (i = 0; i < count; i++) {
        int shift = left ? 8 * (n - 1) - 8 * i : 8 * i;
        u32 p = left ? a + i : a - i;
        if (store)
            im_write(p, (u32)(v >> shift) & 255, 1);
        else
            v = (v & ~(255ull << shift)) | (u64)im_read(p, 1) << shift;
    }
    if (!store)
        SET(RT, n == 4 ? W32(v) : (s64)v);
}

static void step(u32 w)
{
    Cpu *c = C;
    u32 pc = c->pc, a, target;
    s64 s = c->r[RS], t = c->r[RT];
    if (++steps > max_steps)
        fault(FAULT_STEPS, 0, 0, pc);
    switch (w >> 26) {
    case 0:
        switch (w & 63) {
        case 0x00: SETO(RD, W32((u32)t << SA), c->org[RT], c->size[RT] | (SA ? 0x80 : 0)); break;
        case 0x02: SETO(RD, W32((u32)t >> SA), c->org[RT], c->size[RT] | 0x80); break;
        case 0x03: SETO(RD, W32((s32)t >> SA), c->org[RT], c->size[RT] | 0x80); break;
        case 0x04: SET(RD, W32((u32)t << (s & 31))); break;
        case 0x06: SET(RD, W32((u32)t >> (s & 31))); break;
        case 0x07: SET(RD, W32((s32)t >> (s & 31))); break;
        case 0x08: slot(pc); jump((u32)s); return;
        case 0x09:
            target = (u32)s;
            a = c->org[RS];
            if (target != RETURN_PC && !(target >= itext_base[0] && target < itext_end[0])
                    && !(target >= itext_base[1] && target < itext_end[1]) && !(target >= 0x10001000 && target < 0x10030000))
                fault(FAULT_JUMP, a, c->size[RS], target);
            SET(RD, (s32)(pc + 8));
            call(pc, target);
            return;
        case 0x0F: break;
        case 0x10: SET(RD, c->hi); break;
        case 0x11: c->hi = s; break;
        case 0x12: SET(RD, c->lo); break;
        case 0x13: c->lo = s; break;
        case 0x14: SET(RD, (s64)((u64)t << (s & 63))); break;
        case 0x16: SET(RD, (s64)((u64)t >> (s & 63))); break;
        case 0x17: SET(RD, t >> (s & 63)); break;
        case 0x18: { s64 p = (s64)(s32)s * (s32)t; c->lo = W32(p); c->hi = W32(p >> 32); break; }
        case 0x19: { u64 p = (u64)(u32)s * (u32)t; c->lo = W32(p); c->hi = W32(p >> 32); break; }
        case 0x1A:
            if (!(s32)t || ((u32)s == 0x80000000u && (s32)t == -1))
                fault(FAULT_OTHER, c->org[RT], c->size[RT] | 0x80, pc);
            c->lo = (s32)s / (s32)t;
            c->hi = (s32)s % (s32)t;
            break;
        case 0x1B:
            if (!(u32)t)
                fault(FAULT_OTHER, c->org[RT], c->size[RT] | 0x80, pc);
            c->lo = W32((u32)s / (u32)t);
            c->hi = W32((u32)s % (u32)t);
            break;
        case 0x1C: case 0x1D: c->lo = (s64)((u64)s * (u64)t); break;    /* hi is not modelled */
        case 0x1E:
            if (!t || (s == (s64)(1ull << 63) && t == -1))
                fault(FAULT_OTHER, 0, 0, pc);
            c->lo = s / t;
            c->hi = s % t;
            break;
        case 0x1F:
            if (!t)
                fault(FAULT_OTHER, 0, 0, pc);
            c->lo = (s64)((u64)s / (u64)t);
            c->hi = (s64)((u64)s % (u64)t);
            break;
        case 0x20: case 0x21: set_sum(c, w, (u32)s + (u32)t); break;
        case 0x22: case 0x23: set_sum(c, w, (u32)s - (u32)t); break;
        case 0x24: SET(RD, s & t); break;
        case 0x25:
            if (RT == 0) SETO(RD, s, c->org[RS], c->size[RS]);
            else if (RS == 0) SETO(RD, t, c->org[RT], c->size[RT]);
            else SET(RD, s | t);
            break;
        case 0x26: SET(RD, s ^ t); break;
        case 0x27: SET(RD, ~(s | t)); break;
        case 0x2A: SET(RD, s < t); break;
        case 0x2B: SET(RD, (u64)s < (u64)t); break;
        case 0x2C: case 0x2D: SET(RD, (s64)((u64)s + (u64)t)); break;
        case 0x2E: case 0x2F: SET(RD, (s64)((u64)s - (u64)t)); break;
        case 0x38: SET(RD, (s64)((u64)t << SA)); break;
        case 0x3A: SET(RD, (s64)((u64)t >> SA)); break;
        case 0x3B: SET(RD, t >> SA); break;
        case 0x3C: SET(RD, (s64)((u64)t << (SA + 32))); break;
        case 0x3E: SET(RD, (s64)((u64)t >> (SA + 32))); break;
        case 0x3F: SET(RD, t >> (SA + 32)); break;
        default: fault(FAULT_OTHER, 0, 0, w);
        }
        break;
    case 1:
        switch (RT) {
        case 0: case 2: branch(w, s < 0, RT == 2); return;
        case 1: case 3: branch(w, s >= 0, RT == 3); return;
        case 0x11:
            if (RS == 0) {              /* bal */
                SET(31, (s32)(pc + 8));
                call(pc, pc + 4 + ((u32)IMM << 2));
                return;
            }
        }
        fault(FAULT_OTHER, 0, 0, w);
    case 2:
        slot(pc);
        jump((pc & 0xF0000000u) | (w & 0x3FFFFFF) << 2);
        return;
    case 3:
        SET(31, (s32)(pc + 8));
        call(pc, (pc & 0xF0000000u) | (w & 0x3FFFFFF) << 2);
        return;
    case 4: case 20: branch(w, s == t, w >> 26 == 20); return;
    case 5: case 21: branch(w, s != t, w >> 26 == 21); return;
    case 6: case 22: branch(w, s <= 0, w >> 26 == 22); return;
    case 7: case 23: branch(w, s > 0, w >> 26 == 23); return;
    case 8: case 9:
        if (RT == 29 && RS == 29 && IMM < 0 && IMM > -0x4000)   /* a new stack frame: nothing in it is set yet */
            for (a = (u32)s + IMM; a != (u32)s; a += 4) {
                int i;
                for (i = 0; i < 16 && below[i] != a; i++) ;
                if (i == 16)
                    im_write(a, junk, 4);
            }
        if (RT == 29)
            memset(below, 0, sizeof below);
        if (RT == 29 && RS == 29 && (u32)s + (u32)IMM < lowest_sp)
            lowest_sp = (u32)s + (u32)IMM;
        SETO(RT, W32((u32)s + (u32)IMM), c->org[RS], c->size[RS]); break;
    case 10: SET(RT, s < (s64)IMM); break;
    case 11: SET(RT, (u64)s < (u64)(s64)IMM); break;
    case 12: SET(RT, s & (w & 0xFFFF)); break;
    case 13: SETO(RT, s | (w & 0xFFFF), c->org[RS], c->size[RS]); break;
    case 14: SET(RT, s ^ (w & 0xFFFF)); break;
    case 15: SET(RT, W32(w << 16)); break;
    case 17:
        if (RS == 8) {
            branch(w, c->cc == (int)(w >> 16 & 1), w >> 17 & 1);
            return;
        }
        cop1(w);
        break;
    case 24: case 25: SET(RT, (s64)((u64)s + (u64)(s64)IMM)); break;
    case 32: a = ea(RS, IMM, 1, 1, 0); SETO(RT, (s8)im_read(a, 1), a, 1); break;
    case 33: a = ea(RS, IMM, 2, 2, 0); SETO(RT, (s16)im_read(a, 2), a, 2); break;
    case 35: a = ea(RS, IMM, 4, 4, 0); SETO(RT, W32(im_read(a, 4)), a, 4); break;
    case 36: a = ea(RS, IMM, 1, 1, 0); SETO(RT, im_read(a, 1), a, 1); break;
    case 37: a = ea(RS, IMM, 2, 2, 0); SETO(RT, im_read(a, 2), a, 2); break;
    case 39: a = ea(RS, IMM, 4, 4, 0); SETO(RT, (s64)(u64)im_read(a, 4), a, 4); break;
    case 55: a = ea(RS, IMM, 8, 8, 0); SET(RT, (s64)load64(a)); break;
    case 34: part(c, w, 4, 1, 0); break;
    case 38: part(c, w, 4, 0, 0); break;
    case 26: part(c, w, 8, 1, 0); break;
    case 27: part(c, w, 8, 0, 0); break;
    case 42: part(c, w, 4, 1, 1); break;
    case 46: part(c, w, 4, 0, 1); break;
    case 44: part(c, w, 8, 1, 1); break;
    case 45: part(c, w, 8, 0, 1); break;
    case 40: im_write(ea(RS, IMM, 1, 1, 1), (u32)t & 255, 1); break;
    case 41: im_write(ea(RS, IMM, 2, 2, 1), (u32)t & 0xFFFF, 2); break;
    case 43: im_write(ea(RS, IMM, 4, 4, 1), (u32)t, 4); break;
    case 63: store64(ea(RS, IMM, 8, 8, 1), (u64)t); break;
    case 47: break;
    case 49: a = ea(RS, IMM, 4, 4, 0); setw(RT, im_read(a, 4)); c->forg[RT] = a; break;
    case 53: a = ea(RS, IMM, 8, 8, 0); c->f[RT] = load64(a); c->forg[RT] = 0; break;
    case 57: im_write(ea(RS, IMM, 4, 4, 1), (u32)c->f[RT], 4); break;
    case 61: store64(ea(RS, IMM, 8, 8, 1), c->f[RT]); break;
    default: fault(FAULT_OTHER, 0, 0, w);
    }
    c->pc = pc + 4;
}

void interp(Cpu *c, u32 pc)
{
    memset(below, 0, sizeof below);
    c->pc = pc;
    while (c->pc != RETURN_PC) {
        u32 w = fetch(c->pc), at = c->pc;
        C = c;
        step(w);
        c->r[0] = 0;
        if (trace) {
            int t = w >> 26 ? w >> 16 & 31 : w >> 11 & 31, d = w >> 6 & 31;
            if (w >> 26 == 17 || w >> 26 == 49)
                printf("    %08X %08X f%u=%g f%u=%g %08X r%u=%08X\n", at, w, d, fs(d), t, fs(t), (u32)c->f[t], t, (u32)c->r[t]);
            else
                printf("    %08X %08X r%u=%08X\n", at, w, t, (u32)c->r[t]);
        }
    }
}
