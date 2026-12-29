/* Matrices, vertices, lighting and triangles. The CPU transforms vertices to clip space, because the game's microcodes light
 * them in their own way (point lights, colour and normal in one vertex) and mix vertices of several matrices in one triangle.
 * The chip gets clip x, y and w and does clipping, culling and the perspective division. */
#include "gfx_int.h"
#include <math.h>

typedef f64 __attribute__((may_alias)) Pair;                        /* to copy 8 bytes */
typedef f32 Mat[4][4] __attribute__((aligned(8)));                  /* row vectors: v * M */
#define STACK 18
#define LIGHTS 16

Vert vtx_slot[64];
u32 vtx_normals;
s16 vtx_fog_mul, vtx_fog_add;

static Mat model[STACK], proj;
static int depth;
static u8 mvp_old, lights_new;          /* the matrix changed; the lights changed */
static f32 w_near, inv_w;
/* Only the vertices of triangles that can be seen are lit: a new vertex waits until such a triangle uses it, or until something
 * changes that the colours depend on. A change of matrix does not count, because each vertex knows its own: the last sets of
 * matrices are kept, with what the lights need from them. */
#define SETS 16
typedef struct {
    Mat model, mvp;
    f32 eye[16] __attribute__((aligned(8)));
    f32 one[3], look[2][3], n[LIGHTS][3];   /* the lights' directions as the model sees them */
    u8 eye_ok, n_ok;
} Set;
static Set set[SETS];
static u32 set_now;
static u64 unlit;                       /* a bit for each vertex */
/* the vertices of one load command that are still there. The addresses are the ones place 0 would have */
#define GROUPS 16
static struct { u32 part[2]; const u32 *from; const s16 *normal; u32 set; } group[GROUPS];
static u32 groups;
static u8 uc_bg, uc_bs;                 /* microcode variants: F3DEXBG, F3DEXBS */

/* two look-at vectors, then the lights, 0x30 bytes each */
static u8 raw_light[2 + LIGHTS][0x30] __attribute__((aligned(8)));
static int light_count;
static Light light[LIGHTS];
static f32 ambient[3];
static f32 eye_mul[3], eye_add[3];      /* from clip coordinates back to the eye's */
static u32 eye_word[12];

void vtx_reset(void)
{
    memset(vtx_slot, 0, sizeof vtx_slot);
    memset(raw_light, 0, sizeof raw_light);
    memset(eye_word, 0, sizeof eye_word);
    memset(model, 0, sizeof model);
    memset(proj, 0, sizeof proj);
    for (int i = 0; i < 4; i++) proj[i][i] = model[0][i][i] = 1;
    depth = 0; light_count = 0;
    unlit = 0; set_now = 0; groups = 0;
    memset(set, 0, sizeof set);
    vtx_normals = 0; vtx_fog_mul = vtx_fog_add = 0;
    mvp_old = lights_new = 1;
}

/* The microcode's data starts with its name: "F3DEX", then "BG" and "BS" for the variants, ".NoN" for no near clipping */
void vtx_set_microcode(u32 data_phys)
{
    const char *s;
    if (!ram_ok(data_phys, 0x180)) return;
    s = (const char *)N64_PTR(data_phys | 0x80000000) + 0x138;
    for (int i = 0; i < 32 && memcmp(s, "F3DEX", 5); i++) s++;
    vtx_settle();
    if (memcmp(s, "F3DEX", 5)) { gfx_log_once(3, "gfx: unknown microcode at %08X", data_phys, 0); return; }
    s += 5;
    uc_bg = s[0] == 'B' && s[1] == 'G'; if (uc_bg) s += 2;
    uc_bs = s[0] == 'B' && s[1] == 'S'; if (uc_bs) s += 2;
    g.no_near = s[0] == '.';
    g.dirty |= D_PROJ;
    mvp_old = 1;
}

/* The game multiplies its projection with the camera, so depth is not a plain element of the matrix: find a and b with
 * clip z = a * clip w + b from the third and fourth columns. */
static void projection_changed(void)
{
    f32 ww = 0, zw = 0, a = 0;
    for (int i = 0; i < 3; i++) { ww += proj[i][3] * proj[i][3]; zw += proj[i][2] * proj[i][3]; }
    g.ortho = ww < 1e-12f;
    if (!g.ortho) a = zw / ww;
    g.depth_a = a;
    g.depth_b = proj[3][2] - a * proj[3][3];
    g.dirty |= D_PROJ;
}

void vtx_matrix(u32 w0, u32 phys)
{
    Mat m;
    u32 how = (w0 & 0xFF) ^ 1;          /* 1 push, 2 load, 4 projection */
    if (!ram_ok(phys, 64) || phys & 7) { gfx_log_once(0xDA00, "gfx: bad matrix %08X at %08X", w0, phys); return; }
    if (how & 4) {
        vtx_settle();
        if (how & 2) v_mat_read(proj[0], N64_PTR(phys | 0x80000000));
        else { v_mat_read(m[0], N64_PTR(phys | 0x80000000)); v_mat_mul(proj[0], m[0], proj[0]); }
        projection_changed();
    } else {
        if (how & 1) {
            if (depth < STACK - 1) { memcpy(model[depth + 1], model[depth], sizeof(Mat)); depth++; }
            else gfx_log_once(0xDA01, "gfx: matrix stack full", 0, 0);
        }
        if (how & 2) v_mat_read(model[depth][0], N64_PTR(phys | 0x80000000));
        else { v_mat_read(m[0], N64_PTR(phys | 0x80000000)); v_mat_mul(model[depth][0], m[0], model[depth][0]); }
    }
    mvp_old = 1;
}

void vtx_pop(u32 count)
{
    depth = count > (u32)depth ? 0 : depth - (int)count;
    mvp_old = 1;
}

static void lights_old(void)
{
    lights_new = 1;
    for (int i = 0; i < SETS; i++) set[i].n_ok = 0;
}

void vtx_lights_changed(void) { vtx_settle(); lights_old(); }

void vtx_light_count(u32 bytes)
{
    vtx_settle();
    light_count = bytes / 0x30;
    if (light_count > LIGHTS - 1) light_count = LIGHTS - 1;
    lights_old();
}

void vtx_light_load(u32 offset, u32 phys, u32 bytes)
{
    if (offset + bytes > sizeof raw_light) { gfx_log_once(0xDC0A, "gfx: light out of range %X", offset, 0); return; }
    vtx_settle();
    memcpy((u8 *)raw_light + offset, N64_PTR(phys | 0x80000000), bytes);
    lights_old();
}

/* twelve words: whole parts, fractions, offsets, each x y | z w twice (the microcode does two vertices at a time) */
void vtx_eye_word(u32 offset, u32 value)
{
    if (offset >= 48) return;
    if (eye_word[offset >> 2] == value) return;
    vtx_settle();
    eye_word[offset >> 2] = value;
    union { u32 w[12]; s16 s[24]; u16 u[24]; } e;
    memcpy(e.w, eye_word, sizeof e.w);
    for (int i = 0; i < 3; i++) { eye_mul[i] = e.s[i] + e.u[8 + i] * (1 / 65536.0f); eye_add[i] = e.s[16 + i]; }
    for (int i = 0; i < SETS; i++) set[i].eye_ok = 0;
}

/* 1 / square root to about 20 bits */
static inline f32 rsqrt(f32 x)
{
    f64 y;
    __asm__("frsqrte %0,%1" : "=f"(y) : "f"(x));
    f32 r = (f32)y;
    r = r * (1.5f - 0.5f * x * r * r);
    return r * (1.5f - 0.5f * x * r * r);
}

static void turn_vector(f32 out[3], const s8 *d, const Mat m)
{
    f32 x = d[0], y = d[1], z = d[2], n;
    out[0] = m[0][0] * x + m[0][1] * y + m[0][2] * z;
    out[1] = m[1][0] * x + m[1][1] * y + m[1][2] * z;
    out[2] = m[2][0] * x + m[2][1] * y + m[2][2] * z;
    n = out[0] * out[0] + out[1] * out[1] + out[2] * out[2];
    if (n < 400) {                      /* very small matrices: the microcode has only whole numbers here, so light fades out */
        n = (f32)((s32)(out[0] * out[0]) + (s32)(out[1] * out[1]) + (s32)(out[2] * out[2]));
        if (n < 1) n = 1;
    }
    n = (127.0f / 16384.0f) * rsqrt(n);
    out[0] *= n; out[1] *= n; out[2] *= n;
}

static u32 points_on, point_on[LIGHTS];                   /* numbers of the point lights that do something */

static void lights_read(void)
{
    const u8 *a = raw_light[2 + light_count];
    ambient[0] = a[0]; ambient[1] = a[1]; ambient[2] = a[2];
    points_on = 0;
    for (int i = 0; i < light_count; i++) {
        const u8 *r = raw_light[2 + i];
        Light *l = &light[i];
        l->r = r[0]; l->g = r[1]; l->b = r[2];
        l->power = r[12] * 2048.0f;
        const s16 *p = (const s16 *)(r + 0x20);
        l->x = p[0]; l->y = p[1]; l->z = p[2];
        if (i < light_count - 1 && r[12]) point_on[points_on++] = i;
    }
    lights_new = 0;
}

static void set_lights(Set *t)
{
    if (!uc_bg && g.geo & GEO_LIGHT_DIR)
        for (u32 i = 0; i < points_on; i++) turn_vector(t->n[i], (const s8 *)raw_light[2 + point_on[i]] + 8, t->model);
    if (light_count && !uc_bg) turn_vector(t->one, (const s8 *)raw_light[1 + light_count] + 8, t->model);
    if (g.geo & GEO_TEXGEN) for (u32 i = 0; i < 2; i++) turn_vector(t->look[i], (const s8 *)raw_light[i] + 8, t->model);
    t->n_ok = 1;
}

static void light_set(u64 need);

/* a new set of matrices */
static void mvp_update(void)
{
    f32 a = 1 + g.depth_a, (*mvp)[4];
    Set *t;
    set_now = (set_now + 1) % SETS;
    t = &set[set_now];
    if (unlit)                          /* vertices that still need the old one */
        for (u32 i = 0; i < groups; i++) {
            u64 need = ((u64)group[i].part[1] << 32 | group[i].part[0]) & unlit;
            if (group[i].set == set_now && need) light_set(need);
        }
    t->eye_ok = t->n_ok = 0;
    for (int i = 0; i < 16; i += 2) *(Pair *)&t->model[0][i] = *(const Pair *)&model[depth][0][i];
    mvp = t->mvp;
    v_mat_mul(mvp[0], model[depth][0], proj[0]);
    w_near = g.ortho ? -1e30f : a > 1e-6f ? -g.depth_b / a : 0;
    if (g.no_near) w_near *= 0.125f;
    if (!g.ortho && w_near < 1e-3f) w_near = 1e-3f;
    inv_w = 1;
    if (g.ortho) { f32 w = mvp[3][3]; inv_w = w > 1e-6f || w < -1e-6f ? 1 / w : 1; }
    mvp_old = 0;
}

/* eye = (clip + add) * mul with clip z = a * w + b, as one matrix */
static void set_eye(Set *t)
{
    f32 *m = t->eye, (*mvp)[4] = t->mvp;
    for (int i = 0; i < 4; i++) {
        m[i * 2] = mvp[i][0] * eye_mul[0];
        m[i * 2 + 1] = mvp[i][1] * eye_mul[1];
        m[8 + i * 2] = (g.ortho ? mvp[i][2] : g.depth_a * mvp[i][3]) * eye_mul[2];
    }
    m[6] += eye_add[0] * eye_mul[0]; m[7] += eye_add[1] * eye_mul[1];
    m[14] += ((g.ortho ? 0 : g.depth_b) + eye_add[2]) * eye_mul[2];
    for (int i = 0; i < 4; i++) m[9 + i * 2] = m[8 + i * 2];
    t->eye_ok = 1;
}

static inline u32 clamp255(f32 v)
{
    s32 i = (s32)v;
    return i < 0 ? 0 : i > 255 ? 255 : (u32)i;
}

static LightWork work;

#ifdef PORT_STRICT
static void compare(const char *what, const Vert *a, const Vert *b, u32 n)
{
    for (u32 i = 0; i < n; i++) {
        f32 e = 1e-3f + 1e-4f * fabsf(b[i].w) + 1e-6f * (fabsf(b[i].x) + fabsf(b[i].y)), dx = a[i].x - b[i].x, dy = a[i].y - b[i].y, dw = a[i].w - b[i].w;
        int bad = dx > e || dx < -e || dy > e || dy < -e || dw > e || dw < -e || a[i].z != -a[i].w || a[i].st != b[i].st;
        for (int k = 0; k < 32; k += 8) { int d = (int)(a[i].rgba >> k & 255) - (int)(b[i].rgba >> k & 255); if (d > 2 || d < -2) bad = 1; }
        if (bad) {
            plat_log("gfx: %s differs at %u: %f %f %f %08X %08X, %f %f %f %08X %08X\n", what, i, a[i].x, a[i].y, a[i].w, a[i].rgba, a[i].st, b[i].x, b[i].y, b[i].w, b[i].rgba, b[i].st);
            break;
        }
    }
}
#endif

/* the strict build does the light a second time with the plain loops */
#ifdef PORT_STRICT
static LightWork work2;
#define STRICT(x) x
static void compare_light(const Vert *a, const void *from, const Vert *raw, u32 n, const f32 *numbers)
{
    static Vert b[68];
    memcpy(b, raw, n * sizeof *b);
    c_colour(b, &work2, from, n, numbers);
    for (u32 i = 0; i < n; i++)
        for (int k = 0; k < 32; k += 8) {
            int d = (int)(a[i].rgba >> k & 255) - (int)(b[i].rgba >> k & 255);
            if (d > 2 || d < -2) { plat_log("gfx: light differs at %u: %08X %08X\n", i, a[i].rgba, b[i].rgba); return; }
        }
}
#else
#define STRICT(x)
#endif

static void fog(Vert *o)
{
    f32 w = o->w, z = g.ortho ? o->z : w > w_near ? g.depth_a + g.depth_b / w : -1;
    o->rgba = (o->rgba & ~0xFFu) | clamp255(z * vtx_fog_mul + vtx_fog_add);
}

static void texgen(const Set *t, const u8 *slot, u32 at, u32 n)
{
    for (u32 i = at; i < at + n; i++) {
        f32 nx = work.a[3][i], ny = work.a[4][i], nz = work.a[5][i];
        f32 u = 0.5f * (nx * t->look[0][0] + ny * t->look[0][1] + nz * t->look[0][2]);
        f32 v = 0.5f * (nx * t->look[1][0] + ny * t->look[1][1] + nz * t->look[1][2]);
        Vert *o = &vtx_slot[slot[i]];
        if (g.geo & GEO_TEXGEN_LINEAR) { u = u * (0.538f + 1.849f * u * u); v = v * (0.538f + 1.849f * v * v); }
        o->s = (s16)((u + 0.5f) * 0.5f * g.tex_s);
        o->t = (s16)((v + 0.5f) * 0.5f * g.tex_t);
    }
}

/* only the ambient part takes the vertex colour: v_colour multiplies arrays 6-8 and adds 9-11 */
static void split_before(LightWork *k, u32 n)
{
    for (u32 i = 6; i < 9; i++) { memcpy(k->a[i + 3], k->a[i], n * 4); memset(k->a[i], 0, n * 4); }
}
static void split_after(LightWork *k, u32 n)
{
    for (u32 j = 6; j < 9; j++) for (u32 i = 0; i < n; i++) { f32 t = k->a[j][i]; k->a[j][i] = k->a[j + 3][i]; k->a[j + 3][i] = t; }
}

/* Lights the vertices of these places. The ones of a matrix go together, starting at an even place; the point lights, whose
 * positions belong to no matrix, are done for all at once. */
static void light_set(u64 need)
{
    static const f32 numbers[2] = { 255, 1 / 255.0f };
    static const Light none;
    static struct { Pair p[2]; } from[68] __attribute__((aligned(32)));      /* copies of the N64 vertices and normals */
    static s16 normal[68] __attribute__((aligned(8)));
    static u8 slot[68], extra_used = 1;                                      /* extra_used: arrays 9-11 are not zero */
    static Vert out[68];
    STRICT(static Vert raw[68];)
    int split = uc_bs && (uc_bg || !(g.geo & GEO_LIGHT_DIR)), directions = !uc_bg && (g.geo & GEO_LIGHT_DIR);
    u32 left[2] = { (u32)need, (u32)(need >> 32) }, at = 0;
    unlit &= ~need;
    if (lights_new) lights_read();
    for (u32 c = 0; c < groups && at <= 34; c++) {
        u32 start = at, n;
        const s8 *normals = group[c].normal ? (const s8 *)&normal[at] : 0;
        Set *t = &set[group[c].set];
        LightWork *k = (LightWork *)&work.a[0][start];
        STRICT(LightWork *k2 = (LightWork *)&work2.a[0][start];)
        for (u32 h = 0; h < 2; h++) {
            u32 b = group[c].part[h] & left[h], done = 0;
            for (; b && at - start < 32; ) {
                u32 bit = 31 - __builtin_clz(b & -b), s = bit + h * 32;
                const Pair *p = (const Pair *)(group[c].from + s * 4);
                b &= b - 1; done |= 1u << bit;
                slot[at] = s;
                from[at].p[0] = p[0]; from[at].p[1] = p[1];
                out[at].rgba = ((const u32 *)p)[3];
                if (normals) normal[at] = group[c].normal[s];
                at++;
            }
            left[h] &= ~done;
        }
        if (at == start) continue;
        n = at - start;
        gfx_stats.lit += n;
        if (n & 1) {                    /* fill the pair with the same vertex */
            from[at] = from[at - 1]; slot[at] = slot[at - 1]; normal[at] = normal[at - 1]; out[at].rgba = out[at - 1].rgba;
            at++; n++;
        }
        if (!t->eye_ok) set_eye(t);
        if (!t->n_ok) set_lights(t);
        v_eye(k, &from[start], t->eye, n, normals);
        if (g.geo & GEO_TEXGEN) texgen(t, slot, start, n);
        const Light *one = &none;
        if (!uc_bg && light_count > 0) { Light *l = &light[light_count - 1]; for (u32 i = 0; i < 3; i++) l->n[i] = t->one[i]; one = l; }
        v_base(k, ambient, one, n / 2);
        STRICT(c_eye(k2, &from[start], t->eye, n, normals); c_base(k2, ambient, one, n / 2);)
        if (directions && points_on) {
            for (u32 i = 0; i < points_on; i++) {
                f32 *l = light[point_on[i]].n;
                const f32 *r = t->n[i];
                l[0] = r[0]; l[1] = r[1]; l[2] = r[2];
            }
            v_lights_dir(k, light, point_on, points_on, n / 2, 1);
            STRICT(c_lights_dir(k2, light, point_on, points_on, n / 2, 1);)
        }
    }
    if (split) { split_before(&work, at); STRICT(split_before(&work2, at);) extra_used = 1; }
    else if (extra_used) { memset(work.a[9], 0, sizeof work.a[0] * 3); STRICT(memset(work2.a[9], 0, sizeof work.a[0] * 3);) extra_used = 0; }
    if (!directions) {
        u32 i = 0;
        for (; i + 1 < points_on; i += 2) v_light2(&work, &light[point_on[i]], &light[point_on[i + 1]], at / 2, 1);
        if (i < points_on) v_light(&work, &light[point_on[i]], at / 2, 1);
        STRICT(for (i = 0; i < points_on; i++) c_light(&work2, &light[point_on[i]], at / 2, 1);)
    }
    if (split) { split_after(&work, at); STRICT(split_after(&work2, at);) }
    STRICT(memcpy(raw, out, at * sizeof *raw);)
    v_colour(out, &work, from, at, numbers);
    STRICT(compare_light(out, from, raw, at, numbers);)
    for (u32 i = 0; i < at; i++) vtx_slot[slot[i]].rgba = out[i].rgba;
    if (g.geo & GEO_FOG) for (u32 i = 0; i < at; i++) fog(&vtx_slot[slot[i]]);
    if (left[0] | left[1]) light_set((u64)left[1] << 32 | left[0]);
}

void vtx_settle(void) { if (unlit) light_set(unlit); }

/* new vertices take these places: what is left of the older groups */
static void groups_overwrite(u64 places)
{
    u32 a = ~(u32)places, b = ~(u32)(places >> 32), k = 0;
    for (u32 i = 0; i < groups; i++) {
        u32 x = group[i].part[0] & a & (u32)unlit, y = group[i].part[1] & b & (u32)(unlit >> 32);
        if (!(x | y)) continue;
        if (k != i) group[k] = group[i];
        group[k].part[0] = x; group[k++].part[1] = y;
    }
    groups = k;
}

void vtx_load(u32 phys, u32 first, u32 count)
{
    const u8 *p = N64_PTR(phys | 0x80000000);
    Vert *o = &vtx_slot[first];
    const u32 ss = g.tex_s, ts = g.tex_t;
    u64 places = ((count >= 64 ? 0 : 1ull << count) - 1) << first;
    if (!count) return;
    unlit &= ~places;
    groups_overwrite(places);
    if (mvp_old) mvp_update();
    gfx_stats.verts += count;
    v_transform(o, p, set[set_now].mvp[0], count, w_near);
    STRICT({ static Vert c[64]; c_transform(c, p, set[set_now].mvp[0], count, w_near); compare("vertex", o, c, count); })
    if ((ss & ts) != 0xFFFF)
        for (u32 i = 0; i < count; i++) { o[i].s = (s16)(o[i].s * (s32)ss >> 16); o[i].t = (s16)(o[i].t * (s32)ts >> 16); }
    if (g.geo & GEO_LIGHT) {
        if (groups == GROUPS) { vtx_settle(); groups = 0; }
        group[groups].part[0] = (u32)places; group[groups].part[1] = (u32)(places >> 32);
        group[groups].from = (const u32 *)p - first * 4;
        group[groups].normal = uc_bg || !vtx_normals ? 0 : (const s16 *)N64_PTR(vtx_normals | 0x80000000);
        group[groups++].set = set_now;
        if (!g.ortho) { unlit |= places; return; }
        light_set(places);
    }
    if (g.ortho) {                      /* w is the same for all: the chip gets finished x, y and depth */
        f32 (*mvp)[4] = set[set_now].mvp;
        const s16 *v = (const s16 *)p;
        for (u32 i = 0; i < count; i++, v += 8) {
            o[i].x *= inv_w; o[i].y *= inv_w; o[i].w = 1; o[i].clip = 0;
            o[i].z = (v[0] * mvp[0][2] + v[1] * mvp[1][2] + v[2] * mvp[2][2] + mvp[3][2]) * inv_w;
        }
    }
    if (g.geo & GEO_FOG) for (u32 i = 0; i < count; i++) fog(&o[i]);
}

void vtx_modify(u32 w0, u32 w1)
{
    Vert *v = &vtx_slot[w0 >> 1 & 63];
    vtx_settle();
    switch (w0 >> 16 & 0xFF) {
    case 0x10: v->rgba = w1; break;
    case 0x14: v->st = w1; break;
    default: gfx_log_once(0x0200 | (w0 >> 16 & 0xFF), "gfx: modify vertex %08X %08X", w0, w1);
    }
}

/* --- triangles --- */

#define RUN_MAX 256                     /* triangles sent with one GX_Begin */

static inline void send_vertex(const Vert *v)
{
    /* 20 bytes: x y | z colour | texture position. Moves of 64 bits keep every bit pattern */
    typedef f64 __attribute__((may_alias)) f64a;
    volatile f64a *pipe = (volatile f64a *)wgPipe;
    *pipe = ((const f64a *)v)[0];
    *pipe = ((const f64a *)v)[1];
    wgPipe->U32 = v->st;
    VERTEX_SENT();
}

static void send_run(const u8 *idx, u32 tris)
{
    state_triangles();
    gfx_stats.begins++; gfx_stats.tris_sent += tris;
    draw_begin(GX_TRIANGLES, tris * 3);
    for (u32 i = 0; i < tris; i++, idx += 3) {
        const Vert *a = &vtx_slot[idx[0]], *b = &vtx_slot[idx[1]], *c = &vtx_slot[idx[2]];
        send_vertex(a);
        if (__builtin_expect(!(g.geo & GEO_SMOOTH), 0)) {     /* flat: the colour of the first vertex */
            Vert t = *b, u = *c;
            t.rgba = u.rgba = a->rgba;
            send_vertex(&t); send_vertex(&u);
            continue;
        }
        send_vertex(b); send_vertex(c);
    }
    draw_end();
}

/* Which way round a triangle is, also when a part of it is behind the eye: more than 0 for the front */
static inline f32 facing(const Vert *a, const Vert *b, const Vert *c)
{
    return a->x * (b->y * c->w - c->y * b->w) + a->y * (c->x * b->w - b->x * c->w) + a->w * (b->x * c->y - c->x * b->y);
}

/* Unused triangles of a four-triangle command repeat a vertex. Triangles outside of one side of the view are left out, and those
 * that turn away the side that is drawn: that also saves the light for their vertices */
#define TRI(A, B, C) do { u32 a_ = (A), b_ = (B), c_ = (C); \
    if (a_ != b_ && b_ != c_ && a_ != c_) { total++; \
        const Vert *p_ = &vtx_slot[a_], *q_ = &vtx_slot[b_], *r_ = &vtx_slot[c_]; \
        if (!(p_->clip & q_->clip & r_->clip) && !(cull && facing(p_, q_, r_) * side <= 0)) { o[0] = a_; o[1] = b_; o[2] = c_; o += 3; } } } while (0)

u32 tri_run(const u32 *pc)
{
    static u8 idx[(RUN_MAX + 4) * 3];
    u8 *o = idx;
    u32 cmds = 0, total = 0;
    const int cull = (g.geo & (GEO_CULL_FRONT | GEO_CULL_BACK)) != 0;
    const f32 side = g.geo & GEO_CULL_BACK ? 1 : -1;
    for (;; pc += 2, cmds++) {
        u32 w0 = pc[0], w1 = pc[1], op = w0 >> 24;
        if (op == 5) TRI(w0 >> 17 & 63, w0 >> 9 & 63, w0 >> 1 & 63);
        else if (op == 6 || op == 7) {
            TRI(w0 >> 17 & 63, w0 >> 9 & 63, w0 >> 1 & 63);
            TRI(w1 >> 17 & 63, w1 >> 9 & 63, w1 >> 1 & 63);
        } else if (op >> 4 == 1) {
            TRI(w0 >> 23 & 31, w0 >> 18 & 31, (w0 >> 13 & 28) | w1 >> 30);
            TRI(w0 >> 10 & 31, w0 >> 5 & 31, w0 & 31);
            TRI(w1 >> 25 & 31, w1 >> 20 & 31, w1 >> 15 & 31);
            TRI(w1 >> 10 & 31, w1 >> 5 & 31, w1 & 31);
        } else break;
        if (o - idx >= RUN_MAX * 3) { cmds++; break; }
    }
    gfx_stats.cmds += cmds ? cmds - 1 : 0;
    gfx_stats.tris += total;
    if (unlit) {
        u32 used[2] = { 0, 0 };
        for (const u8 *k = idx; k < o; k++) used[*k >> 5] |= 1u << (*k & 31);
        u64 need = ((u64)used[1] << 32 | used[0]) & unlit;
        if (need) light_set(need);
    }
    if (o != idx) send_run(idx, (o - idx) / 3);
    return cmds;
}
