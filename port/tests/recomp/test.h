#ifndef TEST_H
#define TEST_H
#include "interp.h"
/* in, out, wide: registers that go in, come out, and come out with 64 bits (bits 0-31 general, 32-63 floating point).
 * wide_in: registers that go in with 64 bits. weak: v0 is only returned because a caller through a pointer might want it */
typedef struct { u32 addr; const char *name; void (*run)(const Cpu *in, Cpu *out); u64 in, out, wide, wide_in; u32 weak; } TestFn;
typedef struct { u32 addr; const char *name, *ret, *args; } TestHle;
extern const TestFn test_fns[];
extern const TestHle test_hles[];
extern const u32 test_fn_count, test_hle_count, test_hooks[], test_hook_count;
u64 test_hle(u32 index, const u32 *words, u32 count, int interpreted);
void test_hook(u32 address, const u32 *words);
#endif
