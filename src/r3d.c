// r3d: flat-shaded polygons into vid_pen (r3d.h).
#include "r3d.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "vid.h"

#define NEAR      0.8f
#define FAR       900.0f
#define MAX_TRIS  1400
#define MAX_PTS   160
#define BUCKETS   1024

// Each material's four colours, dark to light
static const uint8_t RAMP[MATS][4] = {
    [MAT_GOLD] = {C_DRED, C_DYELLOW, C_LYELLOW, C_WHITE},
    [MAT_STEEL] = {C_DBLUE, C_LBLUE, C_GRAY, C_WHITE},
    [MAT_CYAN] = {C_DBLUE, C_LBLUE, C_CYAN, C_WHITE},
    [MAT_RED] = {C_DRED, C_DRED, C_MRED, C_LRED},
    [MAT_GREEN] = {C_DGREEN, C_MGREEN, C_LGREEN, C_WHITE},
    [MAT_CRYSTAL] = {C_DBLUE, C_MAGENTA, C_MAGENTA, C_LRED},
    [MAT_ROCK] = {C_DRED, C_DRED, C_DYELLOW, C_GRAY},
    [MAT_ICE] = {C_DBLUE, C_LBLUE, C_CYAN, C_WHITE},
    [MAT_EMBER] = {C_DRED, C_MRED, C_LRED, C_LYELLOW},
    [MAT_WHITE] = {C_GRAY, C_GRAY, C_WHITE, C_WHITE},
    [MAT_DARK] = {C_BLACK, C_DBLUE, C_DBLUE, C_LBLUE},
    [MAT_GLOW] = {C_LYELLOW, C_LYELLOW, C_WHITE, C_WHITE},
    [MAT_BLUE] = {C_DBLUE, C_DBLUE, C_LBLUE, C_CYAN},
    [MAT_FLAME] = {C_MRED, C_LRED, C_LYELLOW, C_WHITE},
};

typedef struct {
    float x[3], y[3];
    uint8_t colour;
} tri_t;
static tri_t tris[MAX_TRIS];
static int16_t bucket[BUCKETS], next_[MAX_TRIS];
static int ntris;
static uint32_t drawn;

typedef struct {
    int16_t x0, y0, x1, y1;
    uint8_t colour, size;
} pt_t;
static pt_t pts[MAX_PTS];
static int npts;

static v3 cam_pos;
static m3 cam_rot;
static float focal, frustum_t, frustum_k;
static v3 light = {-0.45f, 0.65f, -0.6f};

// ---- maths ---------------------------------------------------------------------------
float v3_len(v3 a) { return sqrtf(v3_dot(a, a)); }
v3 v3_norm(v3 a) {
    const float l = v3_len(a);
    return l > 1e-6f ? v3_scale(a, 1.0f / l) : a;
}
m3 m3_ident(void) { return (m3){{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}}; }
m3 m3_mm(const m3 *a, const m3 *b) {
    m3 r;
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            r.m[i][j] = a->m[i][0] * b->m[0][j] + a->m[i][1] * b->m[1][j] + a->m[i][2] * b->m[2][j];
    return r;
}
m3 m3_transpose(const m3 *a) {
    m3 r;
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) r.m[i][j] = a->m[j][i];
    return r;
}
m3 m3_euler(float yaw, float pitch, float roll) {
    const float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch), cr = cosf(roll), sr = sinf(roll);
    const m3 Y = {{{cy, 0, sy}, {0, 1, 0}, {-sy, 0, cy}}};
    const m3 X = {{{1, 0, 0}, {0, cp, -sp}, {0, sp, cp}}};
    const m3 Z = {{{cr, -sr, 0}, {sr, cr, 0}, {0, 0, 1}}};
    const m3 yx = m3_mm(&Y, &X);
    return m3_mm(&yx, &Z);
}

void r3d_light(v3 dir) { light = v3_norm(dir); }
uint32_t r3d_triangles(void) { return drawn; }

// ---- memory for the models' tables: made once, at the start ---------------------------
static uint32_t arena[24 * 1024 / 4];
static size_t arena_used;
void *r3d_alloc(size_t n) {
    n = (n + 3) & ~(size_t)3;
    if (arena_used + n > sizeof arena) return NULL;
    void *p = (uint8_t *)arena + arena_used;
    arena_used += n;
    return p;
}
size_t r3d_alloc_used(void) { return arena_used; }

// ---- models ---------------------------------------------------------------------------
// Each triangle's normal, turned to face away from the model's middle when
// it's one-sided (the models are written without minding their winding),
// and a two-sided one twice, once each way.
void r3d_prepare(model_t *m) {
    int n = 0;
    for (int i = 0; i < m->nt; i++) n += m->t[i][3] & MAT_TWO_SIDED ? 2 : 1;
    m->n = r3d_alloc(sizeof(v3) * (size_t)n);
    m->mat = r3d_alloc((size_t)n);
    m->tri = r3d_alloc(3 * (size_t)n);
    m->ntri = n;
    v3 mid = {0, 0, 0};
    float r2 = 0;
    for (int i = 0; i < m->nv; i++) {
        const v3 p = {m->v[i][0], m->v[i][1], m->v[i][2]};
        mid = v3_add(mid, p);
        if (v3_dot(p, p) > r2) r2 = v3_dot(p, p);
    }
    mid = v3_scale(mid, 1.0f / (float)m->nv);
    m->radius = sqrtf(r2) * m->unit;
    int k = 0;
    for (int i = 0; i < m->nt; i++) {
        int a = m->t[i][0], b = m->t[i][1], c = m->t[i][2];
        const v3 pa = {m->v[a][0], m->v[a][1], m->v[a][2]}, pb = {m->v[b][0], m->v[b][1], m->v[b][2]},
                 pc = {m->v[c][0], m->v[c][1], m->v[c][2]};
        v3 nrm = v3_norm(v3_cross(v3_sub(pb, pa), v3_sub(pc, pa)));
        const uint8_t mat = m->t[i][3] & 0x7F;
        if (m->t[i][3] & MAT_TWO_SIDED) {
            m->n[k] = nrm; m->mat[k] = mat; m->tri[k][0] = (uint8_t)a; m->tri[k][1] = (uint8_t)b; m->tri[k][2] = (uint8_t)c; k++;
            m->n[k] = v3_scale(nrm, -1); m->mat[k] = mat; m->tri[k][0] = (uint8_t)a; m->tri[k][1] = (uint8_t)c; m->tri[k][2] = (uint8_t)b; k++;
            continue;
        }
        const v3 centre = v3_scale(v3_add(v3_add(pa, pb), pc), 1.0f / 3);
        if (v3_dot(nrm, v3_sub(centre, mid)) < 0) {
            nrm = v3_scale(nrm, -1);
            const int t = b; b = c; c = t;
        }
        m->n[k] = nrm; m->mat[k] = mat; m->tri[k][0] = (uint8_t)a; m->tri[k][1] = (uint8_t)b; m->tri[k][2] = (uint8_t)c; k++;
    }
}

// ---- a frame --------------------------------------------------------------------------
void r3d_camera(v3 pos, const m3 *rot, float f) {
    cam_pos = pos;
    cam_rot = *rot;
    focal = f;
    frustum_t = (VID_W / 2 + 8) / f;                // the half-width's slope, a little wide
    frustum_k = 1.0f / sqrtf(1 + frustum_t * frustum_t);
}

void r3d_begin(v3 pos, const m3 *rot, float f) {
    r3d_camera(pos, rot, f);
    ntris = npts = 0;
    for (int i = 0; i < BUCKETS; i++) bucket[i] = -1;
}

static inline void project(v3 v, float *x, float *y) {
    const float iz = focal / v.z;
    *x = VID_W / 2 + v.x * iz;
    *y = VID_H / 2 - v.y * iz;
}

bool r3d_project(v3 p, float *sx, float *sy, float *depth) {
    const v3 v = m3_mul(&cam_rot, v3_sub(p, cam_pos));
    *depth = v.z;
    if (v.z < NEAR) return false;
    project(v, sx, sy);
    return true;
}

static void emit(const float *x, const float *y, float z, uint8_t colour) {
    if (ntris >= MAX_TRIS) return;
    // off the screen altogether?
    float minx = x[0], maxx = x[0], miny = y[0], maxy = y[0];
    for (int i = 1; i < 3; i++) {
        if (x[i] < minx) minx = x[i];
        if (x[i] > maxx) maxx = x[i];
        if (y[i] < miny) miny = y[i];
        if (y[i] > maxy) maxy = y[i];
    }
    if (maxx < 0 || minx > VID_W || maxy < 0 || miny > VID_H) return;
    tri_t *t = &tris[ntris];
    memcpy(t->x, x, sizeof t->x);
    memcpy(t->y, y, sizeof t->y);
    t->colour = colour;
    // fine up close (an eighth of a unit to 64), coarser beyond
    int b = z < 64 ? (int)(z * 8) : 512 + (int)((z - 64) * 0.6f);
    if (b < 0) b = 0;
    if (b >= BUCKETS) b = BUCKETS - 1;
    next_[ntris] = bucket[b];
    bucket[b] = (int16_t)ntris++;
}

// A triangle with a corner nearer than NEAR: cut there, into one or two
static void emit_clipped(const v3 *v, uint8_t colour) {
    v3 out[4];
    int n = 0;
    for (int i = 0; i < 3; i++) {
        const v3 a = v[i], b = v[(i + 1) % 3];
        const bool ain = a.z >= NEAR, bin = b.z >= NEAR;
        if (ain) out[n++] = a;
        if (ain != bin) {
            const float t = (NEAR - a.z) / (b.z - a.z);
            out[n++] = v3_add(a, v3_scale(v3_sub(b, a), t));
        }
    }
    if (n < 3) return;
    float x[4], y[4], z = 0;
    for (int i = 0; i < n; i++) {
        project(out[i], &x[i], &y[i]);
        z += out[i].z;
    }
    z /= (float)n;
    emit(x, y, z, colour);
    if (n == 4) {
        const float x2[3] = {x[0], x[2], x[3]}, y2[3] = {y[0], y[2], y[3]};
        emit(x2, y2, z, colour);
    }
}

void r3d_model(const model_t *m, v3 pos, const m3 *rot, float scale, uint8_t override) {
    const v3 c = m3_mul(&cam_rot, v3_sub(pos, cam_pos));
    const float r = m->radius * scale;
    if (c.z + r < NEAR || c.z - r > FAR) return;
    // outside the view's sides, top or bottom altogether?
    if ((c.x - c.z * frustum_t) * frustum_k > r || (-c.x - c.z * frustum_t) * frustum_k > r) return;
    if ((c.y - c.z * frustum_t) * frustum_k > r || (-c.y - c.z * frustum_t) * frustum_k > r) return;
    const m3 R = m3_mm(&cam_rot, rot);
    const float s = scale * m->unit;
    static v3 vv[256];
    for (int i = 0; i < m->nv; i++) {
        const v3 p = {m->v[i][0] * s, m->v[i][1] * s, m->v[i][2] * s};
        vv[i] = v3_add(m3_mul(&R, p), c);
    }
    for (int i = 0; i < m->ntri; i++) {
        const v3 a = vv[m->tri[i][0]], b = vv[m->tri[i][1]], cc = vv[m->tri[i][2]];
        const v3 nv = m3_mul(&R, m->n[i]);
        if (v3_dot(nv, a) >= 0) continue;           // facing away
        uint8_t colour = override;
        if (!colour || override & 0x80) {
            const v3 nw = m3_mul(rot, m->n[i]);
            const float l = v3_dot(nw, light);
            const int step = l < -0.15f ? 0 : l < 0.3f ? 1 : l < 0.82f ? 2 : 3;
            colour = RAMP[override & 0x80 ? override & 0x7F : m->mat[i]][step];
        }
        if (a.z < NEAR || b.z < NEAR || cc.z < NEAR) {
            const v3 tv[3] = {a, b, cc};
            emit_clipped(tv, colour);
            continue;
        }
        float x[3], y[3];
        project(a, &x[0], &y[0]);
        project(b, &x[1], &y[1]);
        project(cc, &x[2], &y[2]);
        emit(x, y, (a.z + b.z + cc.z) * (1.0f / 3), colour);
    }
}

void r3d_point(v3 p, uint8_t colour, int size) {
    if (npts >= MAX_PTS) return;
    float x, y, z;
    if (!r3d_project(p, &x, &y, &z)) return;
    if (x < 0 || y < 0 || x >= VID_W || y >= VID_H) return;
    pts[npts++] = (pt_t){(int16_t)x, (int16_t)y, (int16_t)x, (int16_t)y, colour, (uint8_t)size};
}

void r3d_streak(v3 a, v3 b, uint8_t colour) {
    if (npts >= MAX_PTS) return;
    float xa, ya, za, xb, yb, zb;
    if (!r3d_project(a, &xa, &ya, &za) || !r3d_project(b, &xb, &yb, &zb)) return;
    if ((xa < 0 && xb < 0) || (ya < 0 && yb < 0) || (xa >= VID_W && xb >= VID_W) || (ya >= VID_H && yb >= VID_H)) return;
    pts[npts++] = (pt_t){(int16_t)xa, (int16_t)ya, (int16_t)xb, (int16_t)yb, colour, 1};
}

// ---- drawing --------------------------------------------------------------------------
static void fill(const tri_t *t) {
    float x0 = t->x[0], y0 = t->y[0], x1 = t->x[1], y1 = t->y[1], x2 = t->x[2], y2 = t->y[2], s;
    if (y1 < y0) { s = y0; y0 = y1; y1 = s; s = x0; x0 = x1; x1 = s; }
    if (y2 < y0) { s = y0; y0 = y2; y2 = s; s = x0; x0 = x2; x2 = s; }
    if (y2 < y1) { s = y1; y1 = y2; y2 = s; s = x1; x1 = x2; x2 = s; }
    int ya = (int)ceilf(y0 - 0.5f), yb = (int)ceilf(y2 - 0.5f);
    if (ya < 0) ya = 0;
    if (yb > VID_H) yb = VID_H;
    if (ya >= yb) return;
    const float d02 = (x2 - x0) / (y2 - y0);
    const float d01 = y1 > y0 ? (x1 - x0) / (y1 - y0) : 0;
    const float d12 = y2 > y1 ? (x2 - x1) / (y2 - y1) : 0;
    const uint8_t c = t->colour;
    for (int y = ya; y < yb; y++) {
        const float yc = (float)y + 0.5f;
        float xa = x0 + (yc - y0) * d02;
        float xb = yc < y1 ? x0 + (yc - y0) * d01 : x1 + (yc - y1) * d12;
        if (xa > xb) { s = xa; xa = xb; xb = s; }
        if (xa < 0) xa = 0;
        if (xb > VID_W) xb = VID_W;
        const int l = (int)ceilf(xa - 0.5f), r = (int)ceilf(xb - 0.5f);
        if (r > l) memset(&vid_pen[y][l], c, (size_t)(r - l));
    }
}

static void plot(int x, int y, uint8_t c) {
    if ((unsigned)x < VID_W && (unsigned)y < VID_H) vid_pen[y][x] = c;
}

static void line(int x0, int y0, int x1, int y1, uint8_t c) {
    const int dx = abs(x1 - x0), dy = abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    int err = dx - dy, n = 0;
    for (;;) {
        plot(x0, y0, c);
        if ((x0 == x1 && y0 == y1) || ++n > 64) return;
        const int e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 < dx) { err += dx; y0 += sy; }
    }
}

void r3d_end(void) {
    for (int i = 0; i < npts; i++) {
        const pt_t *p = &pts[i];
        if (p->x0 != p->x1 || p->y0 != p->y1) line(p->x0, p->y0, p->x1, p->y1, p->colour);
        else if (p->size > 1) {
            plot(p->x0, p->y0, p->colour); plot(p->x0 + 1, p->y0, p->colour);
            plot(p->x0, p->y0 + 1, p->colour); plot(p->x0 + 1, p->y0 + 1, p->colour);
        } else plot(p->x0, p->y0, p->colour);
    }
    drawn = (uint32_t)ntris;
    for (int b = BUCKETS - 1; b >= 0; b--)
        for (int i = bucket[b]; i >= 0; i = next_[i]) fill(&tris[i]);
}
