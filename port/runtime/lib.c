/* Memory functions and the compiler's 64-bit helpers. */
#include <string.h>
#include "port.h"

void hle_bzero(u32 p, u32 n)                { memset(N64_PTR(p), 0, n); }
void hle_bcopy(u32 from, u32 to, u32 n)     { memmove(N64_PTR(to), N64_PTR(from), n); }
u32  hle_memcpy(u32 to, u32 from, u32 n)    { memmove(N64_PTR(to), N64_PTR(from), n); return to; }
u32  hle_strlen(u32 s)                      { return strlen(N64_PTR(s)); }

/* Division by zero: a break on the N64. */
u64 hle___ull_rshift(u64 a, u64 n) { return a >> (n & 63); }
u64 hle___ll_lshift(u64 a, u64 n)  { return a << (n & 63); }
u64 hle___ll_rshift(u64 a, u64 n)  { return (u64)((s64)a >> (n & 63)); }
u64 hle___ull_rem(u64 a, u64 b)    { return b ? a % b : a; }
u64 hle___ull_div(u64 a, u64 b)    { return b ? a / b : ~0ull; }
u64 hle___ll_rem(u64 a, u64 b)     { return b ? a % b : a; }
u64 hle___ll_div(u64 a, u64 b)     { return b ? (u64)((s64)a / (s64)b) : ~0ull; }
u64 hle___ll_mul(u64 a, u64 b)     { return a * b; }
u64 hle___ll_mod(u64 a, u64 b)
{
    if (!b) return a;
    s64 r = (s64)a % (s64)b;
    if ((r < 0 && (s64)b > 0) || (r > 0 && (s64)b < 0)) r += (s64)b;
    return (u64)r;
}
