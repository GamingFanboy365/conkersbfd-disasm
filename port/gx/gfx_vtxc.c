/* The vertex loops of gfx_ps.S in plain C: used on other machines, and in the strict build to check the fast ones */
#include "gfx_int.h"

void c_transform(Vert *o, const void *n64, const f32 *m, u32 count, f32 near)
{
    const u8 *p = n64;
    for (u32 i = 0; i < count; i++, p += 16, o++) {
        const s16 *v = (const s16 *)p;
        f32 x = v[0], y = v[1], z = v[2], cx, cy, w;
        cx = x * m[0] + y * m[4] + z * m[8] + m[12];
        cy = x * m[1] + y * m[5] + z * m[9] + m[13];
        w = x * m[3] + y * m[7] + z * m[11] + m[15];
        o->x = cx; o->y = cy; o->z = -w; o->w = w;
        o->rgba = *(const u32 *)(p + 12);
        o->st = *(const u32 *)(p + 8);
        o->clip = (cx > w) | (cy > w) << 1 | (cx < -w) << 2 | (cy < -w) << 3 | (w < near) << 4;
    }
}

/* positions as the lights see them, and normals: x and y from the table with two bytes a vertex, z from byte 7 of the vertex,
 * or all from the colour (normals 0). Eye position = row vector * m */
void c_eye(LightWork *k, const void *n64, const f32 *m, u32 count, const s8 *normals)
{
    const s8 *p = n64;
    for (u32 i = 0; i < count; i++, p += 16) {
        const s16 *v = (const s16 *)p;
        f32 x = v[0], y = v[1], z = v[2];
        k->a[0][i] = x * m[0] + y * m[2] + z * m[4] + m[6];
        k->a[1][i] = x * m[1] + y * m[3] + z * m[5] + m[7];
        k->a[2][i] = x * m[8] + y * m[10] + z * m[12] + m[14];
        k->a[3][i] = normals ? normals[i * 2] : p[12];
        k->a[4][i] = normals ? normals[i * 2 + 1] : p[13];
        k->a[5][i] = normals ? p[7] : p[14];
    }
}

void c_base(LightWork *k, const f32 *ambient, const Light *l, u32 pairs)
{
    for (u32 i = 0; i < pairs * 2; i++) {
        f32 c = k->a[3][i] * l->n[0] + k->a[4][i] * l->n[1] + k->a[5][i] * l->n[2];
        if (!(c >= 0)) c = 0;
        k->a[6][i] = ambient[0] + c * l->r;
        k->a[7][i] = ambient[1] + c * l->g;
        k->a[8][i] = ambient[2] + c * l->b;
    }
}

static void lights(LightWork *k, const Light *l, u32 pairs, int dir)
{
    for (u32 i = 0; i < pairs * 2; i++) {
        f32 dx = k->a[0][i] - l->x, dy = k->a[1][i] - l->y, dz = k->a[2][i] - l->z, c = l->power / (dx * dx + dy * dy + dz * dz);
        if (!(c <= 1)) c = 1;
        if (dir) {
            f32 n = k->a[3][i] * l->n[0] + k->a[4][i] * l->n[1] + k->a[5][i] * l->n[2];
            c *= n >= 0 ? n : 0;
        }
        k->a[6][i] += c * l->r; k->a[7][i] += c * l->g; k->a[8][i] += c * l->b;
    }
}
void c_light(LightWork *k, const Light *l, u32 pairs, f32 one) { (void)one; lights(k, l, pairs, 0); }
void c_light2(LightWork *k, const Light *l, const Light *l2, u32 pairs, f32 one) { (void)one; lights(k, l, pairs, 0); lights(k, l2, pairs, 0); }
void c_lights_dir(LightWork *k, const Light *l, const u32 *list, u32 n, u32 pairs, f32 one)
{
    (void)one;
    while (n--) lights(k, &l[*list++], pairs, 1);
}

static u32 clamp255(f32 v) { return v <= 0 ? 0 : v >= 255 ? 255 : (u32)v; }

void c_colour(Vert *o, const LightWork *k, const void *n64, u32 count, const f32 *c)
{
    const u8 *p = n64;
    for (u32 i = 0; i < count; i++, p += 16, o++) {
        f32 v[3];
        if (p[6] & 0x80) continue;
        for (int j = 0; j < 3; j++) {
            f32 s = k->a[6 + j][i];
            v[j] = (s < c[0] ? s : c[0]) * (p[12 + j] * c[1]) + k->a[9 + j][i];
        }
        o->rgba = clamp255(v[0]) << 24 | clamp255(v[1]) << 16 | clamp255(v[2]) << 8 | p[15];
    }
}

void c_mat_read(f32 *o, const void *n64)
{
    const u32 *hi = n64, *lo = hi + 8;
    for (int i = 0; i < 8; i++) {
        u32 h = hi[i], l = lo[i];
        *o++ = (f32)(s32)((h & 0xFFFF0000) | l >> 16) * (1 / 65536.0f);
        *o++ = (f32)(s32)(h << 16 | (l & 0xFFFF)) * (1 / 65536.0f);
    }
}

void c_mat_mul(f32 *out, const f32 *a, const f32 *b)
{
    f32 r[16];
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++)
            r[i * 4 + j] = a[i * 4] * b[j] + a[i * 4 + 1] * b[4 + j] + a[i * 4 + 2] * b[8 + j] + a[i * 4 + 3] * b[12 + j];
    memcpy(out, r, sizeof r);
}

#if !defined(__gamecube__) || defined(GFX_PLAIN_C)
void v_transform(Vert *o, const void *n64, const f32 *m, u32 count, f32 near) { c_transform(o, n64, m, count, near); }
void v_eye(LightWork *k, const void *n64, const f32 *m, u32 count, const s8 *normals) { c_eye(k, n64, m, count, normals); }
void v_base(LightWork *k, const f32 *a, const Light *l, u32 pairs) { c_base(k, a, l, pairs); }
void v_light(LightWork *k, const Light *l, u32 pairs, f32 one) { c_light(k, l, pairs, one); }
void v_light2(LightWork *k, const Light *l, const Light *l2, u32 pairs, f32 one) { c_light2(k, l, l2, pairs, one); }
void v_lights_dir(LightWork *k, const Light *l, const u32 *list, u32 n, u32 pairs, f32 one) { c_lights_dir(k, l, list, n, pairs, one); }
void v_colour(Vert *o, const LightWork *k, const void *n64, u32 count, const f32 *c) { c_colour(o, k, n64, count, c); }
void v_mat_read(f32 *out, const void *n64) { c_mat_read(out, n64); }
void v_mat_mul(f32 *out, const f32 *a, const f32 *b) { c_mat_mul(out, a, b); }
void gfx_ps_begin(u32 *save) { (void)save; }
void gfx_ps_end(const u32 *save) { (void)save; }
#endif
