// r3d: flat-shaded polygons into vid_pen.
//
// A frame: r3d_begin() with the camera, then r3d_model() for each thing in
// view (and r3d_point() for stars), then r3d_end() draws every triangle from
// the farthest to the nearest. Each triangle has one colour: its material's
// ramp of TMS9918 colours, picked by how much the light falls on it.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct { float x, y, z; } v3;
typedef struct { float m[3][3]; } m3;           // rows: a rotation

static inline v3 v3_make(float x, float y, float z) { return (v3){x, y, z}; }
static inline v3 v3_add(v3 a, v3 b) { return (v3){a.x + b.x, a.y + b.y, a.z + b.z}; }
static inline v3 v3_sub(v3 a, v3 b) { return (v3){a.x - b.x, a.y - b.y, a.z - b.z}; }
static inline v3 v3_scale(v3 a, float s) { return (v3){a.x * s, a.y * s, a.z * s}; }
static inline float v3_dot(v3 a, v3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline v3 v3_cross(v3 a, v3 b) { return (v3){a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float v3_len(v3 a);
v3 v3_norm(v3 a);
static inline v3 m3_mul(const m3 *m, v3 v) {
    return (v3){m->m[0][0] * v.x + m->m[0][1] * v.y + m->m[0][2] * v.z,
                m->m[1][0] * v.x + m->m[1][1] * v.y + m->m[1][2] * v.z,
                m->m[2][0] * v.x + m->m[2][1] * v.y + m->m[2][2] * v.z};
}
m3 m3_mm(const m3 *a, const m3 *b);
m3 m3_ident(void);
m3 m3_euler(float yaw, float pitch, float roll);    // radians: about y, then x, then z
m3 m3_transpose(const m3 *a);

// Materials: ramps of four colours, dark to light
enum {
    MAT_GOLD, MAT_STEEL, MAT_CYAN, MAT_RED, MAT_GREEN, MAT_CRYSTAL, MAT_ROCK, MAT_ICE, MAT_EMBER, MAT_WHITE,
    MAT_DARK, MAT_GLOW, MAT_BLUE, MAT_FLAME, MATS
};
#define MAT_TWO_SIDED 0x80      // in a triangle's material: drawn from both sides (thin plates)

typedef struct {
    int nv, nt;
    const int8_t (*v)[3];       // vertices
    const uint8_t (*t)[4];      // a, b, c, material (| MAT_TWO_SIDED)
    float unit;                 // the size of a vertex step
    // made by r3d_prepare():
    float radius;               // around the origin, in units
    v3 *n;                      // each triangle's normal
    uint8_t *mat;               // each triangle's material, two-sided ones doubled
    uint8_t (*tri)[3];
    int ntri;
} model_t;

void r3d_prepare(model_t *m);   // once each model, at the start
#include <stddef.h>
void *r3d_alloc(size_t n);      // from a fixed arena, for the models' tables (never freed)
size_t r3d_alloc_used(void);

// The camera looks along +z from pos, turned by rot (world to view)
void r3d_begin(v3 pos, const m3 *rot, float focal);
void r3d_camera(v3 pos, const m3 *rot, float focal);    // the camera alone (for placing sprites)
// override: a colour for every triangle (a hit flash), R3D_MAT(a material)
// for every triangle lit as that material, or 0
#define R3D_MAT(m) (0x80 | (m))
void r3d_model(const model_t *m, v3 pos, const m3 *rot, float scale, uint8_t override);
// a point (a star), drawn first, behind everything; size 1 or 2
void r3d_point(v3 p, uint8_t colour, int size);
// a streak from a to b in screen space (a star going past)
void r3d_streak(v3 a, v3 b, uint8_t colour);
void r3d_end(void);
// where p is on the screen: false if behind the camera
bool r3d_project(v3 p, float *sx, float *sy, float *depth);
void r3d_light(v3 dir);         // where the light comes from (it's normalised)
uint32_t r3d_triangles(void);   // drawn in the last frame
