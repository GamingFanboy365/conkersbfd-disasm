/* Inside of the runtime: N64 structures and what the source files of port/runtime share. */
#ifndef RT_H
#define RT_H
#include "port.h"

/* recompiled code */
u32 rc_call(u32 n64_function_address, u32 sp, u32 a0, u32 a1, u32 a2, u32 a3);

#define W32(a) (*(volatile u32 *)(uintptr_t)(u32)(a))
#define W8(a)  (*(volatile u8 *)(uintptr_t)(u32)(a))

/* N64 addresses of the US build */
#define N64_BOOT_DATA      0x800290D0u   /* RSP code and data of the boot segment, also its ROM offset */
#define N64_BOOT_DATA_END  0x8002D4B0u   /* bss from here on */
#define N64_IDLE_THREAD    0x800318B0u
#define N64_LOADER_THREAD  0x80031AE0u
#define N64_RUNNING_THREAD 0x8002BE00u   /* __osRunningThread, read by cart_read */
#define N64_CLOCK_RATE     0x8002BD10u   /* osClockRate, 64 bits */
#define N64_TRAP_CODE      0x8003C8E0u
#define N64_EEPROM_QUEUE   0x80042A78u   /* timer queue of the EEPROM writes, made by osContInit */
#define N64_EEPROM_MESG    0x80042A90u
#define N64_AI_LEN         0x80003F00u   /* the runtime's copy of AI_LEN, see patch.def */
#define N64_ROM_HEAD       0x80004000u   /* copy of the first 4 KB of the ROM, see patch.def */

enum { ST_STOPPED = 1, ST_RUNNABLE = 2, ST_RUNNING = 4, ST_WAITING = 8 };
enum { EV_SP = 4, EV_SI = 5, EV_DP = 9, EV_COUNT = 23 };

/* first part of the N64 OSThread; the rest, its saved registers, is not used here */
typedef struct {
    u32 next, pri, queue, tlnext;
    u16 state, flags;
    u32 id, fp;
} N64Thread;

typedef struct { u32 mtqueue, fullqueue; s32 count, first, size; u32 msg; } N64Queue;

/* threads.c */
int  rt_poll(void);                 /* takes vertical blanks, timers and finished waits; may switch threads */
void rt_post(u32 mq, u32 msg);      /* send without waiting, dropped when the queue is full */
void rt_event(int event);           /* an interrupt event: its message goes to the queue of osSetEventMesg */
extern u32 rt_n64_heap, rt_n64_hole;           /* see boot.c */
u32  rt_thread_sp(void);            /* first N64 stack pointer of the running thread */
void rt_threads_init(void);
void rt_check_stacks(void);         /* stops the program when a guard is damaged */
void rt_stack_report(void);         /* logs how much of each native stack was used */
u32  rt_current_id(void);

/* os.c */
u64  rt_count64(void);              /* osGetTime: 46.875 MHz since start */
int  rt_timers(void);               /* sends what is due; returns nonzero if something was sent */
int  rt_retrace(void);              /* one vertical blank as seen by the game */
extern volatile u32 rt_vblanks;
PadState *rt_pad(u32 pad);          /* as read last */
void rt_shake(u32 pad, u32 ms);     /* the motor runs for this long */

void hle_osCreateThread(u32 t, u32 id, u32 entry, u32 arg, u32 sp, u32 pri);
void hle_osStartThread(u32 t);
void hle_osSetThreadPri(u32 t, u32 pri);
void hle_osCreateMesgQueue(u32 mq, u32 msg, u32 count);
u32  hle_osSendMesg(u32 mq, u32 msg, u32 flag);
u32  hle_osRecvMesg(u32 mq, u32 msg, u32 flag);
u32  hle_inflate_wrapper(u32 src, u32 dst, u32 limit);
#endif
