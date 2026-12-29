/* Textures. Texture memory of the N64 is not copied: only where each part of it was loaded from is remembered. A texture is
 * converted when it is first drawn and kept in a pool. Every use in a new frame checks a few words of the source. */
#include "gfx_int.h"

#define LOADS 32
#define ENTRIES 1024                    /* power of two */
#define HASH_SIZE 1024
#define MAX_LEVELS 6

typedef struct { u16 tmem, words, line; u8 rows_known, swap; u32 addr, stride; } Load;
static Load loads[LOADS];
static u32 load_next;
static u32 pal_addr[16];                /* where each group of 16 palette entries came from */

typedef struct {
    u32 addr, pal;                      /* the first five words are the key */
    u32 shape, size, wrap;
    u32 check[4], frame, offset, bytes;
    GXTexObj obj;
    u16 next;
    u8 live;
} Entry;
static Entry entry[ENTRIES];
static u16 hash_head[HASH_SIZE];
static u32 entry_next;                  /* entries are used in turn, in the same order as the pool */
static u32 entry_oldest;
static u8 *pool;
static u32 pool_next;
u32 tex_pool_used;
static u32 frame = 1;
static u8 cache_old;
static u8 white[32] __attribute__((aligned(32)));
static GXTexObj white_obj;
static u32 bound[2][8];                 /* what is in the chip now */
static f32 mtx_now[3][4];
static const void *obj_now[2];
static u8 lost[2];                      /* the selected texture is no longer in the pool */
#define SHARE_LEVELS 3
static u8 share[160] __attribute__((aligned(32)));      /* 8x8, 4x4, 2x2 and 1x1, 8 bits */
static GXTexObj share_obj;
static u8 share_least = 0xFF, share_now;

void tex_reset(void)
{
    if (!pool) pool = memalign(32, TEX_POOL_SIZE);
    if (!pool) plat_fatal("gfx: no memory for textures");
    memset(entry, 0, sizeof entry);
    memset(hash_head, 0xFF, sizeof hash_head);
    entry_next = entry_oldest = pool_next = tex_pool_used = 0;
    memset(white, 0xFF, sizeof white);
    DCFlushRange(white, sizeof white);
    GX_InitTexObj(&white_obj, white, 8, 8, GX_TF_I4, GX_REPEAT, GX_REPEAT, GX_FALSE);
    cache_old = 1;
    tex_begin();
}

static void make_room(void);
static u32 frame_bytes;                 /* converted in this frame */
void tex_begin(void)
{
    load_next = 0;
    memset(loads, 0, sizeof loads);
    memset(pal_addr, 0, sizeof pal_addr);
    memset(bound, 0, sizeof bound);
    memset(mtx_now, 0, sizeof mtx_now);
    obj_now[0] = obj_now[1] = 0; share_now = 0;
    frame++;
    frame_bytes = 0;
    make_room();
}

void tex_changed(void) { cache_old = 1; obj_now[0] = obj_now[1] = 0; share_now = 0; memset(bound, 0, sizeof bound); }

void tex_sync(void)
{
    if (cache_old) { GX_InvalidateTexAll(); cache_old = 0; }
}

/* --- loads --- */
static void add_load(u32 tmem, u32 words, u32 line, u32 addr, u32 stride, int swap)
{
    Load *l = &loads[load_next++ % LOADS];
    l->tmem = tmem; l->words = words; l->line = line; l->addr = addr; l->stride = stride; l->swap = swap;
    g.dirty |= D_TEX;
}

void tex_load_block(u32 w0, u32 w1)
{
    const Tile *t = &g.tile[w1 >> 24 & 7];
    u32 sl = w0 >> 12 & 0xFFF, tl = w0 & 0xFFF, sh = w1 >> 12 & 0xFFF;
    u32 bytes = ((sh - sl + 1) << t->siz) >> 1;
    u32 addr = g.timg + (((tl * g.timg_w + sl) << g.timg_siz) >> 1);
    if (sh < sl) return;
    add_load(t->tmem, (bytes + 7) >> (t->siz == 3 ? 4 : 3), 0, addr, 0, !(w1 & 0xFFF));
}

void tex_load_tile(u32 w0, u32 w1)
{
    Tile *t = &g.tile[w1 >> 24 & 7];
    u32 sl = w0 >> 14 & 0x3FF, tl = w0 >> 2 & 0x3FF, sh = w1 >> 14 & 0x3FF, th = w1 >> 2 & 0x3FF;
    u32 stride = (g.timg_w << g.timg_siz) >> 1;
    if (sh < sl || th < tl) return;
    add_load(t->tmem, t->line * (th - tl + 1), t->line, g.timg + tl * stride + ((sl << g.timg_siz) >> 1), stride, 0);
}

void tex_load_palette(u32 w0, u32 w1)
{
    const Tile *t = &g.tile[w1 >> 24 & 7];
    u32 sl = w0 >> 14 & 0x3FF, n = (w1 >> 14 & 0x3FF) - sl + 1, first = t->tmem & 0xFF;
    u32 addr = g.timg + sl * 2 + (w0 >> 2 & 0x3FF) * g.timg_w * 2;
    for (u32 i = 0; i < n; i += 16)
        if ((first + i) >> 4 < 16) pal_addr[(first + i) >> 4] = addr + i * 2;
    g.dirty |= D_TEX;
}

/* finds the newest load that covers this place in texture memory */
static const Load *find_load(u32 tmem)
{
    for (u32 i = 1; i <= LOADS && i <= load_next; i++) {
        const Load *l = &loads[(load_next - i) % LOADS];
        if (tmem >= l->tmem && tmem < (u32)l->tmem + l->words) return l;
    }
    return 0;
}

static u32 locate(const Tile *t, u32 *stride, int *swap)
{
    const Load *l = find_load(t->tmem);
    u32 unit = t->siz == 3 ? 16 : 8, off;
    if (!l) return 0;
    off = t->tmem - l->tmem;
    *swap = l->swap;
    if (!l->line) { *stride = t->line * unit; return l->addr + off * unit; }
    *stride = l->stride;
    if (t->line && t->line != l->line) gfx_log_once(0xF500, "gfx: tile line %u, loaded with %u", t->line, l->line);
    return l->addr + off / l->line * l->stride + off % l->line * unit;
}

u32 tex_source(int tile)
{
    u32 stride; int swap;
    return locate(&g.tile[tile], &stride, &swap);
}

/* --- pool --- */
static void drop_oldest(void)
{
    Entry *e = &entry[entry_oldest];
    if (e->live) {
        u16 *p = &hash_head[(e->addr >> 3 ^ e->addr >> 13 ^ e->pal >> 5 ^ e->size) % HASH_SIZE];
        while (*p != 0xFFFF && *p != entry_oldest) p = &entry[*p].next;
        if (*p == entry_oldest) *p = e->next;
        e->live = 0;
        gfx_stats.evictions++;
    }
    entry_oldest = (entry_oldest + 1) % ENTRIES;
}

/* The chip may still read textures used in this frame: finish drawing before their memory is used again */
static int in_use(const Entry *e) { return e->live && e->frame == frame; }
static void make_free(u32 bytes)
{
    Entry *e = &entry[entry_oldest];
    if (in_use(e)) {
        gfx_log_once(4, "gfx: no free texture memory: %u bytes wanted, %u converted in this frame; waited", bytes, frame_bytes);
        gpu_wait();
        frame++;
    }
    /* a selected texture that goes away must be looked up again */
    for (int i = 0; i < 2; i++)
        if (e->live && obj_now[i] == &e->obj) { obj_now[i] = 0; bound[i][0] = 0; lost[i] = 1; }
    drop_oldest();
}

/* At the start of a frame the last one is drawn, so nothing has to be waited for: keep free room ahead in the pool. A texture that
 * is still wanted is converted again and is then among the newest. */
#define ROOM (TEX_POOL_SIZE / 8 < 256 * 1024 ? TEX_POOL_SIZE / 8 : 256 * 1024)
static void make_room(void)
{
    while (entry_oldest != entry_next) {
        u32 at = entry[entry_oldest].offset;
        if ((at >= pool_next ? at : at + TEX_POOL_SIZE) - pool_next >= ROOM) break;
        drop_oldest();
    }
}

static Entry *new_entry(u32 bytes)
{
    Entry *e;
    frame_bytes += bytes;
    if (pool_next + bytes > TEX_POOL_SIZE) {
        while (entry_oldest != entry_next && entry[entry_oldest].offset >= pool_next) make_free(bytes);
        pool_next = 0;
    }
    /* entries lie in the pool in the order of their age */
    while (entry_oldest != entry_next && entry[entry_oldest].offset >= pool_next && entry[entry_oldest].offset < pool_next + bytes) make_free(bytes);
    if ((entry_next + 1) % ENTRIES == entry_oldest) make_free(bytes);
    e = &entry[entry_next];
    entry_next = (entry_next + 1) % ENTRIES;
    e->offset = pool_next; e->bytes = bytes;
    pool_next += bytes;
    if (pool_next > tex_pool_used) tex_pool_used = pool_next;
    return e;
}

/* --- drawing --- */
/* Has the game put something else there? Reading is slow when it misses the cache, so one of four sets of a few lines is looked
 * at, another one in every frame */
static u32 lines(u32 h, u32 addr, u32 bytes, u32 part)
{
    const u32 *p = N64_PTR((addr & ~31u) | 0x80000000);
    u32 n = (bytes + (addr & 31)) >> 5, step = n > 24 ? n / 6 : n >= 16 ? 4 : n >= 8 ? 2 : 1, at = step * part >> 2;
    if (n < 2) { p = N64_PTR((addr & ~3u) | 0x80000000); for (u32 i = 0; i < bytes >> 2; i++) h = (h << 5 | h >> 27) + (h ^ p[i]); return h; }
    for (; at < n; at += step)
        for (u32 i = at || !(addr & 31) ? 1 : 6;        /* the first line may begin with other data */
             i < 8; i += 2) h = (h << 5 | h >> 27) + (h ^ p[at * 8 + i]);
    return h;
}

static u32 content(u32 addr, u32 bytes, u32 pal, u32 pal_bytes, u32 part)
{
    u32 h = lines(bytes, addr, bytes, part);
    return pal_bytes ? lines(h, pal, pal_bytes, part) : h;
}

static inline f32 shift_scale(u32 s)
{
    static const f32 t[16] = { 1, 1/2.f, 1/4.f, 1/8.f, 1/16.f, 1/32.f, 1/64.f, 1/128.f, 1/256.f, 1/512.f, 1/1024.f, 32, 16, 8, 4, 2 };
    return t[s & 15];
}

/* making room for the second texture may have taken the first */
int tex_lost(int unit) { return lost[unit]; }

void tex_matrix(int unit, f32 ms, f32 os, f32 mt, f32 ot)
{
    f32 *n = mtx_now[unit];
    if (n[0] == ms && n[1] == os && n[2] == mt && n[3] == ot) return;
    n[0] = ms; n[1] = os; n[2] = mt; n[3] = ot;
    Mtx m;
    memset(m, 0, sizeof m);
    m[0][0] = ms; m[0][3] = os; m[1][1] = mt; m[1][3] = ot;
    GX_LoadTexMtxImm(m, GX_TEXMTX0 + 3 * unit, GX_MTX2x4);
}

static void load_obj(int unit, GXTexObj *o)
{
    if (obj_now[unit] == o) return;
    obj_now[unit] = o;
    gfx_stats.binds++;
    GX_LoadTexObj(o, unit ? GX_TEXMAP1 : GX_TEXMAP0);
}

/* one direction of a tile: size of the converted texture, how it goes on outside of it */
static void axis(u32 cm, u32 mask, u32 extent, u32 *size, u32 *fold, u32 *mir, u32 *wrap)
{
    u32 period = mask ? 1u << mask : 0;
    *fold = 0; *mir = 0;
    if (period && !(cm & 2)) { *size = period; *wrap = cm & 1 ? GX_MIRROR : GX_REPEAT; return; }
    *wrap = GX_CLAMP;
    *size = extent;
    if (!period || extent <= period) return;
    if (extent > 512) { *size = period; *wrap = cm & 1 ? GX_MIRROR : GX_REPEAT; return; }
    if (cm & 1) { *fold = period; *mir = 1; } else *fold = period;
}

/* The N64 mixes the first two textures by texels per pixel, but not less than a given share (0 to 31) of the second. The chip cannot
 * use that number in a stage, but it picks smaller versions of a texture by it: each version is filled with its share. */
void tex_share(u32 least)
{
    static const u8 start[SHARE_LEVELS + 1] = { 0, 64, 96, 128 };
    if (share_least != least) {
        if (share_least != 0xFF) { gfx_log_once(20, "gfx: second value %u for detail textures", least, 0); gpu_wait(); }
        share_least = least;
        for (int i = 0; i <= SHARE_LEVELS; i++) {
            u32 v = 255 >> (SHARE_LEVELS - i);
            if (v < least * 8) v = least * 8;
            memset(share + start[i], v, i ? 32 : 64);
        }
        DCFlushRange(share, sizeof share);
        GX_InitTexObj(&share_obj, share, 8, 8, GX_TF_I8, GX_REPEAT, GX_REPEAT, GX_TRUE);
        GX_InitTexObjLOD(&share_obj, GX_LIN_MIP_LIN, GX_LINEAR, 0, SHARE_LEVELS, 0, GX_FALSE, GX_FALSE, GX_ANISO_1);
        cache_old = 1; share_now = 0;
    }
    if (!share_now) { GX_LoadTexObj(&share_obj, GX_TEXMAP2); share_now = 1; }
    tex_matrix(2, SCALE_X / 32, 0, SCALE_Y / 32, 0);    /* times 8 for the levels, divided by its size of 8 */
}

static void draw_nothing(int unit)
{
    load_obj(unit, &white_obj);
    tex_matrix(unit, 1, 0, 1, 0);
}

void tex_bind(int unit, int tile, int levels)
{
    const Tile *t = &g.tile[tile & 7];
    u32 stride = 0, w, h, ws, wt, fs, ft, ms, mt, pal = 0, pal_bytes = 0;
    int swap = 0, linear = (g.om_h >> 12 & 3) != 0;
    u32 addr = locate(t, &stride, &swap);
    u32 tw = ((t->lrs - t->uls) & 0xFFF) / 4 + 1, th = ((t->lrt - t->ult) & 0xFFF) / 4 + 1;
    u32 tlut = g.om_h >> 14 & 3;
    int fmt = t->fmt;
    Surface sf;
    lost[unit] = 0;
    f32 half = linear ? 0.5f : 0, ss = shift_scale(t->shifts), st = shift_scale(t->shiftt);
    if (!addr) { gfx_log_once(5, "gfx: texture %08X was not loaded", t->tmem, 0); draw_nothing(unit); return; }
    if (fb_surface(addr, &sf)) {
        static GXTexObj sobj[2];
        GX_InitTexObj(&sobj[unit], sf.data, sf.w, sf.h, sf.fmt, GX_CLAMP, GX_CLAMP, GX_FALSE);
        obj_now[unit] = 0;
        load_obj(unit, &sobj[unit]);
        obj_now[unit] = 0; bound[unit][0] = 0;
        tex_matrix(unit, ss / 32 * sf.ms, sf.os + (half - t->uls * 0.25f) * sf.ms, st / 32 * sf.mt, sf.ot + (half - t->ult * 0.25f) * sf.mt);
        return;
    }
    axis(t->cms, t->masks, tw, &w, &fs, &ms, &ws);
    axis(t->cmt, t->maskt, th, &h, &ft, &mt, &wt);
    if (t->siz < 2 && tlut & 2) fmt = 2;
    else if (t->siz < 2 && fmt != 3) fmt = 4;           /* without a palette small texels are brightness */
    if (fmt == 2) {
        pal = pal_addr[t->siz ? 0 : t->pal];
        pal_bytes = t->siz ? 512 : 32;
        if (!pal || !ram_ok(pal, pal_bytes)) { gfx_log_once(6, "gfx: no palette", tile, 0); draw_nothing(unit); return; }
    }
    u32 rows = ft ? ft : h, bytes = stride * rows;
    if (w > 1024 || h > 1024 || !stride || !ram_ok(addr, bytes)) {
        gfx_log_once(7, "gfx: bad texture size %08X at %08X", w << 16 | h, addr);
        draw_nothing(unit); return;
    }
    /* smaller versions: each must be exactly half the size */
    if (levels > 1) {
        int n = 1;
        if (fs || ft || w & (w - 1) || h & (h - 1)) levels = 1;
        if (levels > MAX_LEVELS) levels = MAX_LEVELS;
        while (n < levels && tile + n < 8) {
            const Tile *u = &g.tile[tile + n];
            if (u->fmt != t->fmt || u->siz != t->siz || w >> n < 1 || h >> n < 1 || !(w >> n | h >> n)) break;
            if ((t->masks && u->masks + n != t->masks) || (t->maskt && u->maskt + n != t->maskt) || !find_load(u->tmem)) break;
            n++;
        }
        levels = n;
    }
    u32 key[5] = { addr, pal, fmt | t->siz << 3 | (fmt == 2 && tlut == 3) << 5 | swap << 6 | levels << 8 | linear << 12 | t->masks << 16 | t->maskt << 20 | ms << 24 | mt << 25,
                   w << 16 | h, stride << 8 | ws << 4 | wt };
    Entry *e = 0;
    if (memcmp(bound[unit], key, sizeof key)) {
        u32 slot = (addr >> 3 ^ addr >> 13 ^ pal >> 5 ^ key[3]) % HASH_SIZE;
        for (u32 i = hash_head[slot]; i != 0xFFFF; i = entry[i].next)
            if (!memcmp(&entry[i], key, sizeof key)) { e = &entry[i]; break; }
        if (e && e->frame != frame && e->check[frame & 3] != content(addr, bytes, pal, pal_bytes, frame & 3)) {
            e->wrap = ~0u; e = 0;       /* old version: never found again */
        }
        if (!e) {
            TexSource s = { .src = N64_PTR(addr | 0x80000000), .pal = N64_PTR(pal | 0x80000000), .stride = stride, .fmt = fmt, .siz = t->siz,
                            .ia_pal = fmt == 2 && tlut == 3, .swap = swap, .w = w, .h = h, .mask_s = fs, .mask_t = ft, .mir_s = ms, .mir_t = mt };
            u32 f = conv_format(s.fmt, s.siz, s.ia_pal), total = 0, at;
            for (int i = 0; i < levels; i++) total += conv_size(f, w >> i, h >> i);
            total = (total + 31) & ~31;
            if (total > TEX_POOL_SIZE / 2) { draw_nothing(unit); return; }
            e = new_entry(total);
            memcpy(e, key, sizeof key);
            for (u32 i = 0; i < 4; i++) e->check[i] = content(addr, bytes, pal, pal_bytes, i);
            e->live = 1;
            e->next = hash_head[slot]; hash_head[slot] = e - entry;
            at = e->offset;
            for (int i = 0; i < levels; i++) {
                if (i) {
                    int sw = 0;
                    u32 str = 0, a = locate(&g.tile[tile + i], &str, &sw);
                    s.w = w >> i; s.h = h >> i;
                    if (!str || !ram_ok(a, str * s.h)) { gfx_log_once(8, "gfx: bad small texture", a, str); break; }
                    s.src = N64_PTR(a | 0x80000000); s.stride = str; s.swap = sw;
                }
                conv_level(&s, pool + at);
                at += conv_size(f, s.w, s.h);
            }
            DCFlushRange(pool + e->offset, total);
            cache_old = 1;
            GX_InitTexObj(&e->obj, pool + e->offset, w, h, f, ws, wt, levels > 1);
            if (levels > 1) GX_InitTexObjLOD(&e->obj, linear ? GX_LIN_MIP_LIN : GX_NEAR_MIP_NEAR, linear ? GX_LINEAR : GX_NEAR, 0, levels - 1, 0, GX_FALSE, GX_FALSE, GX_ANISO_1);
            else GX_InitTexObjLOD(&e->obj, linear ? GX_LINEAR : GX_NEAR, linear ? GX_LINEAR : GX_NEAR, 0, 0, 0, GX_FALSE, GX_FALSE, GX_ANISO_1);
        }
        e->frame = frame;
        memcpy(bound[unit], key, sizeof key);
        load_obj(unit, &e->obj);
    }
    ss /= 32 * w; st /= 32 * h;
    tex_matrix(unit, ss, (half - t->uls * 0.25f) / w, st, (half - t->ult * 0.25f) / h);
}
