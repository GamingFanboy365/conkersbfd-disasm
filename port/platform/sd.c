/* SD card in SPI mode on the EXI bus: slot A, slot B or serial port 2. libogc starts the card; reads are done here,
 * as one multi-block command with direct register access by the CPU. DMA for the 512 data bytes works in Dolphin's
 * terms but gave wrong data with the SD adapter of a real console, so only the hardware test uses it.
 * libogc leaves the card with blocks of 64 bytes after it has started it, and cards up to 2 GB obey that. So the length is set to
 * 512 before every read: libogc may have started the card again since the last one, for example to write the log.
 * With SD_MODEL (test build) the bus is a software model, port/tests/sdmodel.c. */
#include <gccore.h>
#include <sdcard/card_cmn.h>
#include <sdcard/card_io.h>
#include <ogc/lwp_watchdog.h>
#include "gc.h"
#define EXI(ch, r) (((volatile u32 *)0xCC006800)[(ch) * 5 + (r)])
enum { CSR, MAR, LEN, CR, DATA };
u32 sd_error, sd_bus_us, sd_done, sd_sector_us;
volatile int *sd_stop;

const char *const sd_place[3] = { "slot A", "slot B", "Serial Port 2" };

#ifdef SD_MODEL
extern u32 model_in(int n);
extern void model_out(u32 v, int n), model_dma(void *p, u32 n);
#define in(ch, n) model_in(n)
#define out(ch, v, n) model_out(v, n)
#define dma_in(ch, p, n) model_dma(p, n)
#define dma_fill(ch, p, n, d) model_dma(p, n)
#else
static inline u32 in(int ch, int n)          /* n = 1 to 4 bytes, returned in the low bits; the output line stays high */
{
    EXI(ch, DATA) = 0xFFFFFFFF;
    EXI(ch, CR) = (n - 1) << 4 | 1;
    while (EXI(ch, CR) & 1) ;
    return EXI(ch, DATA) >> (32 - 8 * n);
}

static inline void out(int ch, u32 v, int n) /* v left-aligned */
{
    EXI(ch, DATA) = v;
    EXI(ch, CR) = (n - 1) << 4 | 1 << 2 | 1;
    while (EXI(ch, CR) & 1) ;
}

static inline void dma_fill(int ch, void *p, u32 n, u32 data)     /* data: what is in the output register */
{
    EXI(ch, DATA) = data;
    EXI(ch, MAR) = (u32)MEM_VIRTUAL_TO_PHYSICAL(p);
    EXI(ch, LEN) = n;
    EXI(ch, CR) = 3;
    while (EXI(ch, CR) & 1) ;
}
static inline void dma_in(int ch, void *p, u32 n) { dma_fill(ch, p, n, 0xFFFFFFFF); }
#endif

static u8 crc7(const u8 *p, int n)
{
    u8 c = 0;
    while (n--) {
        c ^= *p++;
        for (int i = 0; i < 8; i++) c = c & 0x80 ? c << 1 ^ 0x12 : c << 1;
    }
    return c | 1;
}

static u16 crc_table[256];
static u16 crc16(const u8 *p, int n)
{
    u32 c = 0;
    if (!crc_table[1])
        for (int i = 0; i < 256; i++) {
            u32 v = i << 8;
            for (int k = 0; k < 8; k++) v = v & 0x8000 ? v << 1 ^ 0x1021 : v << 1;
            crc_table[i] = v;
        }
    while (n--) c = (c << 8 & 0xFFFF) ^ crc_table[(c >> 8 ^ *p++) & 0xFF];
    return c;
}

static u32 cmd(int ch, int index, u32 arg)   /* returns the R1 answer, 0xFF without one */
{
    u8 b[5] = { 0x40 | index, arg >> 24, arg >> 16, arg >> 8, arg };
    u32 r = 0xFF;
    in(ch, 1);
    out(ch, (u32)b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3], 4);
    out(ch, (u32)b[4] << 24 | crc7(b, 5) << 16, 2);
    if (index == 12) in(ch, 1);
    for (int i = 0; i < 16 && r & 0x80; i++) r = in(ch, 1);
    return r;
}

static int patient;             /* sleep while the card looks for the data, about 1 ms, instead of asking all the time */
static int wait_for(int ch, u32 value, u32 ms)
{
    u32 v = in(ch, 1);
    if (v == value) return 0;
    for (u64 t = gettime(); ticks_to_millisecs(gettime() - t) <= ms;) {
        for (int i = 0; i < 8; i++) if ((v = in(ch, 1)) == value) return 0;
        if (value == 0xFE && v != 0xFF) break;       /* error token */
        if (patient) usleep(50);
    }
    sd_error = 0x300 | v;
    return -1;
}

int sd_start(int place)
{
    static int tables;
    if (!tables++) sdgecko_initIODefault();
    for (int i = 0; i < 3; i++) {
        if (sdgecko_initIO(place) == 0) return 0;
        usleep(20000);
    }
    return -1;
}

int sd_read(int ch, int clock, u32 sector, u32 count, void *buffer, int flags)
{
    static u32 least[8] = { 9999, 9999, 9999, 9999, 9999, 9999, 9999, 9999 };
    u8 *p = buffer;
    int bad = 0;
    u32 r, us;
    sd_error = 0;
    sd_bus_us = sd_done = 0;
    patient = flags & SD_SLEEP;
    if (!count) return 0;
    if (flags & SD_LIBRARY) {               /* libogc's own reader: slow and without checksums, but it does everything itself */
        u64 t = gettime();
        if (sdgecko_readSectors(ch, sector, count, buffer)) { sd_error = 0x600; return -1; }
        sd_done = count;
        sd_bus_us = ticks_to_microsecs(gettime() - t);
        sd_sector_us = sd_bus_us / count;
        return 0;
    }
    if (!EXI_LockSync(ch, 0)) { sd_error = 0x100; return -1; }
    if (!EXI_Select(ch, 0, clock)) { EXI_Unlock(ch); sd_error = 0x101; return -1; }
    cmd(ch, 16, 512);                       /* if a card does not take it, the checksum below will tell */
    r = cmd(ch, 18, sdgecko_getAddressingType(ch) == CARD_IO_BYTE_ADDRESSING ? sector * 512 : sector);
    if (r) { sd_error = 0x200 | r; bad = 1; }
    if (flags & SD_DMA) DCInvalidateRange(buffer, count * 512);
    for (u32 n = 0; n < count && !bad; n++, p += 512) {
        if (wait_for(ch, 0xFE, 600)) { bad = 1; break; }
        u64 t = gettime();
        if (flags & SD_DMA) {
            dma_in(ch, p, 512);
        } else {
            u32 *w = (u32 *)p;
            for (int i = 0; i < 128; i++) w[i] = in(ch, 4);
        }
        sd_bus_us += ticks_to_microsecs(gettime() - t);
        r = in(ch, 2);
        if (!(flags & SD_NO_CRC) && r != crc16(p, 512)) { sd_error = 0x400; bad = 1; }
        else sd_done++;
        us = ticks_to_microsecs(gettime() - t);
        if (us < least[clock & 7]) least[clock & 7] = us;       /* the least: without interrupts and other threads */
        if (sd_stop && *sd_stop) break;
    }
    sd_sector_us = least[clock & 7];
    cmd(ch, 12, 0);
    if (wait_for(ch, 0xFF, 600)) bad = 1;
    EXI_Deselect(ch);
    if (EXI_Select(ch, 0, clock)) { in(ch, 1); EXI_Deselect(ch); }
    EXI_Unlock(ch);
    return bad ? -1 : 0;
}

/* Hardware test: one block with DMA in different ways, to find out why the plain way gives wrong data.
 * The block goes to b; 0 = its checksum is right, 1 = wrong, below 0 = the card did not answer */
int sd_dma_try(int ch, int clock, u32 sector, u8 *b, int way)
{
    int e = -1;
    u32 at = sdgecko_getAddressingType(ch) == CARD_IO_BYTE_ADDRESSING ? sector * 512 : sector;
    patient = 0;
    if (!EXI_LockSync(ch, 0)) return -1;
    if (!EXI_Select(ch, 0, clock)) { EXI_Unlock(ch); return -1; }
    if (way == SD_TRY_CRC) cmd(ch, 59, 1);                  /* the card then ignores commands with a wrong checksum */
    cmd(ch, 16, 512);
    if (cmd(ch, way == SD_TRY_MULTI ? 18 : 17, at) == 0 && wait_for(ch, 0xFE, 600) == 0) {
        DCInvalidateRange(b, 512);
        if (way == SD_TRY_PIECES) for (int i = 0; i < 512; i += 32) dma_in(ch, b + i, 32);
        else if (way == SD_TRY_ZERO) dma_fill(ch, b, 512, 0);
        else dma_in(ch, b, 512);
        e = in(ch, 2) != crc16(b, 512);
    }
    if (way == SD_TRY_MULTI) cmd(ch, 12, 0);
    wait_for(ch, 0xFF, 600);
    if (way == SD_TRY_CRC) cmd(ch, 59, 0);
    EXI_Deselect(ch);
    if (EXI_Select(ch, 0, clock)) { in(ch, 1); EXI_Deselect(ch); }
    EXI_Unlock(ch);
    return e;
}
