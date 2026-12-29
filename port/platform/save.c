/* The game's EEPROM (2 KB) as a file on the memory card in slot A, 3 blocks:
 *   block 0  banner and icon for the console's memory card screen. Only written again when a new version has other pictures
 *   blocks 1 and 2: comment, then a copy of the EEPROM with number and check sum. They are written in turn, so that a card
 *                   pulled out or a power cut in the middle of a write leaves the older copy intact
 * The first save makes the file. Other files on the card are never touched, and a card is never formatted.
 * When the memory card is missing, full or does not answer, the game is saved on the SD card: CONKERA.SAV and CONKERB.SAV,
 * the same copies, also in turn. At the start the newest good copy of all is taken. */
#include <stdio.h>
#include <string.h>
#include <malloc.h>
#include <ogc/lwp_watchdog.h>
#include "gc.h"
#include "../include/port.h"
#include "card_art.h"               /* card_banner, card_icon: made by tools/art.py */

#define SLOT CARD_SLOTA
#define BLOCK 8192
#define FILE_NAME "ConkerBFD_port"
static const char comment[2][32] = { "Conker's Bad Fur Day", "GameCube port, saved games" };

u8 plat_eeprom[2048] __attribute__((aligned(32)));
typedef struct { char comment[2][32]; char magic[8]; u32 number, sum; u8 data[2048]; } Copy;

static u8 *work, *buffer;
static volatile int wanted, running, gone;
static sem_t wake = LWP_SEM_NULL;
static lwp_t thread = LWP_THREAD_NULL;
static int made;                /* the last save made the file */
static u32 number;
static u8 written[2048];

static u32 sum_of(const u8 *p) { u32 s = 0x5EED; for (int i = 0; i < 2048; i++) s = s * 31 + p[i]; return s; }
static void say(const char *text, int seconds) { plat_log("save: shown: %s", text); scr_message(text, seconds); }

/* Slot A as the hardware shows it, for the log. A wrong answer to the first question for the ID stays in libogc's memory until the next
 * EXI_ProbeReset, so a card that is there but was not understood is asked again after one. */
#define EXI_STATUS (*(volatile u32 *)0xCC006800)
#define EXI_HERE   0x1000

static void detached(s32 chn, s32 result) { (void)chn; (void)result; gone = 1; }

static const char *why(s32 e)
{
    switch (e) {
    case CARD_ERROR_NOCARD: return "No memory card in slot A: not saved";
    case CARD_ERROR_WRONGDEVICE: return "Slot A holds no memory card: not saved";
    case CARD_ERROR_INSSPACE: case CARD_ERROR_NOENT: return "Memory card needs 3 free blocks: not saved";
    case CARD_ERROR_BROKEN: case CARD_ERROR_ENCODING: return "Memory card is not formatted: not saved";
    default: return "Memory card error: not saved";
    }
}

static const char *why_sd(s32 e)
{
    switch (e) {
    case CARD_ERROR_NOCARD: return "No memory card in slot A: saved on SD card";
    case CARD_ERROR_INSSPACE: case CARD_ERROR_NOENT: return "Card A needs 3 free blocks: saved on SD card";
    case CARD_ERROR_BROKEN: case CARD_ERROR_ENCODING: return "Card A is not formatted: saved on SD card";
    default: return "Memory card error: saved on SD card";
    }
}

static s32 mount_once(void)
{
    s32 size, sector, e;
    u32 id, status = EXI_STATUS;
    int kind = slot_id(SLOT, &id);
    if (kind != 1) {
        plat_log("save: slot A %08X, kind %d, id %08X", (unsigned)status, kind, (unsigned)id);
        return kind == 2 ? CARD_ERROR_WRONGDEVICE : CARD_ERROR_NOCARD;
    }
    for (int i = 0; (e = CARD_ProbeEx(SLOT, &size, &sector)) == CARD_ERROR_BUSY && i < 100; i++) usleep(10000);
    if (!e && sector != BLOCK) return CARD_ERROR_WRONGDEVICE;
    gone = 0;
    if (!e) e = CARD_Mount(SLOT, work, detached);
    if (e) plat_log("save: slot A %08X, id %08X: error %d", (unsigned)EXI_STATUS, (unsigned)id, (int)e);
    return e;
}

static s32 mount(void)
{
    s32 e = CARD_ERROR_NOCARD;
    for (int i = 0; i < 4; i++) {
        if (!(e = mount_once()) || (e != CARD_ERROR_NOCARD && e != CARD_ERROR_IOERROR && e != CARD_ERROR_BUSY)) break;
        CARD_Unmount(SLOT);
        if (i && !(EXI_STATUS & EXI_HERE)) break;           /* the slot is empty */
        usleep(200000);
        u32 level = IRQ_Disable();      /* it resets slot B too, for an instant: not in the middle of a read from the SD card there */
        EXI_ProbeReset();
        IRQ_Restore(level);
    }
    return e;
}

/* the banner and the icon. They have a block of their own, so writing them never touches a save */
static s32 write_pictures(card_file *f)
{
    memset(buffer, 0, BLOCK);
    memcpy(buffer, card_banner, sizeof card_banner);
    memcpy(buffer + sizeof card_banner, card_icon, sizeof card_icon);
    return CARD_Write(f, buffer, BLOCK, 0);
}

/* a file from an older version of the port: gets the pictures of this one */
static void new_pictures(card_file *f)
{
    static int done;
    if (done || CARD_Read(f, buffer, BLOCK, 0)) return;
    done = 1;
    if (!memcmp(buffer, card_banner, sizeof card_banner) && !memcmp(buffer + sizeof card_banner, card_icon, sizeof card_icon)) return;
    plat_log("save: new pictures, %d", (int)write_pictures(f));
}

/* finds the newest good copy in the open file; its number, or 0 */
static u32 newest(card_file *f, u8 *data)
{
    u32 best = 0;
    for (int i = 1; i <= 2; i++) {
        Copy *c = (Copy *)buffer;
        if (CARD_Read(f, buffer, BLOCK, i * BLOCK)) continue;
        if (memcmp(c->magic, "CBFDSAVE", 8) || c->sum != sum_of(c->data) || c->number <= best) continue;
        best = c->number;
        memcpy(data, c->data, 2048);
    }
    return best;
}

static s32 write_copy(card_file *f, const u8 *data)
{
    Copy *c = (Copy *)buffer;
    memset(buffer, 0, BLOCK);
    memcpy(c->comment, comment, sizeof comment);
    memcpy(c->magic, "CBFDSAVE", 8);
    c->number = number + 1;
    c->sum = sum_of(data);
    memcpy(c->data, data, 2048);
    s32 e = CARD_Write(f, buffer, BLOCK, (1 + (c->number & 1)) * BLOCK);
    if (!e) number++;
    return e;
}

static s32 create(card_file *f, const u8 *data)
{
    card_stat st;
    s32 e = CARD_Create(SLOT, FILE_NAME, 3 * BLOCK, f);
    if (e) return e;
    if (!(e = write_pictures(f)) && !(e = write_copy(f, data)) && !(e = write_copy(f, data)) &&
        !(e = CARD_GetStatus(SLOT, f->filenum, &st))) {
        st.banner_fmt = CARD_BANNER_RGB;
        st.icon_addr = 0;
        CARD_SetIconFmt(&st, 0, CARD_ICON_RGB);
        st.icon_speed = CARD_SPEED_SLOW;        /* one picture */
        st.comment_addr = BLOCK;
        e = CARD_SetStatus(SLOT, f->filenum, &st);
    }
    if (e) { CARD_Close(f); CARD_Delete(SLOT, FILE_NAME); }     /* do not leave a half file */
    return e;
}

/* --- on the SD card; both run in the ROM loader's thread, between two reads --- */
static const char *const sd_name[2] = { "CONKERA.SAV", "CONKERB.SAV" };
static Copy sd_copy __attribute__((aligned(32)));
static volatile int sd_result;          /* 1 = not done yet */
static int sd_there;

static void sd_load(void)
{
    u32 best = 0;
    sd_there = sd_found();
    for (int i = 0; i < 2 && sd_there; i++) {
        if (sd_file_read(sd_name[i], &sd_copy, sizeof sd_copy)) continue;
        if (memcmp(sd_copy.magic, "CBFDSAVE", 8) || sd_copy.sum != sum_of(sd_copy.data) || sd_copy.number <= best) continue;
        best = sd_copy.number;
        if (best > number) { number = best; memcpy(plat_eeprom, sd_copy.data, sizeof plat_eeprom); }
    }
    if (best) plat_log("save: SD card number %u", (unsigned)best);
    sd_result = 0;
}
static void sd_store(void) { sd_result = sd_file_write(sd_name[sd_copy.number & 1], &sd_copy, sizeof sd_copy); }

static int sd_do(void (*job)(void))
{
    sd_result = 1;
    rom_card_job(job);
    for (int i = 0; sd_result == 1 && i < 2000; i++) usleep(10000);         /* the SD card may be out: 20 s */
    return sd_result;
}

static int sd_save(const u8 *data)
{
    if (sd_result == 1) return -1;                          /* the last one still waits for the card */
    memset(&sd_copy, 0, sizeof sd_copy);
    memcpy(sd_copy.comment, comment, sizeof comment);
    memcpy(sd_copy.magic, "CBFDSAVE", 8);
    sd_copy.number = number + 1;
    sd_copy.sum = sum_of(data);
    memcpy(sd_copy.data, data, 2048);
    if (sd_do(sd_store)) return -1;
    number++;
    return 0;
}

static s32 save(const u8 *data)
{
    static u8 on_card[2048];
    card_file f;
    s32 e = mount();
    made = 0;
    if (e) { if (e != CARD_ERROR_NOCARD) CARD_Unmount(SLOT); return e; }
    e = CARD_Open(SLOT, FILE_NAME, &f);
    if (e == CARD_ERROR_NOFILE) { made = 1; e = create(&f, data); }
    else if (!e) { u32 n = newest(&f, on_card); if (n > number) number = n; e = write_copy(&f, data); if (!e) new_pictures(&f); }
    if (!e) {
        if (!newest(&f, on_card) || memcmp(on_card, data, 2048)) e = CARD_ERROR_IOERROR;     /* read it back */
        CARD_Close(&f);
    }
    CARD_Unmount(SLOT);
    return e;
}

static void *save_main(void *arg)
{
    static u8 data[2048];
    for (;;) {
        LWP_SemWait(wake);
        if (!wanted) continue;
        running = 1;
        wanted = 0;
        u32 level = IRQ_Disable();
        memcpy(data, plat_eeprom, sizeof data);
        IRQ_Restore(level);
        if (memcmp(data, written, sizeof data)) {
            s32 e = save(data);
            if (e) e = save(data);
            int sd = e ? sd_save(data) : -1;
            if (!e || !sd) memcpy(written, data, sizeof data);
            if (e) {
                plat_log("save: error %d, SD card %s", (int)e, sd ? "not written either" : "written");
                say(sd ? why(e) : why_sd(e), 5);
            } else { plat_log("save: number %u written", (unsigned)number); say(made ? "Saved on memory card A: new file, 3 blocks" : "Saved on memory card A", made ? 4 : 2); }
        }
        running = 0;
    }
    return arg;
}

int save_busy(void) { return wanted || running; }

void plat_save_eeprom(void)
{
    if (thread == LWP_THREAD_NULL) return;
    wanted = 1;
    LWP_SemPost(wake);
}

void save_start(void)
{
    card_file f;
    s32 e;
    memset(plat_eeprom, 0xFF, sizeof plat_eeprom);
    work = memalign(32, CARD_WORKAREA_SIZE);
    buffer = memalign(32, BLOCK);
    if (!work || !buffer) return;
    CARD_Init("CBFE", "HB");
    if (!(e = mount())) {
        e = CARD_Open(SLOT, FILE_NAME, &f);
        if (!e) {
            number = newest(&f, plat_eeprom);
            if (number) new_pictures(&f);       /* only in a file that is ours for sure */
            CARD_Close(&f);
            plat_log("save: number %u read", (unsigned)number);
        }
    }
    if (e != CARD_ERROR_NOCARD) CARD_Unmount(SLOT);
    sd_do(sd_load);
    if (e == CARD_ERROR_NOFILE) plat_log("save: no file yet");
    else if (e) {
        plat_log("save: error %d", (int)e);
        if (sd_there) say(e == CARD_ERROR_NOCARD ? "No memory card in slot A: saving on SD card" : "Memory card error: saving on SD card", 8);
        else say(e == CARD_ERROR_NOCARD ? "No memory card in slot A: playing without saves" : why(e), 8);
    }
    memcpy(written, plat_eeprom, sizeof written);
    LWP_SemInit(&wake, 0, 100);
    LWP_CreateThread(&thread, save_main, NULL, NULL, 16 * 1024, 80);
}
