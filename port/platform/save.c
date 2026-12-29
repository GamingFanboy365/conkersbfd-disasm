/* The game's EEPROM (2 KB) as a file on the memory card in slot A, 3 blocks:
 *   block 0  banner and icon, never written again
 *   blocks 1 and 2: comment, then a copy of the EEPROM with number and check sum. They are written in turn, so that a card
 *                   pulled out or a power cut in the middle of a write leaves the older copy intact
 * Nothing is written to a card without our file until the player says yes to it; the game works without that.
 * Slot B is never touched: the SD card adapter is there. Without a card the game runs without saving. */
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
static volatile int agreed;
static volatile u64 asked;     /* a new file on the card is made only after the player's yes */
static u32 number;
static u8 written[2048];

static u32 sum_of(const u8 *p) { u32 s = 0x5EED; for (int i = 0; i < 2048; i++) s = s * 31 + p[i]; return s; }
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

static s32 mount(void)
{
    s32 size, sector, e;
    u32 id;
    if (slot_id(SLOT, &id) != 1) return CARD_ERROR_NOCARD;
    for (int i = 0; (e = CARD_ProbeEx(SLOT, &size, &sector)) == CARD_ERROR_BUSY && i < 100; i++) usleep(10000);
    if (e) return e;
    if (sector != BLOCK) return CARD_ERROR_WRONGDEVICE;
    gone = 0;
    return CARD_Mount(SLOT, work, detached);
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
    memcpy(buffer, card_banner, 96 * 32 * 2);
    memcpy(buffer + 96 * 32 * 2, card_icon, 32 * 32 * 2);
    number = 0;
    if (!(e = CARD_Write(f, buffer, BLOCK, 0)) && !(e = write_copy(f, data)) && !(e = write_copy(f, data)) &&
        !(e = CARD_GetStatus(SLOT, f->filenum, &st))) {
        st.banner_fmt = CARD_BANNER_RGB;
        st.icon_addr = 0;
        CARD_SetIconFmt(&st, 0, CARD_ICON_RGB);
        CARD_SetIconSpeed(&st, 0, CARD_SPEED_SLOW);
        CARD_SetIconSpeed(&st, 1, CARD_SPEED_END);
        st.comment_addr = BLOCK;
        e = CARD_SetStatus(SLOT, f->filenum, &st);
    }
    if (e) { CARD_Close(f); CARD_Delete(SLOT, FILE_NAME); }     /* do not leave a half file */
    return e;
}

#define ASK 100
static s32 save(const u8 *data)
{
    static u8 on_card[2048];
    card_file f;
    s32 e = mount();
    if (e) { if (e != CARD_ERROR_NOCARD) CARD_Unmount(SLOT); return e; }
    e = CARD_Open(SLOT, FILE_NAME, &f);
    if (e == CARD_ERROR_NOFILE && !agreed) { CARD_Unmount(SLOT); return ASK; }
    if (e == CARD_ERROR_NOFILE) e = create(&f, data);
    else if (!e) { number = newest(&f, on_card); e = write_copy(&f, data); }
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
            if (e && e != ASK) e = save(data);
            if (e != ASK) agreed = 0;       /* another card later: ask again */
            if (e == ASK) { asked = gettime(); plat_log("save: asks for a new file"); scr_message("Save on card A (3 blocks)? X+Y+pad up: yes", 20); }
            else if (e) { plat_log("save: error %d", (int)e); scr_message(why(e), 5); }
            else { plat_log("save: number %u written", (unsigned)number); memcpy(written, data, sizeof data); scr_message("Saved on memory card A", 2); }
        }
        running = 0;
    }
    return arg;
}

void save_buttons(u16 held)
{
    u16 yes = PAD_BUTTON_X | PAD_BUTTON_Y | PAD_BUTTON_UP;
    if (!asked || (held & yes) != yes) return;
    if (ticks_to_millisecs(gettime() - asked) > 20000) { asked = 0; return; }      /* the question is gone; the next save asks again */
    asked = 0;
    agreed = 1;
    plat_save_eeprom();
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
            CARD_Close(&f);
            plat_log("save: number %u read", (unsigned)number);
        }
    }
    if (e != CARD_ERROR_NOCARD) CARD_Unmount(SLOT);
    if (e == CARD_ERROR_NOFILE) plat_log("save: no file yet");
    else if (e) { plat_log("save: error %d", (int)e); scr_message(e == CARD_ERROR_NOCARD ? "No memory card in slot A: playing without saves" : why(e), 8); }
    memcpy(written, plat_eeprom, sizeof written);
    LWP_SemInit(&wake, 0, 100);
    LWP_CreateThread(&thread, save_main, NULL, NULL, 16 * 1024, 80);
}
