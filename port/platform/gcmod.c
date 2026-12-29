/* Lays the changes made by port/tools/gcmod.py over what is read from the ROM: GameCube buttons in place of the N64's. */
#include <string.h>
#include "gc.h"
#include "../include/port.h"
#include "gcmod.h"

#define COUNT (sizeof mod_list / sizeof mod_list[0])

int mod_on = 1;

void mod_apply(u32 off, u8 *dst, u32 n)
{
    if (!mod_on || off + n <= mod_list[0].at) return;
    for (u32 i = 0; i < COUNT && mod_list[i].at < off + n; i++) {
        u32 at = mod_list[i].at, end = at + mod_list[i].size;
        if (end <= off) continue;
        u32 a = at > off ? at : off, b = end < off + n ? end : off + n;
        memcpy(dst + (a - off), mod_data + mod_list[i].from + (a - at), b - a);
    }
}
