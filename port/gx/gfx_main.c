/* Start, one task from beginning to end, waiting for the chip, and getting it back when it hangs */
#include "gfx_int.h"

Gfx g;
GfxStats gfx_stats;
#ifdef PORT_STRICT
int strict_vertices;
#endif
static void *fifo;
static volatile u8 busy;                /* a draw-done signal is on its way */
static u32 task_number;
static u8 cleared;                      /* the chip's picture memory holds noise after power on */

void gfx_log_once(u32 id, const char *fmt, u32 a, u32 b)
{
    static u32 seen[64], n;
    for (u32 i = 0; i < n; i++) if (seen[i] == id) return;
    if (n == 64) return;
    seen[n++] = id;
    char s[128];
    strcpy(s, fmt); strcat(s, " (task %u)\n");
    plat_log(s, a, b, task_number);
}

static void on_drawn(void)
{
    busy = 0;
    present_drawn();
}

/* libogc hands out eight areas of the chip's texture memory in turn, so that textures of one draw can get the same one. Emulators
 * do not show that. Here every texture unit has its own area. */
static GXTexRegion region[8];
static GXTexRegion *region_of(GXTexObj *o, u8 unit) { (void)o; return &region[unit & 7]; }

/* what never changes. Sent again for every picture, so that a lost command cannot spoil more than one */
static void setup_state(void)
{
    Mtx m;
    for (int i = 0; i < 8; i++) GX_InitTexCacheRegion(&region[i], GX_FALSE, i << 15, GX_TEXCACHE_32K, 0x80000 + (i << 15), GX_TEXCACHE_32K);
    GX_SetTexRegionCallback(region_of);
    GX_InvalidateTexAll();
    GX_SetPixelFmt(GX_PF_RGB8_Z24, GX_ZC_LINEAR);
    GX_SetColorUpdate(GX_TRUE);
    GX_SetAlphaUpdate(GX_FALSE);
    GX_SetDither(GX_FALSE);
    GX_SetClipMode(GX_CLIP_ENABLE);
    GX_SetCopyClamp(GX_CLAMP_TOP | GX_CLAMP_BOTTOM);
    GX_SetFieldMode(GX_FALSE, GX_FALSE);
    GX_ClearVtxDesc();
    GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_S16, 0);
    guMtxIdentity(m);
    GX_LoadPosMtxImm(m, GX_PNMTX0);
    GX_SetCurrentMtx(GX_PNMTX0);
    GX_SetNumChans(1);
    GX_SetChanCtrl(GX_COLOR0A0, GX_DISABLE, GX_SRC_VTX, GX_SRC_VTX, GX_LIGHTNULL, GX_DF_NONE, GX_AF_NONE);
    GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_TEXMTX0);
    GX_SetTexCoordGen(GX_TEXCOORD1, GX_TG_MTX2x4, GX_TG_TEX0, GX_TEXMTX1);
    GX_SetTexCoordGen(GX_TEXCOORD2, GX_TG_MTX2x4, GX_TG_TEX0, GX_TEXMTX2);
    GX_SetNumIndStages(0);
    GX_SetZTexture(GX_ZT_DISABLE, GX_TF_Z8, 0);
    GX_SetFog(GX_FOG_NONE, 0, 1, 0, 1, (GXColor){ 0, 0, 0, 0 });
    GX_SetTevSwapModeTable(GX_TEV_SWAP0, GX_CH_RED, GX_CH_GREEN, GX_CH_BLUE, GX_CH_ALPHA);
    for (int i = 0; i < 16; i++) GX_SetTevSwapMode(i, GX_TEV_SWAP0, GX_TEV_SWAP0);
    for (int i = 0; i < 16; i++) GX_SetTevDirect(i);
}

void gfx_setup_chip(void)
{
    GX_SetDrawDoneCallback(on_drawn);
    setup_state();
    cleared = 0;
}

void gfx_init(void)
{
    fifo = memalign(32, FIFO_SIZE);
    if (!fifo) plat_fatal("gfx: no memory for the command buffer");
    memset(fifo, 0, FIFO_SIZE);
    DCFlushRange(fifo, FIFO_SIZE);      /* else these zeros are written later, over the first commands */
    GX_Init(fifo, FIFO_SIZE);
    present_init();
    gfx_setup_chip();
    tex_reset();
    fb_reset();
    state_reset();
    comb_reset();
}

/* the last command: an interrupt tells when everything before it is drawn */
void gpu_finish_later(void)
{
    busy = 1;
    GX_SetDrawDone();
    GX_Flush();
}

static void recover(void)
{
    u8 over, under, idle, cmd, brk;
    GX_GetGPStatus(&over, &under, &idle, &cmd, &brk);
    plat_log("gfx: the graphics chip hangs in task %u: over %u under %u read idle %u command idle %u break %u\n", task_number, over, under, idle, cmd, brk);
    plat_log("gfx: combiner %06X %08X mode %06X %08X target %08X\n", g.cc_h, g.cc_l, g.om_h, g.om_l, g.target.addr);
    GX_AbortFrame();
    GX_Init(fifo, FIFO_SIZE);
    busy = 0;
    gfx_setup_chip();
    present_init();
    tex_reset();
    fb_reset();
    comb_reset();
    state_reset();
}

static void wait_drawn(void)
{
    u64 t0 = plat_ticks_us();
    while (busy) if (plat_ticks_us() - t0 > 1000000) { recover(); return; }
}

void gpu_wait(void)
{
    wait_drawn();
    gpu_finish_later();
    wait_drawn();
}

int gpu_busy(void) { return busy; }

void gfx_run_task(const N64Task *task)
{
    u32 list = task->data_ptr & 0x1FFFFFFF;
    task_number++;
    memset(&gfx_stats, 0, sizeof gfx_stats);
    if (!ram_ok(list, 8) || list & 7) { plat_log("gfx: bad task, list at %08X\n", task->data_ptr); return; }
    wait_drawn();                       /* the last picture is complete and, if wanted, on its way to the screen */
    memset(g.seg, 0, sizeof g.seg);
    memset(g.tile, 0, sizeof g.tile);
    g.geo = 0; g.tex_on = 0; g.tex_level = 0; g.tex_tile = 0;
    g.frame++;
    setup_state();
    GX_InvVtxCache();
    state_reset();
    comb_reset();
    tex_begin();
    tex_changed();
    fb_begin();
    if (!cleared) { cleared = 1; fb_clear(0, 0, EFB_W, EFB_H + SIDE_H, 1); }
    vtx_reset();
    vtx_set_microcode(task->ucode_data & 0x1FFFFFFF);
    u32 save[4];
    gfx_ps_begin(save);
    gfx_walk(list);
    gfx_ps_end(save);
    fb_end();
    if (g.main_addr) present_copy(g.main_addr);
    gpu_finish_later();
}

/* a picture in N64 memory over the whole drawing area */
void gfx_draw_picture(u32 phys, u8 *texture)
{
    static GXTexObj o;
    TexSource s = { .src = N64_PTR(0x80000000 | phys), .stride = PIC_W * 2, .fmt = 0, .siz = 2, .w = PIC_W, .h = PIC_H };
    u32 bytes = conv_size(GX_TF_RGB5A3, PIC_W, PIC_H);
    conv_level(&s, texture);
    DCFlushRange(texture, bytes);
    tex_changed(); tex_sync();
    GX_InitTexObj(&o, texture, PIC_W, PIC_H, GX_TF_RGB5A3, GX_CLAMP, GX_CLAMP, GX_FALSE);
    g.target = (Target){ phys, PIC_W, 2, T_MAIN };
    g.sc[0] = g.sc[1] = 0; g.sc[2] = PIC_W * 4; g.sc[3] = PIC_H * 4;
    state_reset();
    comb_reset();
    state_rect(-1, 1, 0);
    GX_LoadTexObj(&o, GX_TEXMAP0);
    tex_matrix(0, 1.0f / 32 / PIC_W, 0, 1.0f / 32 / PIC_H, 0);
    GX_SetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
    rect_draw(0, 0, PIC_W, PIC_H, 0, 0, 0, 0, PIC_W * 32, PIC_H * 32, 0);
    tex_changed();
}
