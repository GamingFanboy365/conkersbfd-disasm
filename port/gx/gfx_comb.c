/* The N64 colour combiner as TEV stages. Each combiner cycle is (A - B) * C + D for colour and for alpha. One stage does
 * D + A * C or a mix of two values, so a cycle takes one stage, or two when B is neither zero nor D.
 * Primitive colour: register 0. Environment colour: register 1. Fog tint: register 2 (colour times 1 - alpha). */
#include "gfx_int.h"

/* the values a term can have; the alpha of a colour is its number + 8 */
enum { CMB, T0, T1, PRIM, SHD, ENV, ONE, ZERO, CMB_A, T0_A, T1_A, PRIM_A, SHD_A, ENV_A, LOD, PLOD, K5, K4, TMP, KON };

typedef struct { u8 a, b, c, d, sub, noclamp, to_tmp; } Op;
typedef struct {
    u8 col[4], alp[4], csub, asub, cnoclamp, anoclamp, ctmp, atmp, tex, kc, ka;
} Stage;
#define MAX_STAGES 10
typedef struct { u32 h, l, flags; u8 count, uses, valid; Stage s[MAX_STAGES]; } Program;
#define PROGRAMS 128
static Program cache[PROGRAMS];
static const Program *now;             /* in the chip */

/* --- translation --- */
typedef struct { Op op[8]; int n; } Ops;

static void add(Ops *o, int a, int b, int c, int d)
{
    if (o->n < 8) o->op[o->n++] = (Op){ a, b, c, d, 0, 0, 0 };
}
static int is_tex(int v) { return v == T0 || v == T0_A ? 1 : v == T1 || v == T1_A ? 2 : 0; }

/* returns the value when the cycle only passes something on, else adds its steps and returns CMB */
static int cycle(Ops *o, int a, int b, int c, int d)
{
    if (c == LOD) return T0;            /* (T1 - T0) * level + T0: the chip mixes texture levels by itself */
    if (c == ZERO || a == b) return d;
    if (b == ZERO && c == ONE && d == ZERO) return a;
    if (a == ZERO && b == ZERO) return d;
    /* two different textures in one step: fetch the first one before */
    if (is_tex(a) && is_tex(c) && is_tex(a) != is_tex(c) && b != CMB && d != CMB) { add(o, ZERO, ZERO, ZERO, a); a = CMB; }
    if (a == ONE && d == ZERO) { add(o, c, ZERO, b, ZERO); return CMB; }
    if (b == ZERO) { add(o, ZERO, a, c, d); return CMB; }
    if (b == d) { add(o, b, a, c, ZERO); return CMB; }
    add(o, ZERO, a, c, d);
    o->op[o->n - 1].noclamp = 1;
    if (b == CMB || c == CMB || c == CMB_A) {
        o->op[o->n - 1].to_tmp = 1;
        add(o, ZERO, b, c, TMP);
    } else add(o, ZERO, b, c, CMB);
    o->op[o->n - 1].sub = 1;
    return CMB;
}

enum { FL_ENV0 = 1, FL_PRIM0 = 2, FL_ENV_A1 = 4, FL_PRIM_A1 = 8, FL_K5_1 = 0x10, FL_TWO = 0x20, FL_TINT = 0x40, FL_DETAIL = 0x80, FL_KIND = 0x100 };

static int value(int v, u32 flags, int alpha)
{
    if (!alpha) {
        if (v == ENV && flags & FL_ENV0) return ZERO;
        if (v == PRIM && flags & FL_PRIM0) return ZERO;
        if (v == ENV_A && flags & FL_ENV_A1) return ONE;
        if (v == PRIM_A && flags & FL_PRIM_A1) return ONE;
        if (v == K5 && flags & FL_K5_1) return ONE;
    } else {
        if (v == ENV && flags & FL_ENV_A1) return ONE;
        if (v == PRIM && flags & FL_PRIM_A1) return ONE;
    }
    return v;
}

static u8 tev_c(int v)
{
    static const u8 t[] = { GX_CC_CPREV, GX_CC_TEXC, GX_CC_TEXC, GX_CC_C0, GX_CC_RASC, GX_CC_C1, GX_CC_ONE, GX_CC_ZERO,
                            GX_CC_APREV, GX_CC_TEXA, GX_CC_TEXA, GX_CC_A0, GX_CC_RASA, GX_CC_A1, GX_CC_ZERO, GX_CC_KONST, GX_CC_KONST, GX_CC_KONST, GX_CC_C2, GX_CC_KONST };
    return t[v];
}
static u8 tev_a(int v)
{
    static const u8 t[] = { GX_CA_APREV, GX_CA_TEXA, GX_CA_TEXA, GX_CA_A0, GX_CA_RASA, GX_CA_A1, GX_CA_KONST, GX_CA_ZERO };
    return v == PLOD ? GX_CA_KONST : v == TMP ? GX_CA_A2 : v < 8 ? t[v] : GX_CA_ZERO;
}

static int op_tex(const Op *o) { return is_tex(o->a) | is_tex(o->b) | is_tex(o->c) | is_tex(o->d); }

/* Close to the eye a second, finer texture shows up: mix of the two, by a third texture whose smaller versions hold the share */
static int detail_stages(Stage *s)
{
    s[0] = (Stage){ { GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_TEXC }, { GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_TEXA }, .tex = 1 };
    s[1] = (Stage){ { GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_CPREV }, { GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_TEXA }, .tex = 3, .atmp = 1 };
    s[2] = (Stage){ { GX_CC_CPREV, GX_CC_TEXC, GX_CC_A2, GX_CC_ZERO }, { GX_CA_APREV, GX_CA_TEXA, GX_CA_A2, GX_CA_ZERO }, .tex = 2 };
    return 3;
}

static void compile(Program *p)
{
    Ops c = { .n = 0 }, a = { .n = 0 };
    int ci = 0, ai = 0, n = 0, detail = 0;
    u32 h = p->h, l = p->l, fl = p->flags, kind = fl / FL_KIND;
    static const u8 na[16] = { CMB, T0, T1, PRIM, SHD, ENV, ONE, ZERO, ZERO, ZERO, ZERO, ZERO, ZERO, ZERO, ZERO, ZERO };
    static const u8 nb[16] = { CMB, T0, T1, PRIM, SHD, ENV, ZERO, K4, ZERO, ZERO, ZERO, ZERO, ZERO, ZERO, ZERO, ZERO };
    static const u8 nc[32] = { CMB, T0, T1, PRIM, SHD, ENV, ZERO, CMB_A, T0_A, T1_A, PRIM_A, SHD_A, ENV_A, LOD, PLOD, K5,
                               ZERO, ZERO, ZERO, ZERO, ZERO, ZERO, ZERO, ZERO, ZERO, ZERO, ZERO, ZERO, ZERO, ZERO, ZERO, ZERO };
    static const u8 nac[8] = { LOD, T0, T1, PRIM, SHD, ENV, PLOD, ZERO };
    int cv = CMB, av = CMB;
    p->uses = 0;
    if (kind == COMB_COPY) cv = av = T0;
    else if (kind == COMB_SHADE) cv = av = SHD;
    else {
        u8 f[2][8] = {
            { na[h >> 20 & 15], nb[l >> 28], nc[h >> 15 & 31], na[l >> 15 & 7], na[h >> 12 & 7], na[l >> 12 & 7], nac[h >> 9 & 7], na[l >> 9 & 7] },
            { na[h >> 5 & 15], nb[l >> 24 & 15], nc[h & 31], na[l >> 6 & 7], na[l >> 21 & 7], na[l >> 3 & 7], nac[l >> 18 & 7], na[l & 7] } };
        if ((h >> 20 & 15) == 7 || (h >> 5 & 15) == 7) gfx_log_once(9, "gfx: noise in combiner %06X %08X", h, l);
        int first = fl & FL_TWO ? 0 : 1;
        if (first && (f[1][0] == CMB || f[1][1] == CMB || f[1][2] == CMB || f[1][3] == CMB)) memcpy(f[1], f[0], 8);
        for (int k = first; k < 2; k++) {
            u8 *v = f[k];
            int c2, a2;
            for (int i = 0; i < 8; i++) {
                int was_alpha = v[i] == CMB_A;
                if (was_alpha) v[i] = av == CMB ? CMB_A : av < 6 ? av + 8 : av;
                else if (v[i] == CMB) v[i] = i < 4 ? cv : av;
                if (v[i] == LOD) p->uses |= USE_LEVELS;
                v[i] = value(v[i], fl, i >= 4);
            }
            c2 = cycle(&c, v[0], v[1], v[2], v[3]);
            a2 = cycle(&a, v[4], v[5], v[6], v[7]);
            cv = c2; av = a2;
            if (fl & FL_DETAIL && v[2] == LOD) { detail = 1; cv = av = CMB; }
        }
    }
    if (detail) {
        n = detail_stages(p->s);
        p->uses |= USE_T0 | USE_T1 | USE_DETAIL;
    }
    if (cv != CMB || (!c.n && !detail)) add(&c, ZERO, ZERO, ZERO, cv == CMB ? ZERO : cv);
    if (av != CMB || (!a.n && !detail)) add(&a, ZERO, ZERO, ZERO, av == CMB ? ONE : av);
    if (fl & FL_TINT) {
        int tmp = 0;
        for (int i = 0; i < c.n; i++) tmp |= c.op[i].to_tmp;
        if (tmp) gfx_log_once(10, "gfx: no fog tint for combiner %06X %08X", h, l);
        else add(&c, ZERO, CMB, KON, TMP);
    }
    /* put colour and alpha steps into stages; both share one texture */
    while ((ci < c.n || ai < a.n) && n < MAX_STAGES) {
        Stage *s = &p->s[n++];
        const Op *co = ci < c.n ? &c.op[ci] : 0, *ao = ai < a.n ? &a.op[ai] : 0;
        int ct = co ? op_tex(co) : 0, at = ao ? op_tex(ao) : 0;
        if (ct == 3 || at == 3) gfx_log_once(11, "gfx: two textures in one step %06X %08X", h, l);
        if (ct && at && ct != at) ao = 0, at = 0;
        *s = (Stage){ { GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_CPREV }, { GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_APREV }, .cnoclamp = 1, .anoclamp = 1 };
        s->tex = ct | at;
        p->uses |= s->tex & 3;
        if (co) {
            const u8 v[4] = { co->a, co->b, co->c, co->d };
            for (int i = 0; i < 4; i++) {
                s->col[i] = tev_c(v[i]);
                if (v[i] >= PLOD && v[i] <= K4) s->kc = v[i] == PLOD ? GX_TEV_KCSEL_K0_R : v[i] == K5 ? GX_TEV_KCSEL_K0_G : GX_TEV_KCSEL_K0_B;
                if (v[i] == KON) s->kc = GX_TEV_KCSEL_K0_A;
            }
            s->csub = co->sub; s->cnoclamp = co->noclamp; s->ctmp = co->to_tmp;
            ci++;
        }
        if (ao) {
            const u8 v[4] = { ao->a, ao->b, ao->c, ao->d };
            for (int i = 0; i < 4; i++) {
                s->alp[i] = tev_a(v[i]);
                if (v[i] == ONE) s->ka = GX_TEV_KASEL_1;
                if (v[i] == PLOD) s->ka = GX_TEV_KASEL_K0_R;
                if (v[i] == TMP) gfx_log_once(12, "gfx: alpha of combiner %06X %08X is not exact", h, l);
            }
            s->asub = ao->sub; s->anoclamp = ao->noclamp;
            ai++;
        }
    }
    p->count = n;
    p->valid = 1;
    gfx_stats.shaders++;
}

/* --- use --- */
static Colours sent;                     /* what the chip has; fill: the four small numbers */
static u8 sent_valid;
void comb_reset(void) { now = 0; sent_valid = 0; }

static const Program *find(int kind)
{
    u32 cyc = g.om_h >> 20 & 3, fl = kind * FL_KIND;
    const Colours *k = &g.col;
    if (kind == COMB_GAME) {
        if (!(k->env >> 8)) fl |= FL_ENV0;
        if (!(k->prim >> 8)) fl |= FL_PRIM0;
        if ((k->env & 255) == 255) fl |= FL_ENV_A1;
        if ((k->prim & 255) == 255) fl |= FL_PRIM_A1;
        if (k->k5 == 255) fl |= FL_K5_1;
        /* first blender cycle: in * fog alpha + fog * (1 - fog alpha) */
        if ((g.om_h >> 17 & 3) == 2) fl |= FL_DETAIL;
        if (cyc == 1) { fl |= FL_TWO; if ((g.om_l & 0xCCCC0000) == 0x04C00000 && (k->fog & 255) != 255) fl |= FL_TINT; }
    }
    u32 h = kind == COMB_GAME ? g.cc_h : 0, l = kind == COMB_GAME ? g.cc_l : 0;
    u32 i = (h ^ h >> 9 ^ l ^ l >> 7 ^ l >> 17 ^ fl * 5) % PROGRAMS;
    Program *p = &cache[i];
    if (!p->valid || p->h != h || p->l != l || p->flags != fl) {
        if (p == now) now = 0;
        p->h = h; p->l = l; p->flags = fl;
        compile(p);
    }
    return p;
}

int comb_apply(int kind)
{
    const Program *p = find(kind);
    if (p == now) return p->uses;
    now = p;
    gfx_stats.state++;
    gfx_stats.stages += p->count;
    GX_SetNumTevStages(p->count);
    GX_SetNumTexGens(p->uses & USE_DETAIL ? 3 : p->uses & USE_T1 ? 2 : p->uses & USE_T0 ? 1 : 0);
    for (int i = 0; i < p->count; i++) {
        const Stage *s = &p->s[i];
        if (s->tex) GX_SetTevOrder(i, GX_TEXCOORD0 + s->tex - 1, GX_TEXMAP0 + s->tex - 1, GX_COLOR0A0);
        else GX_SetTevOrder(i, GX_TEXCOORDNULL, GX_TEXMAP_NULL, GX_COLOR0A0);
        GX_SetTevColorIn(i, s->col[0], s->col[1], s->col[2], s->col[3]);
        GX_SetTevAlphaIn(i, s->alp[0], s->alp[1], s->alp[2], s->alp[3]);
        GX_SetTevColorOp(i, s->csub ? GX_TEV_SUB : GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, !s->cnoclamp, s->ctmp ? GX_TEVREG2 : GX_TEVPREV);
        GX_SetTevAlphaOp(i, s->asub ? GX_TEV_SUB : GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, !s->anoclamp, s->atmp ? GX_TEVREG2 : GX_TEVPREV);
        GX_SetTevKColorSel(i, s->kc);
        GX_SetTevKAlphaSel(i, s->ka);
    }
    return p->uses;
}

static inline GXColor rgba(u32 v) { return (GXColor){ v >> 24, v >> 16, v >> 8, v }; }

void comb_colours(void)
{
    const Colours *k = &g.col;
    u32 a = 255 - (k->fog & 255), n = (u32)k->prim_lod << 24 | k->k5 << 16 | k->k4 << 8 | (k->fog & 255);
    if (!sent_valid || sent.prim != k->prim) GX_SetTevColor(GX_TEVREG0, rgba(k->prim));
    if (!sent_valid || sent.env != k->env) GX_SetTevColor(GX_TEVREG1, rgba(k->env));
    if (sent_valid && sent.fog == k->fog && sent.fill == n) { sent = *k; sent.fill = n; return; }
    sent = *k; sent.fill = n; sent_valid = 1;
    GX_SetTevColor(GX_TEVREG2, (GXColor){ (k->fog >> 24) * a / 255, (k->fog >> 16 & 255) * a / 255, (k->fog >> 8 & 255) * a / 255, 0 });
    GX_SetTevKColor(GX_KCOLOR0, (GXColor){ k->prim_lod, k->k5, k->k4, k->fog & 255 });
}
