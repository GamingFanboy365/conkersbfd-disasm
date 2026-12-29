/* Inside the GameCube platform code only; the interface for other parts is port/include/port.h */
#ifndef PLATFORM_GC_H
#define PLATFORM_GC_H
/* port.h and libogc define the same short type names, with a compatible meaning */
#include <gccore.h>
#include <stdbool.h>
#include <stdarg.h>
#include <unistd.h>

/* --- screen.c: text screens drawn by the CPU into a video buffer --- */
#define SCR_COLS 46
#define SCR_ROWS 26
enum { C_WHITE, C_GREY, C_GREEN, C_RED, C_YELLOW, C_CYAN };
enum { SCR_ASK_PROGRESSIVE = 1, SCR_ASK_50HZ = 2, SCR_ASK_60HZ = 4 };
GXRModeObj *scr_video_mode(int ask);              /* from the console's settings; the first call with ask != 0 decides for all later ones */
void scr_message(const char *text, int seconds);  /* one line at the bottom of whatever picture is shown; 0 removes it */
int  scr_draw_message(void);                      /* at every retrace */
void scr_open(void *xfb, GXRModeObj *mode, u32 background); /* clears and shows the buffer; background: a YCbYCr word */
void scr_text(int col, int row, int colour, const char *text);
void scr_printf(int col, int row, int colour, const char *fmt, ...);
void scr_attach(void *xfb, GXRModeObj *mode);     /* write into a picture somebody else shows */
void scr_wait_frames(int n);                      /* works with interrupts off */
#define SCR_BLACK 0x10801080u
#define SCR_BLUE  0x20B82060u
#define SCR_RED   0x305A30B0u

/* --- mmu.c --- */
void mmu_init(void);        /* 0xA0000000 = cached mirror of RAM; page table for plat_map */

/* --- crash.c --- */
#include <tuxedo/ppc/exception.h>
void crash_init(void);      /* fatal exceptions show a report */
struct KThread;
void crash_hang(struct KThread *t);           /* shows where thread t is */
/* A test may take an exception: returns nonzero when it changed the context to go on somewhere else */
extern int (*crash_filter)(unsigned exception, PPCContext *context);
extern const char *const exception_names[20];
int  log_all(const char **part);             /* all that is left of it, as 4 pieces of text */
int  log_tail(const char **line, int max);   /* the last lines of plat_log, oldest first */

/* --- sdlog.c --- */
/* Writes text to a new file /<prefix>NN.TXT on the first SD card found. Fills in where. 0 = saved */
int sd_save_bytes(const char *prefix, const char *ext, const u8 *data, u32 bytes);
int sd_save_text(const char *prefix, const char *const *text, int parts, char *where, int where_size);
int sd_found(void);                          /* nonzero: there is an SD card to save on */
int sd_file_read(const char *name, void *data, u32 size);          /* 0 = all of it */
int sd_file_write(const char *name, const void *data, u32 size);   /* writes over a file of the same size, or makes it; 0 = done and read back */
extern const char *const sd_place[3];        /* names of SD places 0 slot A, 1 slot B, 2 serial port 2 */
int slot_id(int slot, u32 *id);              /* memory card slot: 0 empty, 1 memory card, 2 SD adapter, 3 something else */

/* --- sd.c: block reads from an SD card adapter --- */
enum { SD_DMA = 1, SD_NO_CRC = 2, SD_SLEEP = 4, SD_LIBRARY = 8 };   /* LIBRARY: with libogc's reader; SLEEP: the thread sleeps while the card looks for the data */
enum { SD_TRY_MULTI, SD_TRY_SINGLE, SD_TRY_ZERO, SD_TRY_PIECES, SD_TRY_CRC, SD_TRIES };
int  sd_dma_try(int ch, int clock, u32 sector, u8 *b, int way);
int sd_start(int place);                     /* 0 = card is ready */
int sd_read(int place, int clock, u32 sector, u32 count, void *buffer, int flags); /* 0 = done; buffer aligned to 32 bytes */
extern u32 sd_error, sd_bus_us;               /* what went wrong in the last sd_read; time its data blocks took */
extern u32 sd_sector_us;                      /* CPU time for one sector at the speed of the last sd_read */
extern u32 sd_done;                           /* sectors read without error */
extern volatile int *sd_stop;                 /* when this becomes nonzero, sd_read ends early after a sector (check sd_done) */

/* --- romfile.c: finds the ROM and reads from it --- */
enum { SRC_NONE, SRC_SD, SRC_DISC };
extern int src_kind, src_place;               /* kind of source; SD place */
extern char src_name[48], src_problem[4][48]; /* for the start screen; what was found instead */
int  src_find(void);                          /* 0 = found */
extern u32 src_got;                           /* bytes that arrived in the last src_read */
int  src_read(u32 offset, u32 length, void *buffer); /* 0 = done, 1 = stopped early (sd_stop); 512-byte steps (disc: 2048), buffer aligned to 32; .z64 order */
int  src_has(u32 offset, u32 length);         /* 0: no file of the disc image holds any of this */
int  src_checks(const u32 **checks);           /* CRC-32 of each 4 KB page, from the disc image. 0 = ok, also for a ROM file (*checks = 0); -1 = damaged */
int  src_restart(void);                       /* after an error: 0 = the same card is back */
void src_mode_text(char *s, int n);
int  src_verified(void);                      /* no complete check is needed: the ROM file had one at an earlier start, a disc image has src_checks */
u8  *src_table(u32 *length);                  /* CONKER.TAB: 32 bytes head, then the table; free() it. 0 = none for this ROM */
void src_save_table(const u8 *data, u32 length);
void src_remember(void);                      /* writes that down on the card */

/* --- rom.c: ROM cache --- */
int  rom_start(void (*progress)(u32 done));    /* after src_find. 0 = ready, -2 = the file is not the right ROM */
typedef struct { u32 reads, bytes, wait_us, max_wait_us, late_sound, misses, sound_misses, device_us, device_kb, errors, hints; } RomStats;
extern RomStats rom_stats;
extern u64 card_cpu_us;                       /* CPU time spent on reading the SD card */

int  rom_stop(void);                          /* after a crash: 0 = the loader leaves the card alone from now on */
int  rom_reading(void);                       /* nonzero while a read waits for the loader */
extern int rom_waits;                         /* nonzero while the card is missing */
void mod_apply(u32 off, u8 *dst, u32 n);       /* gcmod.c: GameCube buttons in what was read from the ROM */
extern int mod_on;                              /* 0: the ROM as it is, for tests */
void rom_card_job(void (*job)(void));         /* runs it in the loader's thread, for other uses of the SD card */
int  rom_card_busy(void);

/* --- meter.c: speed meter --- */
extern const char build_id[];
extern volatile u32 meter_pictures;           /* pictures the game has shown */
#define LOG_SECONDS 600                             /* seconds of the speed log that are kept */
#define METER_PARTS (LOG_SECONDS + 32)
int  meter_report(const char **part, int seconds);
extern const char *meter_parts[METER_PARTS];
int  meter_place(char *s, int n);             /* time, level and picture number for a log line */
void meter_save(void);                        /* writes CONKERnn.TXT soon */
void meter_idle(u64 ticks);
void meter_draw(void);                        /* at every retrace */
void meter_buttons(u16 held);                 /* libogc button bits of pad 1 */

/* --- pads.c --- */
void pads_stop(void);                         /* all motors off */
u16  pads_held(void);                         /* libogc button bits of pad 1 */

/* --- save.c: EEPROM image on the memory card in slot A, or on the SD card --- */
void save_start(void);                        /* reads the save, or an empty one */
int  save_busy(void);

/* --- sha1.c --- */
typedef struct { u32 h[5]; u32 count; u8 rest[64]; } Sha1;
void sha1_init(Sha1 *s);
void sha1_add(Sha1 *s, const void *data, u32 n);    /* n: a multiple of 64 except in the last call */
void sha1_end(Sha1 *s, u32 out[5]);

/* --- di.c: disc drive --- */
int di_open(u32 timeout_ms);                 /* 0 = a disc is ready, else a drive error code */
int di_read(void *buffer, u32 length, u32 offset, u32 timeout_ms); /* 0 = done; everything a multiple of 32 bytes */
int di_inquiry(void *buffer32);
void di_reset(void);
void di_stop(void);
#endif
