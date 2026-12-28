/* Texture loading: a faster way to a texture's ROM address, and notice to the ROM cache before a model's textures are read. */
#include <string.h>
#include "rc.h"
#include "rt.h"

register u32 n64_sp __asm__("r14");     /* the game's stack pointer, see rc.h */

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

/* The first four bytes of each stored texture are its unpacked size. The game makes 7762 small reads all over the 9 MB for
 * them. One pass in order is much faster from a disc or card, and the table is kept for the next start. */
#define UNPACKED_SIZES 0x800B87A0u
#define PIECE          0x8000u
#define NOTE_MARK      0x54535A31u          /* "TSZ1": change it when the format changes */

typedef struct { u32 mark, sum; u16 size[TEXTURES]; } SizeNote;

/* also covers the table of stored sizes, so that the note of another ROM does not fit */
static u32 note_sum(const u16 *unpacked)
{
    const u16 *stored = N64_PTR(SIZE_TABLE);
    u32 sum = NOTE_MARK;
    for (u32 i = 0; i < TEXTURES; i++) sum = (sum ^ unpacked[i] ^ (u32)stored[i] << 16) * 0x01000193 + 1;
    return sum;
}

static void read_unpacked_sizes(u16 *out)
{
    static u8 piece[PIECE] __attribute__((aligned(32)));
    const u16 *size = N64_PTR(SIZE_TABLE);
    u32 at = TEXTURE_BASE, have = 0;                    /* piece holds the ROM from have to have + PIECE */
    for (u32 i = 0; i < TEXTURES; i++) {
        u32 low = 0;
        for (u32 a = at + 2; a < at + 4; a++) {         /* the upper half is always 0 */
            u32 want = a & ~(PIECE - 1);
            if (want != have) { rom_read(want, piece, PIECE); have = want; }
            low = low << 8 | piece[a - want];
        }
        out[i] = low;
        at += size[i];
    }
}

void hle_texture_unpacked_sizes_init(void)
{
    static SizeNote note __attribute__((aligned(32)));
    if (!rom_note_read(&note, sizeof note) || note.mark != NOTE_MARK || note.sum != note_sum(note.size)) {
        read_unpacked_sizes(note.size);
        note.mark = NOTE_MARK;
        note.sum = note_sum(note.size);
        rom_note_write(&note, sizeof note);
    }
    memcpy(N64_PTR(UNPACKED_SIZES), note.size, sizeof note.size);
    /* the game's 16-byte buffer: taking and freeing it changes how the heap is divided */
    u32 sp = n64_sp - 0x20;
    if (rt_n64_hole) rc_call(0x80004074, sp, rt_n64_hole, 0, 0, 0);
    rc_call(0x80004074, sp, rc_call(0x80003C40, sp, 0x10, 1, 2, 0), 0, 0, 0);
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
