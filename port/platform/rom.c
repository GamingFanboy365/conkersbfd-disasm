/* The ROM behind a cache in ARAM (16 MB), in pages of 4 KB. A loader thread reads the card or the disc.
 *   pinned    all textures (9.1 MB), loaded in the background after the start
 *   sound     speech, music and samples: at most SOUND_PAGES, oldest out first, two pages read ahead for each stream
 *   rest      everything else, oldest out first; filled in the background with the end of the animation and model data
 * Order of work: sound requests, other requests, read-ahead and hints, background. A request stops a background read
 * after the sector that is under way. The sizes come from replaying recorded reads of the game. */
#include <string.h>
#include <stdlib.h>
#include <malloc.h>
#include <ogc/lwp_watchdog.h>
#include "gc.h"
#include "../include/port.h"

#define PAGE 4096u
#define PAGES 16384u                /* 64 MB */
#define TEX_FIRST (0x1A37E0u / PAGE)
#define TEX_END ((0xAB1950u + PAGE - 1) / PAGE)
#define ARCHIVE_END (0x1330478u / PAGE)
#define SOUND_FIRST ARCHIVE_END     /* speech, music, samples */
#define SOUND_PAGES 384u
#define NONE 0xFFFFu
#define UNIT 8u                     /* most pages in one read */

u32 rom_size;
RomStats rom_stats;

static u32 aram_base, slots, free_slots;
static u16 slot_of[PAGES];
static u16 *page_of, *prev, *next;  /* per slot; lists: 0 sound, 1 rest. Entries slots, slots + 1 are the list heads */
static u32 in_list[2];
static u8 *buffer;                  /* the loader's, UNIT pages */

typedef struct { u32 page, count; volatile int done; volatile u8 sound, used; } Request;   /* used: 1 taken, 2 waiting, 3 answered */
#define REQUESTS 16
static Request requests[REQUESTS];
static volatile int urgent;         /* requests waiting: stops a background read */
static u16 ahead[256];
static volatile u32 ahead_in, ahead_out;
static u32 fill_page, fill_end, fill_step;
static lwp_t loader = LWP_THREAD_NULL;
static sem_t work = LWP_SEM_NULL;

/* --- ARAM --- */
#define DSP16(o) (*(volatile u16 *)(0xCC005000 + (o)))
/* RAM side: 32-byte aligned and out of the cache. Interrupts must be off. n <= 1056: about 16 us */
static void aram(int to_aram, void *ram, u32 at, u32 n)
{
    u32 r = (u32)MEM_VIRTUAL_TO_PHYSICAL(ram);
    while (DSP16(0x0A) & 0x200) ;
    DSP16(0x20) = r >> 16; DSP16(0x22) = r;
    DSP16(0x24) = at >> 16; DSP16(0x26) = at;
    DSP16(0x28) = (to_aram ? 0 : 0x8000) | n >> 16; DSP16(0x2A) = n;
    while (DSP16(0x0A) & 0x200) ;
}

/* --- lists. Interrupts off --- */
static void unlink_slot(u32 s) { next[prev[s]] = next[s]; prev[next[s]] = prev[s]; }
static void link_new(u32 s, int l) { u32 h = slots + l; prev[s] = h; next[s] = next[h]; prev[next[h]] = s; next[h] = s; }
static void link_old(u32 s, int l) { u32 h = slots + l; next[s] = h; prev[s] = prev[h]; next[prev[h]] = s; prev[h] = s; }
static int list_of(u32 page) { return page >= SOUND_FIRST ? 0 : 1; }
static int pinned(u32 page) { return page >= TEX_FIRST && page < TEX_END; }
#define PINNED_SLOTS (TEX_END - TEX_FIRST)

static void store(u32 page, const u8 *data, int old)
{
    u32 s, level;
    int l = list_of(page), pin = pinned(page);
    if (slot_of[page] != NONE) return;
    level = IRQ_Disable();
    if (pin) s = page - TEX_FIRST;
    else if ((l || in_list[0] < SOUND_PAGES) && free_slots) s = PINNED_SLOTS + --free_slots;
    else {
        int from = (l == 0 && in_list[0] >= SOUND_PAGES) || !in_list[1] ? 0 : 1;
        s = prev[slots + from];
        unlink_slot(s); in_list[from]--;
        slot_of[page_of[s]] = NONE;
    }
    IRQ_Restore(level);
    for (u32 o = 0; o < PAGE; o += 1024) {
        level = IRQ_Disable();
        aram(1, (void *)(data + o), aram_base + s * PAGE + o, 1024);
        IRQ_Restore(level);
    }
    level = IRQ_Disable();
    page_of[s] = page;
    slot_of[page] = s;
    if (!pin) {
        if (old) link_old(s, l); else link_new(s, l);
        in_list[l]++;
    }
    IRQ_Restore(level);
}

/* a piece of one page from ARAM; 0 = not there */
static int fetch(u32 off, u8 *dst, u32 n)
{
    static u8 bounce[1024 + 64] __attribute__((aligned(32)));
    u32 page = off / PAGE, start = off & ~31u, len = ((off + n + 31) & ~31u) - start;
    u32 level = IRQ_Disable(), s = slot_of[page];
    if (s != NONE) {
        DCInvalidateRange(bounce, len);
        aram(0, bounce, aram_base + s * PAGE + start % PAGE, len);
        memcpy(dst, bounce + off - start, n);
        if (!pinned(page)) { unlink_slot(s); link_new(s, list_of(page)); }
    }
    IRQ_Restore(level);
    return s != NONE;
}

/* --- loader --- */
extern int rom_waits;
static volatile int halt, halted;

static void trouble(void)
{
    u64 t = gettime();
    volatile int *stop = sd_stop;
    rom_stats.errors++;
    rom_waits = 1;
    sd_stop = 0;
    plat_log("rom: source lost, waiting");
    while (src_restart()) {
        if (halt) for (;;) { halted = 1; usleep(1000000); }
        if (ticks_to_millisecs(gettime() - t) > 1500)
            scr_message(src_kind == SRC_SD ? "SD card? Put the same card back to go on." : "The disc cannot be read. Please check it.", 2);
        usleep(200000);
    }
    rom_waits = 0;
    sd_stop = stop;
    scr_message("", 0);
    plat_log("rom: source is back");
}

/* --- each page is checked when it arrives. Only for a disc image: a ROM file is read and checked completely at its first start --- */
static const u32 *page_check;       /* CRC-32 of each page, or 0 */
static u32 crc_table[256];

static int page_good(u32 page, const u8 *p)
{
    u32 c = ~0u;
    if (!page_check) return 1;
    for (const u8 *e = p + PAGE; p < e; p++) c = crc_table[(c ^ *p) & 0xFF] ^ c >> 8;
    return ~c == page_check[page];
}

/* somebody waits for this page and it arrived damaged: read it again until it is right. The game never gets damaged data */
static void read_again(u32 page, u8 *p)
{
    u64 t = gettime();
    volatile int *stop = sd_stop;
    int tries = 0;
    sd_stop = 0;
    do {
        if (halt) for (;;) { halted = 1; usleep(1000000); }
        if (tries++ == 0) { rom_stats.errors++; plat_log("rom: page %07X is damaged, reading it again", (unsigned)(page * PAGE)); }
        if (tries > 4) {
            rom_waits = 1;
            scr_message(src_kind == SRC_SD ? "The game file is damaged: copy it anew" : "The disc is damaged", 2);
            if (ticks_to_millisecs(gettime() - t) > 1000) usleep(200000);
        }
        while (src_read(page * PAGE, PAGE, p)) trouble();
    } while (!page_good(page, p));
    if (rom_waits) { rom_waits = 0; scr_message("", 0); }
    sd_stop = stop;
}

u64 card_cpu_us;         /* the CPU fetches every byte from the card itself, about 0.45 ms per KB */

static u32 missing_run(u32 page, u32 most)
{
    u32 n = 0;
    while (n < most && page + n < PAGES && slot_of[page + n] == NONE) n++;
    return n;
}

/* old: the pages go to the end of the list that is thrown out first. Returns the pages that arrived */
static u32 load(u32 page, u32 count, int background, int old)
{
    u64 t = gettime();
    int r;
    sd_stop = background ? &urgent : 0;
    while ((r = src_read(page * PAGE, count * PAGE, buffer)) < 0) trouble();
    sd_stop = 0;
    u32 got = r ? src_got / PAGE : count, bad = 0;
    for (u32 i = 0; i < got; i++) if (!page_good(page + i, buffer + i * PAGE)) {
        if (background) bad |= 1u << i;         /* left out: it is read again if the game asks for it */
        else read_again(page + i, buffer + i * PAGE);
    }
    DCFlushRange(buffer, UNIT * PAGE);
    for (u32 i = 0; i < got; i++) if (!(bad >> i & 1)) store(page + i, buffer + i * PAGE, old);
    rom_stats.device_us += ticks_to_microsecs(gettime() - t);
    rom_stats.device_kb += got * PAGE >> 10;
    if (src_kind == SRC_SD) card_cpu_us += got * (PAGE / 512) * sd_sector_us;
    return got;
}

static u32 unit(void) { return src_kind == SRC_DISC ? UNIT : 1; }

static void answer(Request *r)
{
    for (u32 p = r->page, e = p + r->count; p < e;) {
        u32 n = missing_run(p, UNIT), want = e - p > unit() ? e - p : unit();
        if (!n) { p++; continue; }              /* came with something else meanwhile */
        p += load(p, n < want ? n : want, 0, 0);
    }
    u32 level = IRQ_Disable();
    urgent--;
    r->used = 3;
    r->done = 1;
    IRQ_Restore(level);
}

/* a table the runtime wants to find again at the next start (see rom_note_read) */
static u8 *note, *new_note;
static u32 note_length, new_length;

static void save_note(void)
{
    u8 *p = new_note;
    src_save_table(p, new_length);
    new_note = 0;
    free(p);
}

static void (*volatile card_jobs[4])(void);
static volatile u32 jobs_in, jobs_out;

/* something else that uses the SD card, done by the loader between two reads */
void rom_card_job(void (*job)(void))
{
    u32 level = IRQ_Disable();
    int waits = 0;
    for (u32 i = jobs_out; i != jobs_in; i++) waits |= card_jobs[i % 4] == job;
    if (!waits && jobs_in - jobs_out < 4) card_jobs[jobs_in++ % 4] = job;
    IRQ_Restore(level);
    LWP_SemPost(work);
}

int rom_card_busy(void) { return jobs_in != jobs_out; }

static void do_card_job(void)
{
    card_jobs[jobs_out % 4]();
    jobs_out++;
    if (src_kind == SRC_SD && src_restart()) trouble();     /* libfat has started the card anew */
}

static void read_ahead(void)
{
    u32 p = ahead[ahead_out % 256], n = missing_run(p, 1);
    ahead_out++;
    while (n && n < UNIT && ahead_out != ahead_in && ahead[ahead_out % 256] == p + n && slot_of[p + n] == NONE) { n++; ahead_out++; }
    if (n && n < unit()) n = missing_run(p, unit());
    if (n) load(p, n, 1, 0);
}

static void fill(void)
{
    if (fill_page < fill_end) {
        u32 n = missing_run(fill_page, 4);
        if (n > fill_end - fill_page) n = fill_end - fill_page;
        fill_page += n ? load(fill_page, n, 1, fill_step) : 1;
    } else if (fill_step++ == 0) {              /* the textures are done: now the end of the archive, as much as fits */
        u32 keep = SOUND_PAGES - in_list[0], room = free_slots > keep ? free_slots - keep : 0;
        fill_end = ARCHIVE_END;
        fill_page = ARCHIVE_END > TEX_END + room ? ARCHIVE_END - room : TEX_END;
    } else plat_log("rom: background loading done, %u KB in %u ms", rom_stats.device_kb, rom_stats.device_us / 1000);
}

int rom_reading(void)
{
    for (int i = 0; i < REQUESTS; i++) if (requests[i].used == 2 && !requests[i].done) return 1;
    return 0;
}

/* after a crash: the loader ends its read and leaves the card alone. 0 = done */
int rom_stop(void)
{
    if (loader == LWP_THREAD_NULL) return 0;
    if (LWP_GetSelf() == loader) return -1;
    halt = 1;
    sd_stop = &halt;
    LWP_SetThreadPriority(loader, 100);
    LWP_SemPost(work);
    for (int i = 0; i < 200 && !halted; i++) usleep(10000);
    return halted ? 0 : -1;
}

/* nonzero while the loader waits for the card to come back */
int rom_waits;

/* What this takes from the game: background reads only get the time in which the game and the sound wait (priority 20, below all
 * others). Only a read that somebody waits for goes before the game: 4 KB, 1.8 ms with a card, then the next request is looked
 * at. The runtime asks for up to 32 KB at a time, but then the asking thread itself is the one that waits. */
static void *loader_main(void *arg)
{
    for (;;) {
        while (halt) { halted = 1; usleep(1000000); }
        Request *r = 0;
        for (int i = 0; i < REQUESTS; i++)
            if (requests[i].used == 2 && (!r || requests[i].sound > r->sound)) r = &requests[i];
        if (r) { answer(r); continue; }
        if (new_note) { save_note(); continue; }
        if (rom_card_busy()) { do_card_job(); continue; }
        LWP_SetThreadPriority(LWP_GetSelf(), 20);   /* below the game: works while that waits */
        if (urgent) LWP_SetThreadPriority(LWP_GetSelf(), 100);
        else if (ahead_out != ahead_in) read_ahead();
        else if (fill_step < 2) fill();
        else LWP_SemWait(work);
    }
    return arg;
}

/* --- interface --- */
static void look_ahead(u32 page)
{
    if (page >= PAGES || slot_of[page] != NONE || ahead_in - ahead_out >= 256) return;
    for (u32 i = ahead_out; i != ahead_in; i++) if (ahead[i % 256] == page) return;
    ahead[ahead_in % 256] = page;
    ahead_in++;
    LWP_SemPost(work);
}

static void read_plain(u32 off, void *dst, u32 n)
{
    u8 *d = dst;
    int sound = off / PAGE >= SOUND_FIRST;
    rom_stats.reads++;
    rom_stats.bytes += n;
    if (off >= rom_size) { memset(dst, 0, n); return; }
    if (n > rom_size - off) { memset(d + (rom_size - off), 0, n - (rom_size - off)); n = rom_size - off; }
    if (!n) return;
    u32 last = (off + n - 1) / PAGE, from = off, end = off + n;
    while (n) {
        u32 k = PAGE - off % PAGE;
        if (k > 1024) k = 1024;
        if (k > n) k = n;
        if (fetch(off, d, k)) { off += k; d += k; n -= k; continue; }
        /* not in the cache: ask the loader for this page and the rest of the read */
        static int told;
        if (!src_has(from, end - from) && told < 8) { told++; plat_log("rom: %07X is in no file of the disc", (unsigned)from); }
        Request *r = 0;
        u64 t = gettime();
        while (!r) {
            u32 level = IRQ_Disable();
            for (int i = 0; i < REQUESTS && !r; i++) if (!requests[i].used) { r = &requests[i]; r->used = 1; }
            IRQ_Restore(level);
            if (!r) usleep(500);
        }
        r->page = off / PAGE;
        r->count = last + 1 - r->page > UNIT ? UNIT : last + 1 - r->page;
        r->sound = sound;
        r->done = 0;
        u32 level = IRQ_Disable();
        r->used = 2;
        urgent++;
        IRQ_Restore(level);
        LWP_SetThreadPriority(loader, 100);
        LWP_SemPost(work);
        rt_wait(&r->done);
        r->used = 0;
        u32 us = ticks_to_microsecs(gettime() - t);
        rom_stats.misses++;
        rom_stats.wait_us += us;
        if (sound) { rom_stats.sound_misses++; if (us > 33000) rom_stats.late_sound++; }
        else if (us > rom_stats.max_wait_us) rom_stats.max_wait_us = us;
    }
    if (sound) for (u32 i = 1; i <= (src_kind == SRC_DISC ? UNIT : 2); i++) look_ahead(last + i);
}

void rom_read(u32 off, void *dst, u32 n)
{
    read_plain(off, dst, n);
    mod_apply(off, dst, n);
}

void rom_hint(u32 off, u32 n)
{
    if (!n || off >= rom_size || n > 0x100000) return;
    rom_stats.hints++;
    for (u32 p = off / PAGE; p <= (off + n - 1) / PAGE; p++) look_ahead(p);
}

/* 1 = filled with what rom_note_write stored for this ROM file at an earlier start. Once: the copy in memory is given up */
int rom_note_read(void *dst, u32 length)
{
    int ok = note && note_length == length;
    if (ok) memcpy(dst, note + 32, length);
    free(note);
    note = 0;
    return ok;
}

/* The loader writes it to the SD card at once; reads wait for it. Meant for the start, before anything moves */
void rom_note_write(const void *src, u32 length)
{
    u8 *p;
    if (src_kind != SRC_SD || new_note || length > 0x10000 || !(p = malloc(length))) return;
    memcpy(p, src, length);
    new_length = length;
    new_note = p;
    LWP_SemPost(work);
}

/* --- start --- */
static const u32 good_sha1[5] = { ROM_SHA1 };       /* from config/builds.json, through the Makefile */

int rom_start(void (*progress)(u32))
{
    AR_Init(NULL, 0);
    aram_base = AR_GetBaseAddress();
    slots = (AR_GetSize() - aram_base) / PAGE;
    if (slots > 4096) slots = 4096;
    free_slots = slots - PINNED_SLOTS;
    page_of = malloc(3 * 2 * (slots + 2));
    buffer = memalign(32, UNIT * PAGE);
    if (!page_of || !buffer) return -1;
    prev = page_of + slots + 2;
    next = prev + slots + 2;
    for (u32 l = 0; l < 2; l++) prev[slots + l] = next[slots + l] = slots + l;
    memset(slot_of, 0xFF, sizeof slot_of);
    fill_page = TEX_FIRST; fill_end = TEX_END; fill_step = 0;
    if (src_checks(&page_check)) return -2;
    for (u32 i = 0; i < 256; i++) {
        u32 c = i;
        for (int k = 0; k < 8; k++) c = c >> 1 ^ (c & 1 ? 0xEDB88320u : 0);
        crc_table[i] = c;
    }
    if (!src_verified()) {
        /* once for a new file: read all of it; the textures go into the cache on the way */
        Sha1 s;
        u32 out[5];
        sha1_init(&s);
        for (u32 p = 0; p < PAGES; p += UNIT) {
            if (!(p & 63) && progress) progress(p * PAGE);
            while (src_read(p * PAGE, UNIT * PAGE, buffer)) trouble();
            sha1_add(&s, buffer, UNIT * PAGE);
            DCFlushRange(buffer, UNIT * PAGE);
            for (u32 i = 0; i < UNIT; i++) if (pinned(p + i)) store(p + i, buffer + i * PAGE, 0);
        }
        sha1_end(&s, out);
        if (memcmp(out, good_sha1, 20)) {
            plat_log("rom: SHA-1 %08X %08X %08X %08X %08X is wrong", (unsigned)out[0], (unsigned)out[1], (unsigned)out[2], (unsigned)out[3], (unsigned)out[4]);
            return -2;
        }
        src_remember();
    }
    note = src_table(&note_length);
    rom_size = PAGES * PAGE;
    LWP_SemInit(&work, 0, 1 << 20);
    if (LWP_CreateThread(&loader, loader_main, NULL, NULL, 32 * 1024, 20)) return -1;
    return 0;
}
