#include <string.h>
#include "gc.h"

static void block(u32 *h, const u32 *p)
{
    u32 w[16], a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
    memcpy(w, p, 64);
#define ROL(x, n) ((x) << (n) | (x) >> (32 - (n)))
#define W(i) (w[(i) & 15] = ROL(w[((i) + 13) & 15] ^ w[((i) + 8) & 15] ^ w[((i) + 2) & 15] ^ w[(i) & 15], 1))
#define STEP(f, k, x) { u32 t = ROL(a, 5) + (f) + e + (k) + (x); e = d; d = c; c = ROL(b, 30); b = a; a = t; }
    for (int i = 0; i < 16; i++) STEP((b & c) | (~b & d), 0x5A827999, w[i])
    for (int i = 16; i < 20; i++) STEP((b & c) | (~b & d), 0x5A827999, W(i))
    for (int i = 20; i < 40; i++) STEP(b ^ c ^ d, 0x6ED9EBA1, W(i))
    for (int i = 40; i < 60; i++) STEP((b & c) | (b & d) | (c & d), 0x8F1BBCDC, W(i))
    for (int i = 60; i < 80; i++) STEP(b ^ c ^ d, 0xCA62C1D6, W(i))
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
}

void sha1_init(Sha1 *s)
{
    static const u32 start[5] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 };
    memcpy(s->h, start, sizeof start);
    s->count = 0;
}

void sha1_add(Sha1 *s, const void *data, u32 n)
{
    const u8 *p = data;
    s->count += n;
    for (; n >= 64; n -= 64, p += 64) block(s->h, (const u32 *)p);
    memcpy(s->rest, p, n);
}

void sha1_end(Sha1 *s, u32 out[5])
{
    u32 n = s->count & 63;
    s->rest[n++] = 0x80;
    memset(s->rest + n, 0, 64 - n);
    if (n > 56) { block(s->h, (u32 *)s->rest); memset(s->rest, 0, 64); }
    ((u32 *)s->rest)[14] = s->count >> 29;
    ((u32 *)s->rest)[15] = s->count << 3;
    block(s->h, (u32 *)s->rest);
    memcpy(out, s->h, 20);
}
