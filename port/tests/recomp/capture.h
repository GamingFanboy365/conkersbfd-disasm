#ifndef CAPTURE_H
#define CAPTURE_H
#define CAPTURE_MAGIC 0x52434150u
#define CAPTURE_RAM 0x400000u
#define CAPTURE_FNS 8192
/* registers: one bit for each register that has a value (0-31 general, 32-63 floating point) */
typedef struct { u32 magic, address, call, sp; u64 registers; u32 args, pages, boot[8]; } CaptureHead;
#endif
