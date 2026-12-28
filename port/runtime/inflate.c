/* Raw deflate (RFC 1951) for the game's compressed blocks. Replaces the game's own routine.
 *
 * Reads 32 bits at a time and at most 4 bytes past the end of the stream. Writes exactly the output, never past it: the
 * game packs other data right behind. Uses static tables, so only one thread at a time may be in here; no system call
 * is made on the way, so that is always true. */
#include <string.h>
#include "rt.h"

#define LIT_BITS  10
#define DIST_BITS 8
/* Table entry: bits 0-4 code length to drop, bits 5-8 number of extra bits, bits 9-11 kind, bits 16-31 value.
 * For KIND_SUB the value is the index of a second table and the extra field its size in bits. */
enum { KIND_LIT = 0, KIND_LEN = 1 << 9, KIND_END = 2 << 9, KIND_SUB = 3 << 9, KIND_BAD = 4 << 9 };
#define KIND(e)  ((e) & (7 << 9))
#define DROP(e)  ((e) & 31)
#define EXTRA(e) ((e) >> 5 & 15)

static u32 lit_table[(1 << LIT_BITS) + 1400], dist_table[(1 << DIST_BITS) + 800];
static u32 fixed_lit[1 << 9], fixed_dist[1 << 5];
static int fixed_ready;

static const u16 len_base[29] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 };
static const u8 len_extra[29] = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 };
static const u16 dist_base[30] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,
                                   8193,12289,16385,24577 };

static inline u32 le32(const u8 *p)
{
#ifdef __PPC__
    u32 v;
    __asm__("lwbrx %0,0,%1" : "=r"(v) : "r"(p), "m"(*(const u8 (*)[4])p));
    return v;
#else
    return p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24;
#endif
}

enum { FOR_LIT, FOR_DIST, FOR_CODES };

static u32 entry(int what, int sym)
{
    if (what == FOR_CODES) return (u32)sym << 16;
    if (what == FOR_DIST) return sym < 30 ? (u32)dist_base[sym] << 16 | (sym < 4 ? 0 : (sym >> 1) - 1) << 5 : KIND_BAD;
    if (sym < 256) return (u32)sym << 16 | KIND_LIT;
    if (sym == 256) return KIND_END;
    return sym < 286 ? (u32)len_base[sym - 257] << 16 | len_extra[sym - 257] << 5 | KIND_LEN : KIND_BAD;
}

/* canonical code lengths -> table; 0 on success */
static int build(u32 *table, int bits, int room, const u8 *len, int n, int what)
{
    u16 count[16] = {0}, next[16], order[320];
    int left = 1, code = 0, used = 1 << bits;
    for (int i = 0; i < n; i++) count[len[i]]++;
    if (count[0] == n) { for (int i = 0; i < used; i++) table[i] = KIND_BAD; return 0; }   /* no codes: fine if unused */
    count[0] = 0;
    for (int i = 1; i < 16; i++) { left = left * 2 - count[i]; if (left < 0) return 1; }
    next[1] = 0;
    for (int i = 1; i < 15; i++) next[i + 1] = next[i] + count[i];
    int total = next[15] + count[15];
    for (int i = 0; i < n; i++) if (len[i]) order[next[len[i]]++] = i;
    if (left) for (int i = 0; i < used; i++) table[i] = KIND_BAD;
    int l = 1, seen = 0, sub_bits = 0, sub_at = 0;
    u32 sub_key = ~0u;
    for (int k = 0; k < total; k++) {
        while (seen == count[l]) { l++; code <<= 1; seen = 0; }
        u32 rev = 0;
        for (int i = 0; i < l; i++) rev |= (u32)(code >> i & 1) << (l - 1 - i);
        u32 e = entry(what, order[k]);
        if (l <= bits) {
            for (int i = rev; i < 1 << bits; i += 1 << l) table[i] = e | l;
        } else {
            u32 key = rev & ((1u << bits) - 1);
            if (key != sub_key) {
                /* second table: big enough for the codes that share these first bits */
                int space = 1 << (l - bits), here = count[l] - seen, ll = l;
                sub_bits = l - bits;
                while (space - here > 0 && ll < 15) { space = (space - here) * 2; ll++; sub_bits++; here = count[ll]; }
                sub_key = key; sub_at = used; used += 1 << sub_bits;
                if (used > room) return 1;
                for (int i = sub_at; i < used; i++) table[i] = KIND_BAD;
                table[key] = (u32)sub_at << 16 | sub_bits << 5 | KIND_SUB | bits;
            }
            for (int i = rev >> bits; i < 1 << sub_bits; i += 1 << (l - bits)) table[sub_at + i] = e | (l - bits);
        }
        code++; seen++;
    }
    return 0;
}

static void make_fixed(void)
{
    u8 len[288];
    memset(len, 8, 144); memset(len + 144, 9, 112); memset(len + 256, 7, 24); memset(len + 280, 8, 8);
    build(fixed_lit, 9, 1 << 9, len, 288, FOR_LIT);
    memset(len, 5, 32);
    build(fixed_dist, 5, 1 << 5, len, 32, FOR_DIST);
    fixed_ready = 1;
}

#define REFILL()  do { hold |= le32(in) << have; in += (31 - have) >> 3; have |= 24; } while (0)
#define TAKE(n)   (hold >>= (n), have -= (n))

/* returns the number of bytes written, 0 when the data is bad */
static u32 inflate(const u8 *in, u8 *start, u8 *end)
{
    u32 hold = 0, have = 0, last;
    u8 *out = start;
    if (!fixed_ready) make_fixed();
    do {
        REFILL();
        last = hold & 1;
        u32 type = hold >> 1 & 3;
        TAKE(3);
        const u32 *lit, *dist;
        u32 lit_mask, dist_mask;
        if (type == 0) {
            TAKE(have & 7);
            in -= have >> 3; hold = have = 0;
            u32 n = in[0] | in[1] << 8;
            if ((n ^ (in[2] | in[3] << 8)) != 0xFFFF || n > (u32)(end - out)) return 0;
            memmove(out, in + 4, n);
            in += 4 + n; out += n;
            continue;
        } else if (type == 1) {
            lit = fixed_lit; dist = fixed_dist; lit_mask = 511; dist_mask = 31;
        } else if (type == 2) {
            static const u8 order[19] = { 16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15 };
            static u32 codes[128];
            u8 len[320 + 16];
            u32 nlit = (hold & 31) + 257, ndist = (hold >> 5 & 31) + 1, ncode = (hold >> 10 & 15) + 4, i;
            TAKE(14);
            if (nlit > 286 || ndist > 30) return 0;
            memset(len, 0, 19);
            for (i = 0; i < ncode; i++) { if (have < 3) REFILL(); len[order[i]] = hold & 7; TAKE(3); }
            if (build(codes, 7, 128, len, 19, FOR_CODES)) return 0;
            for (i = 0; i < nlit + ndist; ) {
                if (have < 14) REFILL();
                u32 e = codes[hold & 127], sym = e >> 16, n, v = 0;
                if (KIND(e) == KIND_BAD) return 0;
                TAKE(DROP(e));
                if (sym < 16) { len[i++] = sym; continue; }
                if (sym == 16) { if (!i) return 0; v = len[i - 1]; n = 3 + (hold & 3); TAKE(2); }
                else if (sym == 17) { n = 3 + (hold & 7); TAKE(3); }
                else { n = 11 + (hold & 127); TAKE(7); }
                if (i + n > nlit + ndist) return 0;
                while (n--) len[i++] = v;
            }
            if (build(lit_table, LIT_BITS, sizeof lit_table / 4, len, nlit, FOR_LIT)) return 0;
            if (build(dist_table, DIST_BITS, sizeof dist_table / 4, len + nlit, ndist, FOR_DIST)) return 0;
            lit = lit_table; dist = dist_table; lit_mask = (1 << LIT_BITS) - 1; dist_mask = (1 << DIST_BITS) - 1;
        } else return 0;

        for (;;) {
            u32 e;
            REFILL();
            e = lit[hold & lit_mask];
            if (KIND(e) == KIND_LIT) {
                /* 24 bits are enough for two literals of the first table */
                if (out == end) return 0;
                TAKE(DROP(e)); *out++ = e >> 16;
                e = lit[hold & lit_mask];
                if (KIND(e) == KIND_LIT) {
                    if (out == end) return 0;
                    TAKE(DROP(e)); *out++ = e >> 16;
                    continue;
                }
                REFILL();
            }
            if (KIND(e) == KIND_SUB) { TAKE(DROP(e)); e = lit[(e >> 16) + (hold & ((1u << EXTRA(e)) - 1))]; }
            TAKE(DROP(e));
            if (KIND(e) != KIND_LEN) {
                if (KIND(e) == KIND_LIT) { if (out == end) return 0; *out++ = e >> 16; continue; }
                if (KIND(e) == KIND_END) break;
                return 0;
            }
            u32 n = (e >> 16) + (hold & ((1u << EXTRA(e)) - 1));
            TAKE(EXTRA(e));
            REFILL();
            e = dist[hold & dist_mask];
            if (KIND(e) == KIND_SUB) { TAKE(DROP(e)); e = dist[(e >> 16) + (hold & ((1u << EXTRA(e)) - 1))]; }
            TAKE(DROP(e));
            if (KIND(e) == KIND_BAD) return 0;
            if (have < 13) REFILL();
            u32 d = (e >> 16) + (hold & ((1u << EXTRA(e)) - 1));
            TAKE(EXTRA(e));
            if (d > (u32)(out - start) || n > (u32)(end - out)) return 0;
            const u8 *from = out - d;
            if (d == 1) { memset(out, *from, n); out += n; continue; }
            if (d >= 4) for (; n >= 4; n -= 4, out += 4, from += 4) {
                u32 w;
                __builtin_memcpy(&w, from, 4);
                __builtin_memcpy(out, &w, 4);
            }
            while (n--) *out++ = *from++;
        }
    } while (!last);
    return out - start;
}

/* src: 32-bit size, or the two bytes 11 72, then the deflate stream. limit: end of the memory that may be written. */
u32 hle_inflate_wrapper(u32 src, u32 dst, u32 limit)
{
    const u8 *in = N64_PTR(src);
    u8 *out = N64_PTR(dst), *end = N64_PTR(limit);
    if (src > dst && src < limit) end = N64_PTR(src);       /* never write over data that is still to be read */
    in += in[0] == 0x11 && in[1] == 0x72 ? 2 : 4;
    return inflate(in, out, end);
}
u32 hle_inflate_block_data(u32 src, u32 dst, u32 limit) { return hle_inflate_wrapper(src, dst, limit); }
