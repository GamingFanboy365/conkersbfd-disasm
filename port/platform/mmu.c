/* Address mapping. libogc uses block address translation register 0 (RAM, cached) and 1 (hardware registers, uncached RAM).
 * DBAT2: 0xA0000000 = RAM, cached (the N64's uncached addresses). DBAT3 stays free for the locked cache.
 * plat_map: a hardware page table for segment 0x10000000-0x1FFFFFFF, data only. */
#include <string.h>
#include <malloc.h>
#include "gc.h"
#include "../include/port.h"

#define TABLE 0x10000u
static u8 table[TABLE] __attribute__((aligned(0x10000)));
#define SEGMENT_ID 0x15u

#define SET_SPR(n, v) __asm__ volatile("mtspr %0,%1" ::"i"(n), "r"(v))

static void tlb_clear(void)
{
    for (u32 i = 0; i < 64; i++) __asm__ volatile("tlbie %0" ::"r"(i << 12));
    __asm__ volatile("sync; isync");
}

void mmu_init(void)
{
    u32 level = IRQ_Disable();
    memset(table, 0, sizeof table);
    DCFlushRange(table, sizeof table);
    __asm__ volatile("sync; isync");
    SET_SPR(540, 0);                /* DBAT2 upper: off while it changes */
    __asm__ volatile("isync");
    SET_SPR(541, 0x00000002u);      /* physical 0, cached, read/write */
    SET_SPR(540, 0xA0001FFFu);      /* 256 MB at 0xA0000000 */
    SET_SPR(25, (u32)MEM_VIRTUAL_TO_PHYSICAL(table));   /* SDR1: 64 KB table */
    __asm__ volatile("isync; mtsr 1,%0; isync" ::"r"(SEGMENT_ID));
    tlb_clear();
    IRQ_Restore(level);
}

void plat_map(u32 virt, void *memory, u32 length)
{
    u32 phys, level;
    if (virt >> 28 != 1 || virt & 0xFFF) plat_fatal("plat_map: address %08X is not possible", (unsigned)virt);
    if ((u32)memory & 0xFFF) {      /* only whole pages can be mapped: use a copy */
        void *copy = memalign(0x1000, (length + 0xFFF) & ~0xFFFu);
        if (!copy) plat_fatal("plat_map: no memory");
        memcpy(copy, memory, length);
        plat_log("plat_map: %08X is a copy, the memory given is not on a page boundary", (unsigned)virt);
        memory = copy;
    }
    phys = (u32)MEM_VIRTUAL_TO_PHYSICAL(memory);
    level = IRQ_Disable();
    for (u32 o = 0; o < length; o += 0x1000) {
        u32 va = virt + o, page = va >> 12 & 0xFFFF, first = SEGMENT_ID << 7 | (va >> 22 & 0x3F) | 0x80000000u;
        u32 *slot = 0;
        for (int second = 0; second < 2 && !slot; second++) {
            u32 hash = (SEGMENT_ID ^ page ^ (second ? 0xFFFFFFFFu : 0)) & (TABLE / 64 - 1);
            u32 *g = (u32 *)(table + hash * 64);
            for (int i = 0; i < 16 && !slot; i += 2)
                if (!(g[i] >> 31) || (g[i] & ~0x40u) == first) slot = g + i, first |= second ? 0x40 : 0;
        }
        if (!slot) { IRQ_Restore(level); plat_fatal("plat_map: page table is full"); }
        slot[0] = 0;
        __asm__ volatile("sync");
        slot[1] = (phys + o) | 0x192;   /* referenced, changed, coherent off, read/write */
        __asm__ volatile("sync");
        slot[0] = first;
        DCFlushRange(slot, 8);
        __asm__ volatile("tlbie %0; sync" ::"r"(va));
    }
    tlb_clear();
    IRQ_Restore(level);
}
