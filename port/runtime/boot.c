/* What the N64 does from power-on to game_main: entrypoint, boot_main, osInitialize, thread 1 and thread 3. */
#include <string.h>
#include "rc.h"
#include "rt.h"

/* osTvType NTSC, osRomType cartridge, osRomBase, osResetType cold, osCicId, osVersion, osMemSize 4 MB, NMI buffer */
u32 rt_boot_vars[8] = { 1, 0, 0xB0000000, 0, 0x17D9, 0, 0x400000, 0 };

/* game segment: page table of compressed 4 KB pages, then the compressed data */
#define PAGE_TABLE   0x42450u
#define GAME_DATA    0x80082B20u
#define GAME_ROM_END 0x19EA88u

/* Tests set this to 1 to compare memory with an N64: the heap then has the block for the N64's code pages, which is not needed
 * here. It becomes the address of the block, filled with 0xBAD0C0DE. */
u32 rt_n64_heap, rt_n64_hole;

static u32 call(u32 f, u32 a0, u32 a1, u32 a2, u32 a3) { return rc_call(f, rt_thread_sp() - 0x40, a0, a1, a2, a3); }

void rt_boot(void)
{
#ifdef RT_STRICT
    /* N64 memory holds anything at power-on */
    for (u32 a = 0x80003100; a < N64_RAM_END; a += 4) W32(a) = 0xBAD0C0DE;
#endif
    rt_threads_init();
    /* first the disc drive has to work */
    rom_read(0, N64_PTR(N64_ROM_HEAD), 0x1000);
    rom_read(N64_BOOT_DATA & 0xFFFFFF, N64_PTR(N64_BOOT_DATA), N64_BOOT_DATA_END - N64_BOOT_DATA);
    memset(N64_PTR(N64_BOOT_DATA_END), 0, 0x16690);             /* entrypoint */
    W32(N64_AI_LEN) = 0;
    plat_map(RC_ISLAND_START, (void *)rc_island_data, rc_island_length);
    *(u64 *)N64_PTR(N64_CLOCK_RATE) = 46875000;                 /* osInitialize takes 3/4 of the bus clock */
    hle_osCreateThread(N64_IDLE_THREAD, 1, 0x100010F8, 0, 0x8002D8B0, 5);
}

/* thread 1 */
void hle_idle_thread_main(u32 arg)
{
    call(0x80004470, 0, 0, 0, 0);                               /* cart_dma_init */
    hle_osCreateThread(N64_LOADER_THREAD, 3, 0x10001194, arg, N64_IDLE_THREAD, 10);
    hle_osStartThread(N64_LOADER_THREAD);
    hle_osSetThreadPri(N64_IDLE_THREAD, 0);
    for (;;) if (!rt_poll()) plat_idle();
}

/* thread 3: loads the game data and runs the game */
void hle_loader_thread_main(u32 arg)
{
    (void)arg;
    memset(N64_PTR(0x80043B40), 0, N64_RAM_END - 0x80043B40);
    call(0x80003920, 0, 0, 0, 0);                               /* expansion_flag_clear */
    call(0x80003930, 0, 0, 0, 0);                               /* memory_limits_init */
    call(0x80003BD0, 0, 0, 0, 0);                               /* heap_init */
    W32(rt_thread_sp() - 0x40 + 0x10) = 0;                      /* fifth argument of heap_alloc */
    W32(0x8002AAE8) = call(0x80003C6C, 0x1ECC0, 0xFF, 3, 1);    /* two frame buffers */
    W32(rt_thread_sp() - 0x40 + 0x10) = 0;
    W32(0x8002AAEC) = call(0x80003C6C, 0x1ECC0, 0xFF, 3, 1);

    static u32 first[8] __attribute__((aligned(32)));
    rom_read(PAGE_TABLE, first, 4);
    u32 rom = PAGE_TABLE + first[0], size = GAME_ROM_END - rom;
    u32 packed = call(0x80003C40, size, 1, 2, 0);               /* heap_alloc_tagged */
    rom_read(rom, N64_PTR(packed), size);
    if (!hle_inflate_wrapper(packed, GAME_DATA, W32(0x8003809C))) plat_fatal("bad game data");
    call(0x80004074, packed, 0, 0, 0);                          /* heap_free */
    if (rt_n64_heap) {                                          /* the page pool, 235 pages, and its bit map */
        W32(rt_thread_sp() - 0x40 + 0x10) = 2;
        rt_n64_heap = call(0x80003C6C, 0xEB000, 0xFF, 4, 1);
        call(0x80003C40, 30, 0xFF, 0, 0);
        rt_n64_hole = call(0x80003C40, 16, 1, 2, 0);            /* freed again in textures.c, as something on the N64 does */
        for (u32 a = 0; a < 0xEB000; a += 4) W32(rt_n64_heap + a) = 0xBAD0C0DE;
    }
    call(0x15007830, 0, 0, 0, 0);                               /* game_main */
    plat_fatal("game_main returned");
}

void hle_trap(void)
{
    plat_fatal("the game stopped itself, code %08x", (unsigned)W32(N64_TRAP_CODE));
}
void hle_syscall_trap(void) { hle_trap(); }
