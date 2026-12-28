/* Matrices, vertices, lighting and triangles. The CPU transforms vertices to clip space, because the game's microcodes light
 * them in their own way (point lights, colour and normal in one vertex) and mix vertices of several matrices in one triangle.
 * The chip gets clip x, y and w and does clipping, culling and the perspective division. */
#include "gfx_int.h"

typedef f32 Mat[4][4] __attribute__((aligned(8)));                  /* row vectors: v * M */
#define STACK 18
#define LIGHTS 16

Vert vtx_slot[64];
u32 vtx_normals;
s16 vtx_fog_mul, vtx_fog_add;

static Mat model[STACK], proj, mvp;
static int depth;
static f32 view_mat[18] __attribute__((aligned(8))), eye_mat[16] __attribute__((aligned(8)));
static u8 mvp_old, lights_old, eye_old;
static f32 w_near, inv_w;
static u8 uc_bg, uc_bs;                 /* microcode variants: F3DEXBG, F3DEXBS */

/* two look-at vectors, then the lights, 0x30 bytes each */
static u8 raw_light[2 + LIGHTS][0x30] __attribute__((aligned(8)));
static int light_count;
static Light light[LIGHTS];
static f32 ambient[3], look[2][3];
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
    vtx_normals = 0; vtx_fog_mul = vtx_fog_add = 0;
    mvp_old = lights_old = 1;
}

/* The microcode's data starts with its name: "F3DEX", then "BG" and "BS" for the variants, ".NoN" for no near clipping */
void vtx_set_microcode(u32 data_phys)
{
    const char *s;
    if (!ram_ok(data_phys, 0x180)) return;
    s = (const char *)N64_PTR(data_phys | 0x80000000) + 0x138;
    for (int i = 0; i < 32 && memcmp(s, "F3DEX", 5); i++) s++;
    if (memcmp(s, "F3DEX", 5)) { gfx_log_once(3, "gfx: unknown microcode at %08X", data_phys, 0); return; }
    s += 5;
    uc_bg = s[0] == 'B' && s[1] == 'G'; if (uc_bg) s += 2;
    uc_bs = s[0] == 'B' && s[1] == 'S'; if (uc_bs) s += 2;
    g.no_near = s[0] == '.';
    g.dirty |= D_PROJ;
    mvp_old = lights_old = 1;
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
    mvp_old = lights_old = 1;
}

void vtx_pop(u32 count)
{
    depth = count > (u32)depth ? 0 : depth - (int)count;
    mvp_old = lights_old = 1;
}

void vtx_lights_changed(void) { lights_old = 1; }

void vtx_light_count(u32 bytes)
{
    light_count = bytes / 0x30;
    if (light_count > LIGHTS - 1) light_count = LIGHTS - 1;
    lights_old = 1;
}

void vtx_light_load(u32 offset, u32 phys, u32 bytes)
{
    if (offset + bytes > sizeof raw_light) { gfx_log_once(0xDC0A, "gfx: light out of range %X", offset, 0); return; }
    memcpy((u8 *)raw_light + offset, N64_PTR(phys | 0x80000000), bytes);
    lights_old = 1;
}

/* twelve words: whole parts, fractions, offsets, each x y | z w twice (the microcode does two vertices at a time) */
void vtx_eye_word(u32 offset, u32 value)
{
    if (offset >= 48) return;
    if (eye_word[offset >> 2] == value) return;
    eye_word[offset >> 2] = value;
    union { u32 w[12]; s16 s[24]; u16 u[24]; } e;
    memcpy(e.w, eye_word, sizeof e.w);
    for (int i = 0; i < 3; i++) { eye_mul[i] = e.s[i] + e.u[8 + i] * (1 / 65536.0f); eye_add[i] = e.s[16 + i]; }
    eye_old = 1;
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

static void turn_vector(f32 out[3], const s8 *d)
{
    f32 (*m)[4] = model[depth], x = d[0], y = d[1], z = d[2], n;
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

static void lights_update(void)
{
    const u8 *a = raw_light[2 + light_count];
    int directions = (g.geo & GEO_LIGHT_DIR) != 0;
    ambient[0] = a[0]; ambient[1] = a[1]; ambient[2] = a[2];
    for (int i = 0; i < light_count; i++) {
        const u8 *r = raw_light[2 + i];
        Light *l = &light[i];
        l->r = r[0]; l->g = r[1]; l->b = r[2];
        l->power = r[12] * 2048.0f;
        const s16 *p = (const s16 *)(r + 0x20);
        l->x = p[0]; l->y = p[1]; l->z = p[2];
        if (directions || i == light_count - 1) turn_vector(l->n, (const s8 *)r + 8);
    }
    if (g.geo & GEO_TEXGEN) { turn_vector(look[0], (const s8 *)raw_light[0] + 8); turn_vector(look[1], (const s8 *)raw_light[1] + 8); }
    lights_old = 0;
}

static void mvp_update(void)
{
    f32 a = 1 + g.depth_a;
    v_mat_mul(mvp[0], model[depth][0], proj[0]);
    w_near = g.ortho ? -1e30f : a > 1e-6f ? -g.depth_b / a : 0;
    if (g.no_near) w_near *= 0.125f;
    if (!g.ortho && w_near < 1e-3f) w_near = 1e-3f;
    inv_w = 1;
    if (g.ortho) { f32 w = mvp[3][3]; inv_w = w > 1e-6f || w < -1e-6f ? 1 / w : 1; }
    for (int i = 0; i < 4; i++) {
        view_mat[i * 2] = mvp[i][0]; view_mat[i * 2 + 1] = mvp[i][1];
        view_mat[8 + i * 2] = mvp[i][3]; view_mat[9 + i * 2] = -mvp[i][3];
    }
    view_mat[16] = w_near;
    mvp_old = 0; eye_old = 1;
}

/* eye = (clip + add) * mul with clip z = a * w + b, as one matrix */
static void eye_update(void)
{
    f32 *m = eye_mat;
    for (int i = 0; i < 4; i++) {
        m[i * 2] = mvp[i][0] * eye_mul[0];
        m[i * 2 + 1] = mvp[i][1] * eye_mul[1];
        m[8 + i * 2] = (g.ortho ? mvp[i][2] : g.depth_a * mvp[i][3]) * eye_mul[2];
    }
    m[6] += eye_add[0] * eye_mul[0]; m[7] += eye_add[1] * eye_mul[1];
    m[14] += ((g.ortho ? 0 : g.depth_b) + eye_add[2]) * eye_mul[2];
    for (int i = 0; i < 4; i++) m[9 + i * 2] = m[8 + i * 2];
    eye_old = 0;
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
        f32 e = 1e-3f + 1e-4f * (b[i].w < 0 ? -b[i].w : b[i].w), dx = a[i].x - b[i].x, dy = a[i].y - b[i].y, dw = a[i].w - b[i].w;
        int bad = dx > e || dx < -e || dy > e || dy < -e || dw > e || dw < -e || a[i].z != -a[i].w || a[i].st != b[i].st;
        for (int k = 0; k < 32; k += 8) { int d = (int)(a[i].rgba >> k & 255) - (int)(b[i].rgba >> k & 255); if (d > 2 || d < -2) bad = 1; }
        if (bad) {
            plat_log("gfx: %s differs at %u: %f %f %f %08X %08X, %f %f %f %08X %08X\n", what, i, a[i].x, a[i].y, a[i].w, a[i].rgba, a[i].st, b[i].x, b[i].y, b[i].w, b[i].rgba, b[i].st);
            break;
        }
    }
}
#endif

/* the sum of the lights for all vertices of a group, then the colour */
static void light_group(Vert *o, const u8 *p, u32 first, u32 count)
{
    static const f32 numbers[2] = { 255, 1 / 255.0f };
    static const Light none;
    const s8 *normals = uc_bg || !vtx_normals ? 0 : (const s8 *)N64_PTR(vtx_normals | 0x80000000) + first * 2;
    int points = light_count - 1, split = uc_bs && (uc_bg || !(g.geo & GEO_LIGHT_DIR));     /* only the ambient part takes the vertex colour */
    int directions = !uc_bg && (g.geo & GEO_LIGHT_DIR);
    u32 pairs = (count + 1) / 2;
    f32 *sum = work.a[6];
    if (eye_old) eye_update();
    v_eye(&work, p, eye_mat, count, normals);
    if (g.geo & GEO_TEXGEN) {
        for (u32 i = 0; i < count; i++) {
            f32 nx = work.a[3][i], ny = work.a[4][i], nz = work.a[5][i];
            f32 u = 0.5f * (nx * look[0][0] + ny * look[0][1] + nz * look[0][2]);
            f32 v = 0.5f * (nx * look[1][0] + ny * look[1][1] + nz * look[1][2]);
            if (g.geo & GEO_TEXGEN_LINEAR) { u = u * (0.538f + 1.849f * u * u); v = v * (0.538f + 1.849f * v * v); }
            o[i].s = (s16)((u + 0.5f) * 0.5f * g.tex_s);
            o[i].t = (s16)((v + 0.5f) * 0.5f * g.tex_t);
        }
    }
    v_base(&work, ambient, uc_bg || points < 0 ? &none : &light[points], pairs);
    static u8 extra_used = 1;           /* arrays 9-11 are not zero */
    if (split) {
        extra_used = 1;
        for (u32 i = 0; i < 3; i++) { memcpy(work.a[9 + i], work.a[6 + i], count * 4); memset(work.a[6 + i], 0, count * 4 + 4); }
    } else if (extra_used) { memset(work.a[9], 0, sizeof work.a[0] * 3); extra_used = 0; }
    for (int i = 0; i < points; i++) {
        const Light *l = &light[i];
        if (l->power == 0) continue;
        if (directions) v_light_dir(&work, l, pairs, 1); else v_light(&work, l, pairs, 1);
    }
    if (split)                          /* v_colour multiplies 6-8 and adds 9-11 */
        for (u32 k = 0; k < 3; k++) for (u32 i = 0; i < count; i++) { f32 t = sum[k * 68 + i]; sum[k * 68 + i] = work.a[9 + k][i]; work.a[9 + k][i] = t; }
    v_colour(o, &work, p, count, numbers);
    gfx_stats.lit += count;
}

void vtx_load(u32 phys, u32 first, u32 count)
{
    const u8 *p = N64_PTR(phys | 0x80000000);
    Vert *o = &vtx_slot[first];
    const u32 ss = g.tex_s, ts = g.tex_t;
    if (!count) return;
    if (mvp_old) mvp_update();
    gfx_stats.verts += count;
    v_transform(o, p, view_mat, count);
    if ((ss & ts) != 0xFFFF)
        for (u32 i = 0; i < count; i++) { o[i].s = (s16)(o[i].s * (s32)ss >> 16); o[i].t = (s16)(o[i].t * (s32)ts >> 16); }
    if (g.geo & GEO_LIGHT) {
        if (lights_old) lights_update();
        light_group(o, p, first, count);
    }
#ifdef PORT_STRICT
    {
        static Vert c[64];
        c_transform(c, p, view_mat, count);
        for (u32 i = 0; i < count; i++) c[i].st = o[i].st;
        if (g.geo & GEO_LIGHT) { static const f32 numbers[2] = { 255, 1 / 255.0f }; c_colour(c, &work, p, count, numbers); }
        compare("vertex", o, c, count);
    }
#endif
    if (g.ortho) {                      /* w is the same for all: the chip gets finished x, y and depth */
        const s16 *v = (const s16 *)p;
        for (u32 i = 0; i < count; i++, v += 8) {
            o[i].x *= inv_w; o[i].y *= inv_w; o[i].w = 1; o[i].clip = 0;
            o[i].z = (v[0] * mvp[0][2] + v[1] * mvp[1][2] + v[2] * mvp[2][2] + mvp[3][2]) * inv_w;
        }
    }
    if (g.geo & GEO_FOG)
        for (u32 i = 0; i < count; i++) {
            f32 w = o[i].w, z = g.ortho ? o[i].z : w > w_near ? g.depth_a + g.depth_b / w : -1;
            o[i].rgba = (o[i].rgba & ~0xFFu) | clamp255(z * vtx_fog_mul + vtx_fog_add);
        }
}

void vtx_modify(u32 w0, u32 w1)
{
    Vert *v = &vtx_slot[w0 >> 1 & 63];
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

/* Unused triangles of a four-triangle command repeat a vertex; triangles outside of one side of the view are left out */
#define TRI(A, B, C) do { u32 a_ = (A), b_ = (B), c_ = (C); \
    if (a_ != b_ && b_ != c_ && a_ != c_) { total++; \
        if (!(vtx_slot[a_].clip & vtx_slot[b_].clip & vtx_slot[c_].clip)) { o[0] = a_; o[1] = b_; o[2] = c_; o += 3; } } } while (0)

u32 tri_run(const u32 *pc)
{
    static u8 idx[(RUN_MAX + 4) * 3];
    u8 *o = idx;
    u32 cmds = 0, total = 0;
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
    if (o != idx) send_run(idx, (o - idx) / 3);
    return cmds;
}
