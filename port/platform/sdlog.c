/* Small text files on an SD card: test results and crash reports. Never touches an existing file or a memory card. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <fat.h>
#include <sdcard/gcsd.h>
#include "gc.h"

int slot_id(int slot, u32 *id)
{
    u32 v = 0;
    int size;
    *id = 0;
    for (int i = 0; EXI_ProbeEx(slot) == 0 && i < 40; i++) usleep(10000);
    if (EXI_ProbeEx(slot) != 1) return 0;
    if (!EXI_GetID(slot, 0, &v)) return 0;
    *id = v;
    size = v & 0xFC;
    if (v == 0xFFFFFFFF) return 2;                              /* nobody drives the line: an SD adapter (or its empty holder) */
    return !(v >> 16) && !(v & 3) && size && !(size & (size - 1)) ? 1 : 3;
}

/* libfat does not report failed writes when a file is closed, so read it back after a new mount */
static int same(const char *path, const char *const *text, int parts)
{
    FILE *f = fopen(path, "rb");
    int ok = f != 0;
    for (int t = 0; t < parts && ok; t++)
        for (const char *p = text[t]; *p && ok; p++) ok = fgetc(f) == (u8)*p;
    if (ok) ok = fgetc(f) == EOF;
    if (f) fclose(f);
    return ok;
}

/* a new file prefixNN.ext from bytes; returns 0 when it is stored */
int sd_save_bytes(const char *prefix, const char *ext, const u8 *data, u32 bytes)
{
    static const DISC_INTERFACE *const io[3] = { &__io_gcsda, &__io_gcsdb, &__io_gcsd2 };
    static const u8 order[3] = { 1, 2, 0 };
    int ret = -1;
    u32 id;
    for (int k = 0; k < 3 && ret; k++) {
        int p = order[k];
        char path[32];
        if (p < 2 && slot_id(p, &id) != 2) continue;
        if (!fatMountSimple("sd", io[p])) continue;
        for (int i = 0; i < 100; i++) {
            snprintf(path, sizeof path, "sd:/%s%02d.%s", prefix, i, ext);
            int fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0666);
            if (fd < 0) { if (errno == EEXIST) continue; break; }
            ret = write(fd, data, bytes) == (int)bytes ? 0 : -1;
            if (close(fd)) ret = -1;
            break;
        }
        fatUnmount("sd");
    }
    return ret;
}

int sd_save_text(const char *prefix, const char *const *text, int parts, char *where, int n)
{
    static const DISC_INTERFACE *const io[3] = { &__io_gcsda, &__io_gcsdb, &__io_gcsd2 };
    static const u8 order[3] = { 1, 2, 0 };
    int ret = -1;
    u32 id;
    for (int k = 0; k < 3 && ret; k++) {
        int p = order[k];
        char path[32];
        struct stat st;
        FILE *f;
        if (p < 2 && slot_id(p, &id) != 2) continue;
        if (!fatMountSimple("sd", io[p])) continue;
        for (int i = 0; i < 100; i++) {
            snprintf(path, sizeof path, "sd:/%s%02d.TXT", prefix, i);
            if (stat(path, &st) == 0) continue;
            /* EXCL: an existing file stays as it is even if stat could not see it because of a read error */
            int fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0666);
            if (fd < 0) { if (errno == EEXIST) continue; break; }
            f = fdopen(fd, "wb");
            if (!f) { close(fd); break; }
            ret = 0;
            for (int t = 0; t < parts; t++) if (fputs(text[t], f) < 0) ret = -1;
            if (fclose(f)) ret = -1;
            fatUnmount("sd");
            if (!fatMountSimple("sd", io[p])) return -1;
            if (!same(path, text, parts)) ret = -1;
            if (!ret) snprintf(where, n, "%s on SD in %s", path + 4, sd_place[p]);
            break;
        }
        fatUnmount("sd");
    }
    return ret;
}

/* Small files of a fixed size: the saved game. On the card the ROM is on, else on the first SD card found. */
static const DISC_INTERFACE *mount_sd(void)
{
    static const DISC_INTERFACE *const io[3] = { &__io_gcsda, &__io_gcsdb, &__io_gcsd2 };
    static const u8 order[3] = { 1, 2, 0 };
    u32 id;
    if (src_kind == SRC_SD) return fatMountSimple("sd", io[src_place]) ? io[src_place] : 0;
    for (int k = 0; k < 3; k++) {
        int p = order[k];
        if ((p == 2 || slot_id(p, &id) == 2) && fatMountSimple("sd", io[p])) return io[p];
    }
    return 0;
}

static int read_all(const char *path, void *data, u32 size)
{
    int fd = open(path, O_RDONLY), ok = fd >= 0 && read(fd, data, size) == (int)size;
    if (fd >= 0) close(fd);
    return ok ? 0 : -1;
}

int sd_found(void)
{
    if (!mount_sd()) return 0;
    fatUnmount("sd");
    return 1;
}

int sd_file_read(const char *name, void *data, u32 size)
{
    char path[32];
    if (!mount_sd()) return -1;
    snprintf(path, sizeof path, "sd:/%s", name);
    int e = read_all(path, data, size);
    fatUnmount("sd");
    return e;
}

int sd_file_write(const char *name, const void *data, u32 size)
{
    char path[32];
    struct stat st;
    const DISC_INTERFACE *io = mount_sd();
    int e = -1;
    if (!io) return -1;
    snprintf(path, sizeof path, "sd:/%s", name);
    int old = stat(path, &st) == 0;
    if (!old || st.st_size <= (off_t)size) {                /* a longer file of this name is not ours */
        int fd = open(path, O_WRONLY | O_CREAT, 0666);
        if (fd >= 0) {
            e = write(fd, data, size) == (int)size ? 0 : -1;
            if (close(fd)) e = -1;
        }
    }
    fatUnmount("sd");
    if (!e) {                                               /* a new mount, so that it comes from the card */
        u8 *back = malloc(size);
        if (!back || !fatMountSimple("sd", io)) e = -1;
        else { if (read_all(path, back, size) || memcmp(back, data, size)) e = -1; fatUnmount("sd"); }
        free(back);
    }
    return e;
}
