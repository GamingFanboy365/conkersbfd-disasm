/* Finds the game's data and reads from it: our own disc image or the user's ROM file on an SD card (slot B, serial port 2, slot A), or our
 * own disc in the drive.
 * Own read-only FAT16, FAT32 and exFAT code: it makes a list of the pieces of the file once, so that a read later is one
 * multi-block command without any table lookups. The file is never written. .v64 and .n64 byte orders are turned while reading. */
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <malloc.h>
#include <sys/stat.h>
#include <fat.h>
#include <ogc/lwp_watchdog.h>
#include <sdcard/gcsd.h>
#include "gc.h"
#include "../include/port.h"

#define ROM_BYTES 0x4000000u
int src_kind, src_place;
u32 src_got;
char src_name[48], src_problem[4][48];
static int problems;

typedef struct { u32 at, sector, count; } Piece;    /* file position and card position, all in sectors */
#define PIECES 2048
static Piece *piece;
static int pieces;
static int turn;                /* byte order of the file: 0 .z64, 1 .v64, 2 .n64 */
static u32 file_cluster, file_date, header_sum;
static u8 sec[512] __attribute__((aligned(32)));
static u32 sec_at = ~0u;

/* ways to read, best first; those that failed the start test are left out */
static const struct { int clock, flags; const char *name; } mode[] = {
    { EXI_SPEED32MHZ, SD_SLEEP, "32 MHz" }, { EXI_SPEED16MHZ, SD_SLEEP, "16 MHz" }, { EXI_SPEED8MHZ, SD_SLEEP, "8 MHz" },
    { EXI_SPEED16MHZ, SD_LIBRARY, "libogc" },       /* the last resort, when none of ours works */
};
#define MODES 4
static int now_mode = 1, mode_ok = 1 << 1 | 1 << 2;
static u32 mode_kbs[MODES];

static void problem(const char *fmt, ...)
{
    va_list a;
    if (problems >= 4) return;
    va_start(a, fmt);
    vsnprintf(src_problem[problems++], sizeof src_problem[0], fmt, a);
    va_end(a);
    plat_log("rom: %s", src_problem[problems - 1]);
}

static int card(u32 s, u32 n, void *b) { return sd_read(src_place, mode[now_mode].clock, s, n, b, mode[now_mode].flags); }
static u8 *sector(u32 s)
{
    if (s != sec_at) {
        sec_at = ~0u;
        for (int i = 0; card(s, 1, sec); i++) {
            plat_log("sd: sector %u with %s: error %X", s, mode[now_mode].name, sd_error);
            if (i & 1) {                            /* twice wrong: start the card again and take the next slower way */
                if (now_mode == MODES - 1) return 0;
                now_mode++;
                sd_start(src_place);
            }
        }
        sec_at = s;
    }
    return sec;
}

static u32 le16(const u8 *p) { return p[0] | p[1] << 8; }
static u32 le32(const u8 *p) { return p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24; }

/* --- file systems --- */
static struct { int type; u32 fat, data, per_cluster, root, root_sectors, clusters; } fs;   /* type 16, 32, 64 = exFAT */

static int fs_open(void)
{
    u32 start[5] = { 0 };
    u8 *b = sector(0);
    if (!b) return -1;
    if (b[510] == 0x55 && b[511] == 0xAA)
        for (int i = 0; i < 4; i++) if (b[446 + 16 * i + 4]) start[1 + i] = le32(b + 446 + 16 * i + 8);
    for (int i = 0; i < 5; i++) {
        u32 s = start[i];
        if (i && !s) continue;
        if (!(b = sector(s))) return -1;
        if (b[510] != 0x55 || b[511] != 0xAA) continue;
        if (!memcmp(b + 3, "EXFAT   ", 8)) {
            if (b[108] != 9) continue;
            fs.type = 64; fs.fat = s + le32(b + 80); fs.data = s + le32(b + 88); fs.clusters = le32(b + 92);
            fs.root = le32(b + 96); fs.per_cluster = 1u << b[109]; fs.root_sectors = 0;
            return 0;
        }
        u32 per = b[13], reserved = le16(b + 14), fats = b[16], entries = le16(b + 17), total = le16(b + 19), size = le16(b + 22);
        if (le16(b + 11) != 512 || !per || per & (per - 1) || !reserved || !fats || fats > 2) continue;
        if (!total) total = le32(b + 32);
        fs.root = 0;
        if (!size) { size = le32(b + 36); fs.root = le32(b + 44); }
        fs.fat = s + reserved; fs.per_cluster = per; fs.root_sectors = (entries * 32 + 511) / 512;
        u32 first = reserved + fats * size;
        fs.data = s + first + fs.root_sectors;
        fs.clusters = (total - first - fs.root_sectors) / per;
        if (fs.root) fs.type = 32;
        else if (fs.clusters >= 4085) { fs.type = 16; fs.root = fs.fat + fats * size; }     /* root: a sector here */
        else continue;
        return 0;
    }
    return 1;
}

static u32 next_cluster(u32 c)      /* 0 = end */
{
    if (c < 2 || c >= fs.clusters + 2) return 0;
    u32 per = fs.type == 16 ? 256 : 128;
    u8 *b = sector(fs.fat + c / per);
    if (!b) return 0;
    u32 n = fs.type == 16 ? le16(b + c % per * 2) : le32(b + c % per * 4) & (fs.type == 32 ? 0x0FFFFFFF : 0xFFFFFFFF);
    return n < 2 || n >= fs.clusters + 2 ? 0 : n;
}
static u32 cluster_sector(u32 c) { return fs.data + (c - 2) * fs.per_cluster; }

typedef struct { char name[13]; u8 dir, chain; u32 size, cluster, date; } Entry;   /* chain 0: the clusters are consecutive */
typedef struct { u32 cluster, at, left; Entry pend; int more, unit; } Dir;

/* cluster 0: the root directory */
static void dir_open(Dir *d, u32 cluster)
{
    memset(d, 0, sizeof *d);
    if (!cluster && fs.type == 16) { d->at = fs.root; d->left = fs.root_sectors * 16; return; }
    d->cluster = cluster ? cluster : fs.root;
    d->at = cluster_sector(d->cluster);
    d->left = fs.per_cluster * 16;
}

static u8 *dir_raw(Dir *d)
{
    if (d->unit == 16) { d->unit = 0; d->at++; }
    if (!d->left) {
        if (!d->cluster || !(d->cluster = next_cluster(d->cluster))) return 0;
        d->at = cluster_sector(d->cluster);
        d->left = fs.per_cluster * 16;
    }
    u8 *b = sector(d->at);
    if (!b) return 0;
    d->left--;
    return b + 32 * d->unit++;
}

static int dir_next(Dir *d, Entry *e)       /* 1 = got one */
{
    u8 *b;
    for (int guard = 0; guard < 65536 && (b = dir_raw(d)) && b[0]; guard++) {
        memset(e, 0, sizeof *e);
        if (fs.type == 64) {
            if (b[0] != 0x85) continue;
            e->dir = b[4] >> 4 & 1; e->date = le32(b + 12);
            if (!(b = dir_raw(d))) return 0;
            if (b[0] != 0xC0) continue;
            e->chain = !(b[1] & 2); e->cluster = le32(b + 20); e->size = le32(b + 28) ? ~0u : le32(b + 24);
            int n = b[3];
            if (!(b = dir_raw(d)) || b[0] != 0xC1) continue;
            for (int i = 0; i < 12 && i < n; i++) e->name[i] = b[2 + 2 * i] >= 'a' && b[2 + 2 * i] <= 'z' ? b[2 + 2 * i] - 32 : b[2 + 2 * i];
            return 1;
        }
        if (b[0] == 0xE5 || b[0] == '.' || (b[11] & 0x3F) == 0x0F || b[11] & 8) continue;
        int k = 0;
        for (int i = 0; i < 8 && b[i] != ' '; i++) e->name[k++] = b[i];
        if (b[8] != ' ') { e->name[k++] = '.'; for (int i = 8; i < 11 && b[i] != ' '; i++) e->name[k++] = b[i]; }
        e->dir = b[11] >> 4 & 1; e->chain = 1; e->size = le32(b + 28); e->date = le32(b + 22);
        e->cluster = le16(b + 26) | (fs.type == 32 ? le16(b + 20) << 16 : 0);
        return 1;
    }
    return 0;
}

static int map_file(const Entry *e)
{
    u32 left = e->size / 512, at = 0, c = e->cluster;
    pieces = 0;
    if (!e->chain) { piece[pieces++] = (Piece){ 0, cluster_sector(c), left }; return 0; }
    while (left) {
        u32 n = fs.per_cluster < left ? fs.per_cluster : left, s;
        if (c < 2) return -1;
        s = cluster_sector(c);
        if (pieces && piece[pieces - 1].sector + piece[pieces - 1].count == s) piece[pieces - 1].count += n;
        else if (pieces == PIECES) return -2;
        else piece[pieces++] = (Piece){ at, s, n };
        at += n; left -= n;
        if (left) c = next_cluster(c);
    }
    return 0;
}

/* --- what the header says --- */
static void turned(void *buffer, u32 n)
{
    u32 *p = buffer;
    if (turn == 1) for (u32 i = 0; i < n / 4; i++) p[i] = (p[i] & 0xFF00FF00) >> 8 | (p[i] & 0x00FF00FF) << 8;
    if (turn == 2) for (u32 i = 0; i < n / 4; i++) p[i] = __builtin_bswap32(p[i]);
}

/* 0 = the game's US version, 1 = some other N64 ROM, -1 = no ROM */
static int check_header(u8 *b, const char *name)
{
    u32 w = *(u32 *)b;
    if (w == 0x80371240) turn = 0; else if (w == 0x37804012) turn = 1; else if (w == 0x40123780) turn = 2; else return -1;
    turned(b, 512);
    header_sum = 0;
    for (int i = 0; i < 128; i++) header_sum = header_sum * 31 + ((u32 *)b)[i];
    if (!memcmp(b + 0x3B, "NFUE", 4)) return 0;
    if (!memcmp(b + 0x3B, "NFU", 3)) problem("%s: not the US version (%c)", name, b[0x3E]);
    else if (name[0]) problem("%s: another game", name);
    return 1;
}

/* --- the game's data as files of our own disc image, on the card (conker.gcm or .iso) or in the drive ---
 * data/layout.bin, made by port/tools/gcfiles.py, lists the files and the ROM positions that each one holds. The files are found by name
 * in the disc's file table, so they may lie anywhere on the disc. */
#define FILES 64
typedef struct { u32 at, size, pos; } File;         /* ROM position, size, place in the image; in order of at */
static File file[FILES];
static int files;                                   /* 0: the source is a ROM file */
static u32 checks_sha1[5], layout_at, layout_size;
static File checks, sizes;                          /* the port's own files, see port/tools/gcfiles.py */
static int in_drive;
#define PAGE_COUNT (ROM_BYTES / 4096)

static u8 *file_sector(u32 n)
{
    for (int i = 0; i < pieces; i++) if (n - piece[i].at < piece[i].count) return sector(piece[i].sector + n - piece[i].at);
    return 0;
}

static int image_bytes(u32 pos, u32 n, void *dst)
{
    for (u8 *d = dst; n;) {
        u32 in = pos % 512, k = 512 - in < n ? 512 - in : n;
        u8 *b;
        if (in_drive) {
            if (sec_at != pos / 512) {
                sec_at = ~0u;
                if (di_read(sec, 512, pos & ~511u, 5000)) return -1;
                sec_at = pos / 512;
            }
            b = sec;
        } else if (!(b = file_sector(pos / 512))) return -1;
        memcpy(d, b + in, k);
        d += k; pos += k; n -= k;
    }
    return 0;
}

/* place and size of a file by its path; fst: the file table with length bytes. 0 = found */
static int fst_find(const u8 *fst, u32 length, const char *path, u32 *pos, u32 *size)
{
    const u32 *e = (const u32 *)fst;
    u32 count = e[2], i = 1, end = count;
    if (count > length / 12) return 1;
    const char *names = (const char *)fst + 12 * count, *stop = (const char *)fst + length;
    while (i < end) {
        const char *name = names + (e[3 * i] & 0xFFFFFF);
        u32 n = strcspn(path, "/"), folder = e[3 * i] >> 24;
        if (name + n >= stop) return 1;
        if (!strncasecmp(name, path, n) && !name[n] && folder == (path[n] == '/')) {
            if (!folder) { *pos = e[3 * i + 1]; *size = e[3 * i + 2]; return 0; }
            end = e[3 * i + 2] < end ? e[3 * i + 2] : end;
            path += n + 1;
            i++;
        } else i = folder && e[3 * i + 2] > i ? e[3 * i + 2] : i + 1;
    }
    return 1;
}

typedef struct { u32 at, size; char path[40]; } LayoutFile;
typedef struct { char magic[8]; u32 count, sha1[5]; LayoutFile f[FILES]; } Layout;

/* a number that is different for other data; 0 = cannot be read */
static u32 layout_sum(void)
{
    static u32 b[128];
    u32 sum = 0;
    for (u32 o = 0; o < layout_size; o += sizeof b) {
        u32 n = layout_size - o < sizeof b ? layout_size - o : sizeof b;
        if (image_bytes(layout_at + o, n, b)) return 0;
        for (u32 i = 0; i < n / 4; i++) sum = sum * 31 + b[i];
    }
    return sum;
}

/* the image can be read with image_bytes. 0 = has all files, 1 = not our image, -1 = cannot be read or something is missing */
static int open_image(const char *name)
{
    u32 head[2], at, size;
    char id[6];
    int r = -1;
    files = 0;
    if (image_bytes(0, 6, id) || image_bytes(0x1C, 4, head)) return -1;
    if (memcmp(id, "CBFEHB", 6) || head[0] != 0xC2339F3D) return 1;
    if (image_bytes(0x424, 8, head)) return -1;
    if (head[1] < 24 || head[1] > 0x10000) { problem("%s: bad file table", name); return -1; }
    u8 *fst = malloc(head[1]);
    Layout *l = malloc(sizeof *l);
    if (!fst || !l || image_bytes(head[0], head[1], fst)) goto end;
    if (fst_find(fst, head[1], "data/layout.bin", &at, &size)) { problem("%s: no game data (older version?)", name); goto end; }
    if (size < 32 || size > sizeof *l || image_bytes(at, size, l)) goto end;
    if (memcmp(l->magic, "CBFDFS2", 8) || size != 32 + l->count * sizeof *l->f) { problem("%s: made for another version", name); goto end; }
    layout_at = at; layout_size = size;
    for (u32 i = 0; i < l->count; i++) {
        LayoutFile *f = &l->f[i];
        f->path[39] = 0;
        if (fst_find(fst, head[1], f->path, &at, &size) || size != f->size || (i && f->at < file[i - 1].at + file[i - 1].size)) {
            problem("%s: no good %s", name, f->path);
            goto end;
        }
        file[i] = (File){ f->at, f->size, at };
    }
    if (fst_find(fst, head[1], "data/checks.bin", &checks.pos, &checks.size) || checks.size != PAGE_COUNT * 4) { problem("%s: no good data/checks.bin", name); goto end; }
    if (fst_find(fst, head[1], "data/pictures/unpacked_sizes.bin", &sizes.pos, &sizes.size) || sizes.size > 0x20000) sizes.size = 0;
    memcpy(checks_sha1, l->sha1, sizeof checks_sha1);
    turn = 0;
    if (!(header_sum = layout_sum())) goto end;
    files = l->count;
    r = 0;
end:
    free(fst); free(l);
    return r;
}

/* first file that ends after a ROM position */
static int file_after(u32 at)
{
    int lo = 0, hi = files;
    while (lo < hi) { int m = (lo + hi) / 2; if (file[m].at + file[m].size > at) hi = m; else lo = m + 1; }
    return lo;
}

int src_has(u32 off, u32 n)
{
    int i = file_after(off);
    return !files || (i < files && file[i].at < off + n);
}


static int look(u32 cluster)        /* one directory; 0 = found */
{
    Dir d;
    Entry e;
    dir_open(&d, cluster);
    while (dir_next(&d, &e)) {
        if (e.dir || e.size < 0x100000 || e.cluster < 2) continue;
        u8 *b = sector(cluster_sector(e.cluster));
        if (!b) continue;
        /* by what is in it: the image may have any size, also exactly that of a ROM */
        int image = !memcmp(b, "CBFEHB", 6) && *(u32 *)(b + 0x1C) == 0xC2339F3D, r;
        files = 0;
        if (image) {
            if ((r = map_file(&e))) { problem(r == -2 ? "%s: in too many pieces, copy it anew" : "%s: damaged file table", e.name); continue; }
            if (open_image(e.name)) { files = 0; continue; }
        } else {
            if (e.size != ROM_BYTES) continue;
            r = check_header(b, e.name);
            sec_at = ~0u;
            if (r) continue;
            if ((r = map_file(&e))) { problem(r == -2 ? "%s: in too many pieces, copy it anew" : "%s: damaged file table", e.name); continue; }
        }
        file_cluster = e.cluster; file_date = e.date;
        snprintf(src_name, sizeof src_name, "%s%s in %s", e.name, image ? " (disc image)" : "", sd_place[src_place]);
        return 0;
    }
    return 1;
}

static u32 find_dir(const char *name)
{
    Dir d;
    Entry e;
    dir_open(&d, 0);
    while (dir_next(&d, &e)) if (e.dir && !strcmp(e.name, name)) return e.cluster;
    return 0;
}

/* tries every way to read on the same 64 KB, checked by the card's own checksums */
static void measure(void)
{
    u8 *b = memalign(32, 0x10000);
    int best = -1;
    mode_ok = 0;
    for (int m = 0; b && m < MODES; m++) {
        u64 t = gettime();
        int bad = 0;
        mode_kbs[m] = 0;
        for (int i = 0; i < 2 && !bad; i++) bad = sd_read(src_place, mode[m].clock, piece[0].sector, piece[0].count < 128 ? piece[0].count : 128, b, mode[m].flags);
        if (bad) { plat_log("sd: %s failed, error %X", mode[m].name, sd_error); if (m < MODES - 1) sd_start(src_place); continue; }
        mode_kbs[m] = 128000 / (ticks_to_millisecs(gettime() - t) + 1);
        mode_ok |= 1 << m;
        plat_log("sd: %s %u KB/s", mode[m].name, mode_kbs[m]);
        if (best < 0 || mode_kbs[m] > mode_kbs[best]) best = m;
        if (m == 1) break;
    }
    free(b);
    now_mode = best < 0 ? MODES - 1 : best;
}

void src_mode_text(char *s, int n)
{
    if (src_kind == SRC_SD) snprintf(s, n, "%s, %u KB/s, %d piece%s", mode[now_mode].name, mode_kbs[now_mode], pieces, pieces == 1 ? "" : "s");
    else snprintf(s, n, "disc");
}

static int find_disc(void)
{
    if (di_open(5000)) return 1;
    in_drive = 1; sec_at = ~0u;
    if (open_image("disc")) { in_drive = 0; sec_at = ~0u; files = 0; di_stop(); return 1; }        /* e.g. the disc of a loader */
    src_kind = SRC_DISC;
    strcpy(src_name, "disc");
    return 0;
}

int src_find(void)
{
    static const u8 order[3] = { 1, 2, 0 };
    u32 id;
    problems = files = in_drive = 0;
    memset(src_problem, 0, sizeof src_problem);
    if (!piece) piece = malloc(PIECES * sizeof *piece);
    if (!piece) return -1;
    for (int k = 0; k < 3; k++) {
        src_place = order[k];
        now_mode = 1; sec_at = ~0u;
        if (src_place < 2 && slot_id(src_place, &id) != 2) continue;    /* never talks to a memory card */
        if (sd_start(src_place)) continue;
        int r = fs_open();
        if (r) { problem(r < 0 ? "SD in %s: read error %X" : "SD in %s: not FAT or exFAT", sd_place[src_place], sd_error); continue; }
        u32 folder = find_dir("CONKER");
        if ((folder && look(folder) == 0) || look(0) == 0) { src_kind = SRC_SD; measure(); return 0; }
        problem("SD in %s: no game data in / or /CONKER", sd_place[src_place]);
    }
    if (find_disc() == 0) return 0;
    src_kind = SRC_NONE;
    return -1;
}

/* whole sectors of the file on the card, or of the disc. Sets src_got. 0 = done, 1 = stopped early, -1 = error */
static int raw(u32 pos, u32 n, u8 *b)
{
    src_got = 0;
    if (in_drive) { if (di_read(b, n, pos, 8000)) return -1; src_got = n; return 0; }
    u32 s = pos / 512, left = n / 512;
    int lo = 0, hi = pieces - 1;
    while (lo < hi) { int m = (lo + hi + 1) / 2; if (piece[m].at <= s) lo = m; else hi = m - 1; }
    while (left && lo < pieces) {
        u32 in = s - piece[lo].at, k = piece[lo].count - in;
        if (k > left) k = left;
        if (card(piece[lo].sector + in, k, b)) return -1;
        src_got += sd_done * 512;
        if (sd_done < k) break;                 /* stopped early for something more urgent */
        s += k; left -= k; b += k * 512; lo++;
    }
    return src_got < n;
}

static int read_once(u32 off, u32 n, u8 *b)
{
    static u8 edge[512] __attribute__((aligned(32)));
    u32 done = 0;
    int r = 0;
    if (!files) { r = raw(off, n, b); turned(b, src_got); return r; }
    /* the image tool places the files so that the sectors of a file are sectors of the ROM positions: only the ends of a file, and files
     * that somebody else has moved, go through edge */
    for (int i = file_after(off); done < n && !r;) {
        u32 at = off + done, k = n - done;
        if (i == files || file[i].at > at) {                /* no file has this */
            if (i < files && file[i].at - at < k) k = file[i].at - at;
            memset(b + done, 0, k);
            done += k;
            continue;
        }
        u32 in = at - file[i].at, pos = file[i].pos + in;
        if (k > file[i].size - in) k = file[i].size - in;
        if (pos % 512 || done % 32 || k < 512) {
            if (k > 512 - pos % 512) k = 512 - pos % 512;
            r = raw(pos & ~511u, 512, edge);
            if (!r) { memcpy(b + done, edge + pos % 512, k); done += k; }
        } else {
            r = raw(pos, k & ~511u, b + done);
            done += src_got;
        }
        if (off + done == file[i].at + file[i].size) i++;
    }
    src_got = done;
    return r;
}

/* a whole small file of the image. b is aligned to 32 and has room for whole sectors. 0 = done */
static int image_file(const File *f, u8 *b)
{
    if (f->pos % 512 == 0 && raw(f->pos, (f->size + 511) & ~511u, b) == 0) return 0;
    sec_at = ~0u;
    return image_bytes(f->pos, f->size, b);
}

int src_checks(const u32 **out)
{
    static u32 *b;
    *out = 0;
    if (!files) return 0;
    if (!b && !(b = memalign(32, PAGE_COUNT * 4))) return -1;
    for (int i = 0; i < 3; i++) {
        Sha1 s;
        u32 is[5];
        if (image_file(&checks, (u8 *)b)) continue;
        sha1_init(&s);
        sha1_add(&s, (u8 *)b, checks.size);
        sha1_end(&s, is);
        if (!memcmp(is, checks_sha1, sizeof is)) { *out = b; return 0; }
    }
    return -1;
}

int src_read(u32 off, u32 n, void *b)
{
    int r = 0;
    for (int i = 0; i < 4; i++) {
        if ((r = read_once(off, n, b)) >= 0) return r;
        plat_log("rom: read error %X at %07X", src_kind == SRC_SD ? sd_error : (u32)r, off);
        if (src_kind == SRC_SD && i == 1)       /* this way of reading is not reliable: take the next slower one */
            for (int m = now_mode + 1; m < MODES; m++) if (mode_ok >> m & 1 || m == MODES - 1) { now_mode = m; break; }
        if (src_kind == SRC_DISC && i == 1) di_open(8000);
        usleep(2000);
    }
    return -1;
}

int src_restart(void)
{
    u32 id, old = header_sum;
    if (src_kind == SRC_DISC) { sec_at = ~0u; return di_open(8000) || layout_sum() != old ? -1 : 0; }
    volatile int *stop = sd_stop;
    int r;
    if (src_place < 2 && slot_id(src_place, &id) != 2) return -1;
    if (sd_start(src_place)) return -1;
    sd_stop = 0; sec_at = ~0u;
    r = card(piece[0].sector, 1, sec) ? -1 : 0;
    if (!r && files) r = memcmp(sec, "CBFEHB", 6) || layout_sum() != old ? -1 : 0;
    else if (!r) { r = check_header(sec, "") || header_sum != old ? -1 : 0; header_sum = old; }
    sd_stop = stop;
    return r;
}

/* --- the note that the whole ROM was checked: a small text file CONKER.CHK beside other files of the card --- */
static void note_text(char *s, int n) { snprintf(s, n, "ROM checked\r\n%08X %08X %08X %d\r\n", (unsigned)file_cluster, (unsigned)file_date, (unsigned)header_sum, turn); }

int src_verified(void)
{
    char want[64];
    Dir d;
    Entry e;
    if (src_kind != SRC_SD || files) return 1;
    note_text(want, sizeof want);
    dir_open(&d, 0);
    while (dir_next(&d, &e))
        if (!e.dir && !strcmp(e.name, "CONKER.CHK") && e.cluster >= 2) {
            u8 *b = sector(cluster_sector(e.cluster));
            return b && e.size == strlen(want) && !memcmp(b, want, e.size);
        }
    return 0;
}

void src_remember(void)
{
    static const DISC_INTERFACE *const io[3] = { &__io_gcsda, &__io_gcsdb, &__io_gcsd2 };
    char s[64], old[16] = "";
    FILE *f;
    if (src_kind != SRC_SD) return;
    if (!fatMountSimple("sd", io[src_place])) { plat_log("rom: note not saved"); return; }
    if ((f = fopen("sd:/CONKER.CHK", "rb"))) { if (!fread(old, 11, 1, f)) old[0] = 0; fclose(f); }
    if (!f || !memcmp(old, "ROM checked", 11)) {       /* only ever replaces its own file */
        note_text(s, sizeof s);
        if ((f = fopen("sd:/CONKER.CHK", "wb"))) { fputs(s, f); if (fclose(f)) f = 0; }
    }
    fatUnmount("sd");
    sd_start(src_place);
    sec_at = ~0u;
    plat_log(src_verified() ? "rom: note saved" : "rom: note not saved");       /* reads it back */
}

/* --- CONKER.TAB: a table the game's side made from the ROM, so that it does not have to make it at every start --- */
typedef struct { char magic[8]; u32 cluster, date, sum, length, check, zero; } Head;    /* 32 bytes, then the table */

static u32 check_of(const u8 *p, u32 n) { u32 c = 1; while (n--) c = c * 31 + *p++; return c; }
static void head_for(Head *h, const u8 *data, u32 n)
{
    memset(h, 0, sizeof *h);
    memcpy(h->magic, "CBFDTAB1", 8);
    h->cluster = file_cluster; h->date = file_date; h->sum = header_sum; h->length = n; h->check = check_of(data, n);
}

/* a buffer from memalign with the head and the table, or 0 */
u8 *src_table(u32 *length)
{
    Dir d;
    Entry e;
    Head want;
    if (files) {                            /* made with the image */
        u8 *b = sizes.size ? memalign(32, sizeof(Head) + ((sizes.size + 511) & ~511u)) : 0;
        if (!b || image_file(&sizes, b + sizeof(Head))) { free(b); return 0; }
        *length = sizes.size;
        return b;
    }
    if (src_kind != SRC_SD) return 0;
    dir_open(&d, 0);
    while (dir_next(&d, &e)) {
        if (e.dir || strcmp(e.name, "CONKER.TAB") || e.cluster < 2 || e.size <= sizeof(Head) || e.size > 0x20000) continue;
        u8 *b = memalign(32, (e.size + 511) & ~511u);
        u32 c = e.cluster, n = (e.size + 511) / 512, at = 0;
        while (b && at < n && c >= 2) {
            u32 k = fs.per_cluster < n - at ? fs.per_cluster : n - at;
            if (card(cluster_sector(c), k, b + at * 512)) break;
            at += k;
            c = e.chain ? next_cluster(c) : c + 1;
        }
        if (b && at == n) {
            head_for(&want, b + sizeof want, e.size - sizeof want);
            if (!memcmp(&want, b, sizeof want)) { *length = e.size - sizeof want; return b; }
        }
        free(b);
        return 0;
    }
    return 0;
}

/* only while nothing else reads the card */
void src_save_table(const u8 *data, u32 n)
{
    static const DISC_INTERFACE *const io[3] = { &__io_gcsda, &__io_gcsdb, &__io_gcsd2 };
    Head h, old;
    u32 back = 0;
    FILE *f;
    if (src_kind != SRC_SD || files) return;
    head_for(&h, data, n);
    memset(&old, 0, sizeof old);
    if (fatMountSimple("sd", io[src_place])) {
        if ((f = fopen("sd:/CONKER.TAB", "rb"))) { if (!fread(&old, sizeof old, 1, f)) old.magic[0] = 0; fclose(f); }
        if (!f || !memcmp(old.magic, "CBFDTAB", 7)) {       /* only ever replaces its own file */
            if ((f = fopen("sd:/CONKER.TAB", "wb"))) { fwrite(&h, sizeof h, 1, f); fwrite(data, n, 1, f); fclose(f); }
        }
        fatUnmount("sd");
    }
    sd_start(src_place);
    sec_at = ~0u;
    free(src_table(&back));
    plat_log(back == n ? "rom: table saved, %u bytes" : "rom: table not saved", (unsigned)n);
}
