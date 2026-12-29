/* Inside the renderer only; the interface for other parts is port/include/port.h. What the commands mean: docs/graphics.md */
#ifndef GFX_INT_H
#define GFX_INT_H
#include <gccore.h>
#include <string.h>
#include <malloc.h>
#include "port.h"

/* --- sizes --- */
#define PIC_W 292                       /* the game's picture */
#define PIC_H 216
#define EFB_W 640                       /* where it is drawn; the 64 lines below are for small off-screen pictures */
#define EFB_H 464
#define SIDE_Y EFB_H
#define SIDE_H 64
#define SCALE_X ((f32)EFB_W / PIC_W)
#define SCALE_Y ((f32)EFB_H / PIC_H)
#ifndef FIFO_SIZE
#define FIFO_SIZE (256 * 1024)
#endif
#ifndef TEX_POOL_SIZE
#define TEX_POOL_SIZE (1536 * 1024)
#endif
#define SNAP_W 320                      /* copies of the picture used as texture: half size */
#define SNAP_H 232

/* --- geometry mode --- */
enum { GEO_Z = 1, GEO_SHADE = 4, GEO_CULL_FRONT = 0x200, GEO_CULL_BACK = 0x400, GEO_FOG = 0x10000, GEO_LIGHT = 0x20000,
       GEO_TEXGEN = 0x40000, GEO_TEXGEN_LINEAR = 0x80000, GEO_SMOOTH = 0x200000, GEO_LIGHT_DIR = 0x400000 };
/* --- other mode, low word --- */
enum { OM_ACOMP = 1, OM_ZPRIM = 4, OM_AA = 8, OM_ZCMP = 0x10, OM_ZUPD = 0x20, OM_CVG_X_ALPHA = 0x1000, OM_FORCE_BL = 0x4000 };

/* a vertex after the transform. The first 20 bytes go to the graphics chip as they are */
typedef struct {
    f32 x, y, z;                        /* perspective: clip x, y and -w; orthographic: x/w, y/w and depth */
    u32 rgba;
    union { struct { s16 s, t; }; u32 st; };
    u32 clip;                           /* a bit for each side of the view it is outside of */
    f32 w;
    u32 pad;
} __attribute__((aligned(32))) Vert;

typedef struct { u8 fmt, siz, pal, cms, cmt, masks, maskt, shifts, shiftt; u16 line, tmem, uls, ult, lrs, lrt; } Tile;

/* colour registers the shaders use */
typedef struct { u32 prim, env, fog, blend, fill; u8 prim_lod, min_level, k4, k5; u16 prim_z; } Colours;

enum { D_COMBINE = 1, D_TEX = 2, D_MODE = 4, D_GEO = 8, D_PROJ = 0x10, D_VIEW = 0x20, D_SCISSOR = 0x40, D_COLOUR = 0x80, D_ALL = 0xFF };

typedef struct { u32 addr; u16 width; u8 siz, kind; } Target;
enum { T_MAIN, T_DEPTH, T_SMALL, T_COPY };      /* kinds of colour image */

typedef struct {
    u32 dirty;
    u32 geo, om_h, om_l, cc_h, cc_l;
    Colours col;
    Tile tile[8];
    u32 timg; u16 timg_w; u8 timg_siz;
    u8 tex_on, tex_level, tex_tile;
    u16 tex_s, tex_t;                   /* scale for the vertices */
    f32 view_scale[4], view_trans[4];
    u16 sc[4];                          /* scissor, 10.2 */
    Target target;
    u32 main_addr;                      /* frame buffer drawn into by this task */
    u32 zimg;
    u32 frame;
    u8 no_near, flat2d;
    u8 rect_mode;                       /* the chip is set up for rectangles: their kind + 1, or 0 */
    u32 after_rects;                    /* what else to set before the next triangle */
    u32 seg[16];
    f32 depth_a, depth_b; u8 ortho;     /* clip z = a * clip w + b */
} Gfx;
extern Gfx g;

/* numbers for tests and tuning, reset for every task */
typedef struct { u32 cmds, tris, tris_sent, verts, lit, rects, binds, decodes, decode_bytes, shaders, state, begins, stages, snaps, evictions; } GfxStats;
extern GfxStats gfx_stats;

/* --- gfx_main.c --- */
void gfx_log_once(u32 id, const char *fmt, u32 a, u32 b);
int  gpu_busy(void);
void gpu_wait(void);                    /* until everything sent so far is drawn; resets the chip if that takes too long */
void gpu_finish_later(void);            /* everything for this picture is sent */
void gfx_setup_chip(void);
void gfx_draw_picture(u32 phys, u8 *texture);
static inline u32 seg_addr(u32 a) { return (g.seg[a >> 24 & 15] + (a & 0xFFFFFF)) & 0xFFFFFF; }
static inline int ram_ok(u32 phys, u32 len) { return phys >= 0x400 && phys + len <= 0x400000; }

/* The chip hangs when it gets another number of vertices than announced: counted in the strict build */
#ifdef PORT_STRICT
extern int strict_vertices;
static inline void draw_begin(u8 what, u16 n)
{
    if (strict_vertices) plat_fatal("gfx: vertex count is off by %d", strict_vertices);
    strict_vertices = n;
    GX_Begin(what, GX_VTXFMT0, n);
}
static inline void draw_end(void) { if (strict_vertices) plat_fatal("gfx: %d vertices missing", strict_vertices); GX_End(); }
#define VERTEX_SENT() (strict_vertices--)
#else
static inline void draw_begin(u8 what, u16 n) { GX_Begin(what, GX_VTXFMT0, n); }
static inline void draw_end(void) { GX_End(); }
#define VERTEX_SENT() ((void)0)
#endif

/* --- gfx_cmd.c --- */
void gfx_walk(u32 list);

/* --- gfx_vtx.c --- */
extern Vert vtx_slot[64];
void vtx_reset(void);
void vtx_matrix(u32 w0, u32 phys);
void vtx_pop(u32 count);
void vtx_light_count(u32 bytes);
void vtx_settle(void);                  /* before something changes that colours of loaded vertices depend on */
void vtx_lights_changed(void);
void vtx_light_load(u32 offset, u32 phys, u32 bytes);
void vtx_eye_word(u32 offset, u32 value);
void vtx_set_microcode(u32 data_phys);
void vtx_load(u32 phys, u32 first, u32 count);
void vtx_modify(u32 w0, u32 w1);
/* gfx_ps.S and gfx_vtxc.c */
typedef struct { f32 r, g, b, power, x, y, z, n[3]; } Light;
/* one group of vertices, a value in each array: eye x y z, normal x y z, light r g b, extra r g b */
typedef struct { f32 a[12][68]; } __attribute__((aligned(32))) LightWork;
void gfx_ps_begin(u32 save[4]);
void gfx_ps_end(const u32 save[4]);
#define VTX_LOOPS(p) \
    void p##transform(Vert *o, const void *n64, const f32 *m, u32 count, f32 near); \
    void p##eye(LightWork *k, const void *n64, const f32 *m, u32 count, const s8 *normals); \
    void p##base(LightWork *k, const f32 *ambient, const Light *directional, u32 pairs); \
    void p##light(LightWork *k, const Light *l, u32 pairs, f32 one); \
    void p##light2(LightWork *k, const Light *l, const Light *l2, u32 pairs, f32 one); \
    void p##lights_dir(LightWork *k, const Light *l, const u32 *list, u32 lights, u32 pairs, f32 one); \
    void p##colour(Vert *o, const LightWork *k, const void *n64, u32 count, const f32 *c); \
    void p##mat_read(f32 *out, const void *n64); \
    void p##mat_mul(f32 *out, const f32 *a, const f32 *b);
VTX_LOOPS(v_)
VTX_LOOPS(c_)
extern u32 vtx_normals;                 /* physical address of the x, y normals, two bytes for each slot */
extern s16 vtx_fog_mul, vtx_fog_add;
u32  tri_run(const u32 *pc);            /* draws all triangle commands from pc on, returns their number */

/* --- gfx_state.c --- */
void state_reset(void);
void state_triangles(void);             /* brings the chip up to date before triangles */
void state_rect(int textured, int copy, int fill); /* the same before a rectangle */
int  state_squeezed(void);

/* --- gfx_comb.c --- */
enum { COMB_GAME, COMB_COPY, COMB_SHADE };          /* the game's combiner, only the texture, only the vertex colour */
enum { USE_T0 = 1, USE_T1 = 2, USE_LEVELS = 4, USE_DETAIL = 8 };
void comb_reset(void);
int  comb_apply(int kind);              /* returns what it needs: USE_... */
void comb_colours(void);

/* --- gfx_tex.c --- */
void tex_reset(void);
void tex_begin(void);
void tex_load_block(u32 w0, u32 w1);
void tex_load_tile(u32 w0, u32 w1);
void tex_load_palette(u32 w0, u32 w1);
void tex_bind(int unit, int tile, int levels);
int tex_lost(int unit);
void tex_share(u32 least);              /* third texture: how much of the coarse one is seen, by distance */
void tex_changed(void);                 /* texture memory was written: the chip's texture cache is old */
void tex_sync(void);
u32  tex_source(int tile);              /* where the tile was loaded from, 0 = unknown */
void tex_matrix(int unit, f32 ms, f32 os, f32 mt, f32 ot);
extern u32 tex_pool_used;

/* --- gfx_texconv.c --- */
typedef struct {
    const u8 *src;
    const u16 *pal;                     /* colour index formats */
    u32 stride;                         /* bytes between rows */
    u8 fmt, siz, ia_pal, swap;          /* swap: odd rows have their halves swapped */
    u16 w, h;                           /* size to make */
    u16 mask_s, mask_t;                 /* the picture repeats after this many texels (0: does not) */
    u8 mir_s, mir_t;
} TexSource;
u32  conv_format(int fmt, int siz, int ia_pal);
u32  conv_size(u32 gx_format, u32 w, u32 h);
void conv_level(const TexSource *s, u8 *out);

/* --- gfx_fb.c --- */
typedef struct { void *data; u16 w, h; u32 fmt; f32 ms, os, mt, ot; } Surface;  /* texture made by the chip, and where in it */
void fb_reset(void);
void fb_begin(void);
void fb_set_target(u32 w0, u32 addr);
int  fb_surface(u32 phys, Surface *out);            /* 1 = this N64 address is a picture the chip holds */
int  fb_copy_rect(int x0, int y0, int x1, int y1, int tile, int s, int t); /* 1 = the rectangle was a copy into memory */
void fb_drawn_into(void);
void fb_clear(int x0, int y0, int x1, int y1, int colour);   /* depth, if wanted also colour, of a part of the drawing area */
void fb_end(void);
u16  fb_depth16(u32 z24);
u32  fb_picture(int i);                 /* physical address of the game's frame buffer 0 or 1 */

/* --- gfx_present.c --- */
void present_init(void);
void present_copy(u32 phys);            /* the drawn picture becomes this frame buffer */
void present_drawn(void);               /* from the draw-done interrupt */
void present_read(u32 phys, u16 *out);  /* the finished picture as the N64 would have it */
void present_ram(u32 phys);             /* N64 memory now holds the newest version */

/* --- gfx_rect.c --- */
void rect_fill(u32 w0, u32 w1);
void rect_tex(u32 w0, u32 w1, u32 st, u32 d, int flip);
/* corners in N64 pixels, depth 0 to 1, texture position in 1/32 texel */
void rect_draw(f32 x0, f32 y0, f32 x1, f32 y1, f32 z, u32 rgba, f32 s0, f32 t0, f32 s1, f32 t1, int flip);
#endif
