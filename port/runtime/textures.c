/* Texture loading: a faster way to a texture's ROM address, and notice to the ROM cache before a model's textures are read. */
#include "rt.h"

#define TEXTURES     7762
#define SIZE_TABLE   0x80091D20u    /* u16 stored size of each texture, never changed by the game */
#define TEXTURE_BASE 0x1A37E0u
#define TEXTURE_SLOT 0x800B0E58u    /* address of each loaded texture, -1 if it is not in memory */

static u32 start[TEXTURES / 32 + 1];

/* the game adds up all sizes before the texture on every load */
u32 hle_texture_rom_address(u32 number)
{
    const u16 *size = N64_PTR(SIZE_TABLE);
    if ((s32)number <= 0) return TEXTURE_BASE;
    if (number >= TEXTURES) number = TEXTURES;
    if (!start[0]) {
        u32 at = TEXTURE_BASE;
        for (u32 i = 0; i <= TEXTURES; i++) {
            if (i % 32 == 0) start[i / 32] = at;
            if (i < TEXTURES) at += size[i];
        }
    }
    u32 at = start[number / 32];
    for (u32 i = number & ~31u; i < number; i++) at += size[i];
    return at;
}

/* a0: display list. Every "set texture image" command (0xFD) with a texture number becomes a read of that texture. */
void hook_display_list_load_textures(u32 list, u32 a1, u32 a2, u32 a3)
{
    static u8 wanted[TEXTURES / 8 + 1];
    u32 low = TEXTURES, high = 0, from = 0, to = 0;
    (void)a1; (void)a2; (void)a3;
    for (const u32 *c = N64_PTR(list); c[0] >> 24 != 0xDF; c += 2) {
        if (c[0] >> 24 != 0xFD || c[1] & 0x0F000000 || c[1] >= 0x06000000) continue;
        u32 n = c[1] & 0x3FFFFF;
        if (n >= TEXTURES || W32(TEXTURE_SLOT + 4 * n) != 0xFFFFFFFF) continue;
        wanted[n / 8] |= 1 << (n & 7);
        if (n < low) low = n;
        if (n > high) high = n;
    }
    for (u32 n = low; n <= high && low < TEXTURES; n++) {
        if (!(wanted[n / 8] >> (n & 7) & 1)) continue;
        wanted[n / 8] &= ~(1 << (n & 7));
        u32 at = hle_texture_rom_address(n), end = at + ((const u16 *)N64_PTR(SIZE_TABLE))[n];
        if (to && at - to < 0x1000) { to = end; continue; }
        if (to) rom_hint(from, to - from);
        from = at; to = end;
    }
    if (to) rom_hint(from, to - from);
}
