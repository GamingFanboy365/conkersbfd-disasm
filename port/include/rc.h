/* Operations used by the generated code (cbfd/recomp.py, build/gc/gen).
 *
 * N64 memory is at its own addresses and both machines are big-endian, so a load or store is a plain one.
 * The N64 stack pointer lives in r14 everywhere in generated code; r14 is a saved register in the PowerPC ABI, so C code
 * that is called from here keeps it.
 *
 * PORT_STRICT checks the address and alignment of every access and the value of every float to integer conversion. */
#ifndef RC_H
#define RC_H
#include "port.h"

/* Call N64 code by its N64 address with a given N64 stack. Returns v0. */
u32 rc_call(u32 n64_function_address, u32 sp, u32 a0, u32 a1, u32 a2, u32 a3);
/* C function for an N64 code address (0x15......, 0x1000.... or 0x8000....); stops with a message if there is none. */
void *rc_find(u32 n64_address);
void rc_trap(u32 n64_address) __attribute__((noreturn, cold));
void rc_badjump(u32 n64_address, u32 value) __attribute__((noreturn, cold));
/* Name of an N64 function, for messages: the function that holds the address, or "?". */
const char *rc_name(u32 n64_address);
/* Name and N64 address of the generated function that holds a PowerPC address, or 0. */
const char *rc_name_of_pc(u32 powerpc_address, u32 *n64_address);

/* Data that N64 code reads at addresses inside the game segment. Whole 4 KB pages from RC_ISLAND_START: the runtime calls
 * plat_map(RC_ISLAND_START, (void *)rc_island_data, rc_island_length) before the first game function. */
#define RC_ISLAND_START 0x150A9000u
extern const u8 rc_island_data[];
extern const u32 rc_island_length;

typedef union { u32 w; f32 f; f64 d; u64 ud; } RcReg;
extern RcReg rc_x[64];          /* extra results of hand-written functions, only used between a return and the caller */

#ifdef RC_GENERATED

register u32 SP __asm__("r14");
extern u32 rt_boot_vars[8];

#define RC_ALIAS __attribute__((__may_alias__))
typedef u32 RC_ALIAS mu32; typedef s16 RC_ALIAS ms16; typedef u16 RC_ALIAS mu16; typedef u64 RC_ALIAS mu64;
typedef f32 RC_ALIAS mf32; typedef f64 RC_ALIAS mf64;
typedef struct { u32 un_; } __attribute__((__packed__, __may_alias__)) uu32;
typedef struct { u64 un_; } __attribute__((__packed__, __may_alias__)) uu64;
typedef u64 __attribute__((__may_alias__, __aligned__(4))) au64;
typedef f64 __attribute__((__may_alias__, __aligned__(4))) af64;
#define RC_INLINE static inline __attribute__((__always_inline__))

#ifdef PORT_STRICT
void rc_bad_access(u32 address, u32 size, const char *function) __attribute__((noreturn, cold));
void rc_bad_value(f64 value, const char *function) __attribute__((noreturn, cold));
extern u32 rc_island_start, rc_island_end;
RC_INLINE u32 rc_check(u32 a, u32 n, u32 align, const char *f)
{
    u32 p = a & 0xDFFFFFFFu;    /* 0xA....... mirrors 0x8....... */
    if (__builtin_expect((a & (align - 1)) || !((p >= 0x80003100u && p <= 0x80400000u - n)
        || (a >= rc_island_start && a + n <= rc_island_end) || (a >= (u32)rt_boot_vars && a + n <= (u32)(rt_boot_vars + 8))), 0))
        rc_bad_access(a, n, f);
    return a;
}
#define RC_ADDR(b, o, n, al) rc_check((u32)(b) + (o), n, al, __func__ + 2)
#else
#define RC_ADDR(b, o, n, al) ((u32)(b) + (o))
#endif

#define LB(b, o)  (*(s8 *)RC_ADDR(b, o, 1, 1))
#define LBU(b, o) (*(u8 *)RC_ADDR(b, o, 1, 1))
#define LH(b, o)  (*(ms16 *)RC_ADDR(b, o, 2, 2))
#define LHU(b, o) (*(mu16 *)RC_ADDR(b, o, 2, 2))
#define LW(b, o)  (*(mu32 *)RC_ADDR(b, o, 4, 4))
#define LWU(b, o) (*(mu32 *)RC_ADDR(b, o, 4, 4))
#define LD(b, o)  (*(au64 *)RC_ADDR(b, o, 8, 8))
#define LF(b, o)  (*(mf32 *)RC_ADDR(b, o, 4, 4))
#define LFD(b, o) (*(af64 *)RC_ADDR(b, o, 8, 8))
#define ULW(b, o) (((uu32 *)RC_ADDR(b, o, 4, 1))->un_)
#define ULD(b, o) (((uu64 *)RC_ADDR(b, o, 8, 1))->un_)
#define SB(b, o, v)  (*(u8 *)RC_ADDR(b, o, 1, 1) = (u8)(v))
#define SH(b, o, v)  (*(mu16 *)RC_ADDR(b, o, 2, 2) = (u16)(v))
#define SW(b, o, v)  (*(mu32 *)RC_ADDR(b, o, 4, 4) = (u32)(v))
#define SD(b, o, v)  (*(au64 *)RC_ADDR(b, o, 8, 8) = (u64)(v))
#define SF(b, o, v)  (*(mf32 *)RC_ADDR(b, o, 4, 4) = (v))
#define SFD(b, o, v) (*(af64 *)RC_ADDR(b, o, 8, 8) = (v))
#define USW(b, o, v) (((uu32 *)RC_ADDR(b, o, 4, 1))->un_ = (u32)(v))
#define USD(b, o, v) (((uu64 *)RC_ADDR(b, o, 8, 1))->un_ = (u64)(v))
#define RC_LWL(b, o, r) rc_lwl(RC_ADDR(b, o, 1, 1), (u32)(r))
#define RC_LWR(b, o, r) rc_lwr(RC_ADDR(b, o, 1, 1), (u32)(r))
#define RC_SWL(b, o, r) rc_swl(RC_ADDR(b, o, 1, 1), (u32)(r))
#define RC_SWR(b, o, r) rc_swr(RC_ADDR(b, o, 1, 1), (u32)(r))

/* The upper half of a constant address, hidden from the compiler: `lis` and a load with offset instead of `lis`, `ori`, load. */
#ifdef RC_PLAIN_ADDRESS
#define RC_HI(x) ((u32)(x) << 16)
#else
RC_INLINE __attribute__((__const__)) u32 rc_hi_(const u32 x) { u32 r; __asm__("lis %0,%1" : "=b"(r) : "i"(x)); return r; }
#define RC_HI(x) rc_hi_(x)
#endif

/* Half of an unaligned pair whose other half is missing */
RC_INLINE u32 rc_lwl(u32 a, u32 r) { u32 s = (a & 3) * 8, w = *(mu32 *)(a & ~3u); return s ? w << s | (r & ((1u << s) - 1)) : w; }
RC_INLINE u32 rc_lwr(u32 a, u32 r) { u32 s = 24 - (a & 3) * 8, w = *(mu32 *)(a & ~3u); return s ? w >> s | (r & ~(0xFFFFFFFFu >> s)) : w; }
RC_INLINE void rc_swl(u32 a, u32 r) { u32 i, n = 4 - (a & 3); for (i = 0; i < n; i++) ((u8 *)a)[i] = (u8)(r >> (24 - 8 * i)); }
RC_INLINE void rc_swr(u32 a, u32 r) { u32 i, n = (a & 3) + 1; for (i = 0; i < n; i++) ((u8 *)a)[-(s32)i] = (u8)(r >> (8 * i)); }

RC_INLINE f32 RC_FLOAT(u32 x) { union { u32 w; f32 f; } u; u.w = x; return u.f; }
RC_INLINE u32 RC_BITS(f32 x) { union { u32 w; f32 f; } u; u.f = x; return u.w; }
RC_INLINE f64 RC_DOUBLE(u64 x) { union { u64 w; f64 f; } u; u.w = x; return u.f; }
RC_INLINE u64 RC_DBITS(f64 x) { union { u64 w; f64 f; } u; u.f = x; return u.w; }
#define RC_PAIR(h, l) ((u64)(u32)(h) << 32 | (u32)(l))
#define RC_W(x) ((s64)(s32)(x))
#define RC_FABS(x) __builtin_fabsf(x)
#define RC_DABS(x) __builtin_fabs(x)

/* Division: divw gives some value and no exception where the N64 result is undefined */
/* Division by zero, and 0x80000000 / -1: both processors' manuals leave the result open. These are the values that N64
 * emulators use; no measurement on a console was found. The game depends on them:
 * collision_heights_at divides by the width of a triangle, which is 0 when it stands upright */
RC_INLINE u32 rc_div_(u32 a, u32 b)
{
    u32 q;
    if (__builtin_expect(b + 1 <= 1, 0)) return b ? 0 - a : (s32)a < 0 ? 1 : 0xFFFFFFFFu;
    __asm__("divw %0,%1,%2" : "=r"(q) : "r"(a), "r"(b));
    return q;
}
RC_INLINE u32 rc_divu_(u32 a, u32 b)
{
    u32 q;
    if (__builtin_expect(!b, 0)) return 0xFFFFFFFFu;
    __asm__("divwu %0,%1,%2" : "=r"(q) : "r"(a), "r"(b));
    return q;
}
#define RC_DIV(a, b)  (__builtin_constant_p(b) && (b) && (b) != 0xFFFFFFFFu ? (u32)((s32)(a) / (s32)((b) ? (b) : 1)) : rc_div_(a, b))
#define RC_DIVU(a, b) (__builtin_constant_p(b) && (b) ? (a) / ((b) ? (b) : 1) : rc_divu_(a, b))
#ifdef PORT_STRICT
#define RC_DIVCHECK(pc) rc_trap(pc)
#else
#define RC_DIVCHECK(pc) ((void)0)
#endif

/* Conversions. A value that does not fit stops the N64 with an exception; cvt.w with exceptions off gives 0x7FFFFFFF and a flag. */
#ifdef PORT_STRICT
#define RC_RANGE(x) do { if (!((x) >= -2147483648.0 && (x) < 2147483648.0)) rc_bad_value(x, __func__); } while (0)
#else
#define RC_RANGE(x) ((void)0)
#endif
RC_INLINE u32 rc_truncd(f64 x) { union { f64 f; u32 w[2]; } u; __asm__("fctiwz %0,%1" : "=d"(u.f) : "d"(x)); return u.w[1]; }
RC_INLINE u32 rc_roundd(f64 x) { union { f64 f; u32 w[2]; } u; __asm__("fctiw %0,%1" : "=d"(u.f) : "d"(x)); return u.w[1]; }
RC_INLINE u32 rc_truncf(f32 x) { union { f64 f; u32 w[2]; } u; __asm__("fctiwz %0,%1" : "=d"(u.f) : "f"(x)); return u.w[1]; }
RC_INLINE u32 rc_roundf(f32 x) { union { f64 f; u32 w[2]; } u; __asm__("fctiw %0,%1" : "=d"(u.f) : "f"(x)); return u.w[1]; }
RC_INLINE f32 rc_itof(u32 x)
{
    union { u32 w[2]; f64 d; } u;
    f32 r;
    u.w[0] = 0x43300000u;
    u.w[1] = x ^ 0x80000000u;
    __asm__("fsubs %0,%1,%2" : "=f"(r) : "d"(u.d), "d"(4503601774854144.0));
    return r;
}
RC_INLINE u32 rc_floorf(f32 x) { u32 r = rc_truncf(x); return r - (rc_itof(r) > x); }
RC_INLINE u32 rc_ceilf(f32 x) { u32 r = rc_truncf(x); return r + (rc_itof(r) < x); }
RC_INLINE u32 rc_floord(f64 x) { u32 r = rc_truncd(x); return r - ((f64)(s32)r > x); }
RC_INLINE u32 rc_ceild(f64 x) { u32 r = rc_truncd(x); return r + ((f64)(s32)r < x); }
/* FCSR after cvt.w: the invalid operation flag is all the game looks at */
#define rc_cvtflagsf(x, c) ((x) >= 2147483648.0f || !((x) >= -2147483648.0f) ? ((c) | 0x40u) : (c))
#define rc_cvtflagsd(x, c) ((x) >= 2147483647.5 || !((x) >= -2147483648.5) ? ((c) | 0x40u) : (c))
RC_INLINE u32 rc_cvtwf(f32 x, u32 c) { return (c & 3) == 0 ? rc_roundf(x) : (c & 3) == 1 ? rc_truncf(x) : (c & 3) == 2 ? rc_ceilf(x) : rc_floorf(x); }

/* Square root, rounded as on the N64: an estimate, Newton's method in double precision, one rounding at the end */
RC_INLINE f64 rc_sqrtd(f64 x)
{
    f64 r, h;
    if (__builtin_expect(!(x > 0.0), 0))
        return x;
    __asm__("frsqrte %0,%1" : "=d"(r) : "d"(x));
    h = x * 0.5;
    r = r * (1.5 - h * r * r);
    r = r * (1.5 - h * r * r);
    r = r * (1.5 - h * r * r);
    r = x * r;
    return r + (x - r * r) * 0.5 / r;
}
RC_INLINE f32 rc_sqrtf(f32 x)
{
    f64 r, h, d = x;
    if (__builtin_expect(!(x > 0.0f), 0))
        return x;
    __asm__("frsqrte %0,%1" : "=d"(r) : "d"(d));
    h = d * 0.5;
    r = r * (1.5 - h * r * r);
    r = r * (1.5 - h * r * r);
    r = r * (1.5 - h * r * r);
    r = r * (1.5 - h * r * r);
    return (f32)(d * r);
}

/* Function table: two-level perfect hash of the address without its segment bits */
extern const u16 rc_hash1[];
typedef struct { u32 key; void *fn; } RcFn;
extern const RcFn rc_hash2[];
#include "rc_hash.h"
/* recomp.py --capture: function `index` has been called often enough (port/tests/recomp/capture.c) */
extern u32 *rc_left;
void rc_enter(u32 index, u32 address, u64 registers, const u64 *values);

RC_INLINE void *rc_lookup(u32 a)
{
    u32 k = a & 0x01FFFFFFu, h = k >> 2;
    const RcFn *e = &rc_hash2[(h + rc_hash1[(h * RC_HASH_MUL) >> RC_HASH_SHIFT]) & RC_HASH_MASK];
    if (__builtin_expect(e->key != k, 0))
        return rc_find(a);
    return e->fn;
}
#endif /* RC_GENERATED */
#endif
