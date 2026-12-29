/* Shared interface of the GameCube port. See port/README.md.
 *
 * N64 memory is mapped 1:1: N64 0x80000000-0x803FFFFF is the same address on the GameCube, and the port itself is
 * linked at 0x80400000 or above. Both machines are big-endian, so an N64 pointer is used as it is. */
#ifndef PORT_H
#define PORT_H
#include <stdint.h>
#include <stddef.h>

typedef uint8_t u8;   typedef int8_t s8;
typedef uint16_t u16; typedef int16_t s16;
typedef uint32_t u32; typedef int32_t s32;
typedef uint64_t u64; typedef int64_t s64;
typedef float f32;    typedef double f64;

#define N64_RAM_START 0x80000000u
#define N64_RAM_END   0x80400000u
#define N64_PTR(a)    ((void *)(uintptr_t)(u32)(a))
/* KSEG1 (uncached 0xA0......) and physical addresses, as display lists and DMA use them, to a usable pointer */
#define N64_PHYS(a)   ((void *)(uintptr_t)(((u32)(a) & 0x1FFFFFFFu) | 0x80000000u))

/* N64 OSTask, at the start of what the game passes to osSpTaskLoad */
typedef struct {
    u32 type, flags, ucode_boot, ucode_boot_size, ucode, ucode_size, ucode_data, ucode_data_size;
    u32 dram_stack, dram_stack_size, output_buff, output_buff_size, data_ptr, data_size, yield_data_ptr, yield_data_size;
} N64Task;

/* --- platform (port/platform): one implementation for the GameCube, one for a Linux PowerPC test host --- */
void plat_log(const char *fmt, ...);
void plat_fatal(const char *fmt, ...) __attribute__((noreturn));
u64  plat_ticks_us(void);
/* Read from the N64 ROM image (big-endian .z64 order). Blocks the calling thread only. */
void rom_read(u32 rom_offset, void *dst, u32 length);
/* These bytes will be read soon: the cache may start loading them in the background. Never waits and may do nothing. */
void rom_hint(u32 rom_offset, u32 length);
/* Data worked out from this ROM file, kept on the SD card. Read: 1 = filled with what was stored, 0 = nothing there. Write: in the
 * background, may do nothing. */
int  rom_note_read(void *dst, u32 length);
void rom_note_write(const void *src, u32 length);
extern u32 rom_size;
/* Make memory readable and writable at N64 virtual addresses outside RAM (4 KB steps, data only), e.g. the data inside game code. */
void plat_map(u32 n64_virtual, void *memory, u32 length);
/* EEPROM image, 2 KB. Loaded at start; plat_save_eeprom writes it back in the background. */
extern u8 plat_eeprom[2048];
void plat_save_eeprom(void);
/* N64 button bits; c_x: how far the C-stick is pushed to the side, -100 to 100, right positive */
typedef struct { u16 buttons; s8 stick_x, stick_y; u8 present, rumble_present; s8 c_x; } PadState;
void plat_read_pads(PadState out[4]);
void plat_rumble(int pad, int on);
/* Called in a loop while no N64 thread can run. May return at once or sleep until an interrupt; the test host advances its clock. */
void plat_idle(void);

/* --- renderer (port/gx) --- */
void gfx_init(void);
/* Runs a graphics task to the end. The caller signals SP and DP done to the game afterwards. */
void gfx_run_task(const N64Task *task);
/* The game asks for this N64 framebuffer (osViSwapBuffer); shown at the next vertical blank. */
void gfx_present(u32 n64_framebuffer);
/* CPU code touched a framebuffer or depth buffer in N64 memory that the renderer keeps on the GPU. */
void gfx_sync_to_ram(u32 n64_address, u32 length);

/* --- audio (port/audio) --- */
void audio_init(void);
void audio_run_task(const N64Task *task);      /* audio and MP3 microcode tasks, writes PCM to N64 memory */
u32  ai_set_frequency(u32 hz);                 /* returns the real rate, as osAiSetFrequency */
s32  ai_set_next_buffer(u32 n64_addr, u32 length); /* 0, or -1 if two buffers are queued */
u32  ai_get_length(void);                      /* bytes left in the current buffer */
int  ai_is_full(void);

/* --- runtime (port/runtime) --- */
/* N64 0x80000300-0x8000031F (osTvType, osRomType, osRomBase, osResetType, osCicId, osVersion, osMemSize, osAppNMIBuffer) is an exception
 * handler on the GameCube. The recompiler sends all accesses to this array; the runtime defines and fills it. */
extern u32 rt_boot_vars[8];
void rt_boot(void);                            /* loads the boot segment and starts the game's first thread; returns */
void rt_run(void) __attribute__((noreturn));   /* after rt_boot: runs the N64 threads on the main thread, never returns */
void rt_wait(volatile int *done);              /* inside rom_read and the like: blocks this N64 thread and runs others until *done != 0,
                                                  which an interrupt sets. Before rt_run it just waits. */
void rt_vblank(void);                          /* called by the platform at every retrace; only counts, safe from an interrupt */
#endif
