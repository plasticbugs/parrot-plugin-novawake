// models: every shape in Nova Wake (models.h). x right, y up, z forward.
#include "models.h"

#include <math.h>
#include <string.h>

#define TS MAT_TWO_SIDED
#define MODEL(name, verts, tris, unit_) \
    model_t name = {sizeof(verts) / sizeof(verts[0]), sizeof(tris) / sizeof(tris[0]), verts, tris, unit_, 0, 0, 0, 0, 0}

// ---- the Lark: a gold dart with forward-swept wings, a cyan canopy, red
// fins and its engine's flame at the back, where the camera sees it
static const int8_t LARK_V[][3] = {
    {0, 0, 22},                                         // 0 the nose
    {0, 4, 6}, {0, 4, -4},                              // 1, 2 the canopy's ridge
    {-5, 0, 2}, {5, 0, 2},                              // 3, 4 the hull's sides
    {0, -3, 0},                                         // 5 its keel
    {0, 3, -12}, {-4, 0, -12}, {4, 0, -12}, {0, -2, -12},   // 6-9 the tail
    {-21, -3, 5}, {-5, 0, -10},                         // 10, 11 the left wing's tip and root
    {21, -3, 5}, {5, 0, -10},                           // 12, 13 the right wing's
    {-8, 7, -14}, {8, 7, -14},                          // 14, 15 the fins' tops
    {-4, 1, -5}, {4, 1, -5},                            // 16, 17 their roots
    {0, 0, -17},                                        // 18 the flame
};
static const uint8_t LARK_T[][4] = {
    {0, 3, 1, MAT_GOLD}, {0, 1, 4, MAT_GOLD},
    {1, 3, 2, MAT_CYAN}, {1, 2, 4, MAT_CYAN},
    {2, 3, 7, MAT_GOLD}, {2, 7, 6, MAT_GOLD}, {2, 6, 8, MAT_GOLD}, {2, 8, 4, MAT_GOLD},
    {0, 5, 3, MAT_STEEL}, {0, 4, 5, MAT_STEEL},
    {5, 7, 3, MAT_STEEL}, {5, 9, 7, MAT_STEEL}, {5, 8, 9, MAT_STEEL}, {5, 4, 8, MAT_STEEL},
    {6, 7, 18, MAT_FLAME}, {7, 9, 18, MAT_FLAME}, {9, 8, 18, MAT_FLAME}, {8, 6, 18, MAT_FLAME},
    {3, 10, 11, MAT_GOLD | TS}, {4, 12, 13, MAT_GOLD | TS},
    {16, 14, 7, MAT_RED | TS}, {17, 15, 8, MAT_RED | TS},
};
MODEL(M_LARK, LARK_V, LARK_T, 0.1f);

// ---- the Shard: crystals that point at the player (-z)
static const int8_t DRONE_V[][3] = {{0, 0, -14}, {0, 0, 9}, {-7, 0, 0}, {7, 0, 0}, {0, 7, 0}, {0, -7, 0}};
static const uint8_t DRONE_T[][4] = {
    {0, 2, 4, MAT_CRYSTAL}, {0, 4, 3, MAT_CRYSTAL}, {0, 3, 5, MAT_CRYSTAL}, {0, 5, 2, MAT_CRYSTAL},
    {1, 4, 2, MAT_CRYSTAL}, {1, 3, 4, MAT_CRYSTAL}, {1, 5, 3, MAT_CRYSTAL}, {1, 2, 5, MAT_CRYSTAL},
};
MODEL(M_DRONE, DRONE_V, DRONE_T, 0.1f);

static const int8_t NEEDLE_V[][3] = {{0, 0, -18}, {0, 6, 3}, {-6, -4, 3}, {6, -4, 3}, {0, 0, 9}, {-14, 2, 6}, {14, 2, 6}};
static const uint8_t NEEDLE_T[][4] = {
    {0, 1, 2, MAT_RED}, {0, 3, 1, MAT_RED}, {0, 2, 3, MAT_RED},
    {4, 2, 1, MAT_DARK}, {4, 1, 3, MAT_DARK}, {4, 3, 2, MAT_DARK},
    {1, 2, 5, MAT_GOLD | TS}, {1, 3, 6, MAT_GOLD | TS},
};
MODEL(M_NEEDLE, NEEDLE_V, NEEDLE_T, 0.1f);

static const int8_t SPINNER_V[][3] = {{0, 0, -4}, {0, 0, 4}, {-14, 0, 0}, {14, 0, 0}, {0, 14, 0}, {0, -14, 0},
                                      {-4, 4, 0}, {4, 4, 0}, {4, -4, 0}, {-4, -4, 0}};
static const uint8_t SPINNER_T[][4] = {
    {0, 6, 4, MAT_CYAN}, {0, 4, 7, MAT_CYAN}, {0, 7, 3, MAT_BLUE}, {0, 3, 8, MAT_BLUE},
    {0, 8, 5, MAT_CYAN}, {0, 5, 9, MAT_CYAN}, {0, 9, 2, MAT_BLUE}, {0, 2, 6, MAT_BLUE},
    {1, 4, 6, MAT_BLUE}, {1, 7, 4, MAT_BLUE}, {1, 3, 7, MAT_CYAN}, {1, 8, 3, MAT_CYAN},
    {1, 5, 8, MAT_BLUE}, {1, 9, 5, MAT_BLUE}, {1, 2, 9, MAT_CYAN}, {1, 6, 2, MAT_CYAN},
};
MODEL(M_SPINNER, SPINNER_V, SPINNER_T, 0.1f);

// a cube: coil segments, shield pickups
static const int8_t CUBE_V[][3] = {{-8, -8, -8}, {8, -8, -8}, {8, 8, -8}, {-8, 8, -8},
                                   {-8, -8, 8}, {8, -8, 8}, {8, 8, 8}, {-8, 8, 8}};
static const uint8_t CUBE_T[][4] = {
    {0, 1, 2, MAT_EMBER}, {0, 2, 3, MAT_EMBER}, {4, 6, 5, MAT_EMBER}, {4, 7, 6, MAT_EMBER},
    {0, 4, 5, MAT_EMBER}, {0, 5, 1, MAT_EMBER}, {3, 2, 6, MAT_EMBER}, {3, 6, 7, MAT_EMBER},
    {0, 3, 7, MAT_EMBER}, {0, 7, 4, MAT_EMBER}, {1, 5, 6, MAT_EMBER}, {1, 6, 2, MAT_EMBER},
};
MODEL(M_CUBE, CUBE_V, CUBE_T, 0.1f);

// an octahedron: the gem in a Warden's ring, the laser pickup
static const int8_t CORE_V[][3] = {{0, 0, -9}, {0, 0, 9}, {-9, 0, 0}, {9, 0, 0}, {0, 12, 0}, {0, -12, 0}};
static const uint8_t CORE_T[][4] = {
    {0, 2, 4, MAT_GLOW}, {0, 4, 3, MAT_GLOW}, {0, 3, 5, MAT_GOLD}, {0, 5, 2, MAT_GOLD},
    {1, 4, 2, MAT_GLOW}, {1, 3, 4, MAT_GLOW}, {1, 5, 3, MAT_GOLD}, {1, 2, 5, MAT_GOLD},
};
MODEL(M_CORE, CORE_V, CORE_T, 0.1f);

// a chip of wreckage
static const int8_t CHIP_V[][3] = {{0, 6, 0}, {-5, -3, 2}, {5, -3, 2}, {0, 0, -6}};
static const uint8_t CHIP_T[][4] = {{0, 1, 2, MAT_WHITE}, {0, 2, 3, MAT_WHITE}, {0, 3, 1, MAT_WHITE}, {1, 3, 2, MAT_WHITE}};
MODEL(M_CHIP, CHIP_V, CHIP_T, 0.1f);

// a Warden's ring: a flat hexagon with a hole, seen from both sides
static int8_t RING_V[12][3];
static uint8_t RING_T[12][4];
model_t M_RING = {12, 12, (const int8_t(*)[3])RING_V, (const uint8_t(*)[4])RING_T, 0.1f, 0, 0, 0, 0, 0};

// the Lantern: a tall crystal, and its glowing windows
static const int8_t LANTERN_V[][3] = {{0, 30, 0}, {0, -30, 0}, {-16, 0, -16}, {16, 0, -16}, {16, 0, 16}, {-16, 0, 16},
                                      {-10, 14, -10}, {10, 14, -10}, {10, -14, -10}, {-10, -14, -10}};
static const uint8_t LANTERN_T[][4] = {
    {0, 2, 3, MAT_ICE}, {0, 3, 4, MAT_ICE}, {0, 4, 5, MAT_ICE}, {0, 5, 2, MAT_ICE},
    {1, 3, 2, MAT_BLUE}, {1, 4, 3, MAT_BLUE}, {1, 5, 4, MAT_BLUE}, {1, 2, 5, MAT_BLUE},
};
MODEL(M_LANTERN, LANTERN_V, LANTERN_T, 0.1f);
static const int8_t PANEL_V[][3] = {{-5, 6, 0}, {5, 6, 0}, {6, -6, 0}, {-6, -6, 0}, {0, 0, -3}};
static const uint8_t PANEL_T[][4] = {{0, 1, 4, MAT_GLOW}, {1, 2, 4, MAT_FLAME}, {2, 3, 4, MAT_GLOW}, {3, 0, 4, MAT_FLAME}};
MODEL(M_PANEL, PANEL_V, PANEL_T, 0.1f);

// ---- made at the start ------------------------------------------------------------------
model_t M_MINE, M_ROCK[3], M_ICE[3], M_PLANET, M_GIANT, M_GIANT_RING, M_GATE, M_SPIRE, M_BOSS_CORE;

static const float PHI = 1.6180339f;
static const int8_t ICO_DIR[12][3] = {{-1, 2, 0}, {1, 2, 0}, {-1, -2, 0}, {1, -2, 0}, {0, -1, 2}, {0, 1, 2},
                                      {0, -1, -2}, {0, 1, -2}, {2, 0, -1}, {2, 0, 1}, {-2, 0, -1}, {-2, 0, 1}};
static const uint8_t ICO_F[20][3] = {
    {0, 11, 5}, {0, 5, 1}, {0, 1, 7}, {0, 7, 10}, {0, 10, 11}, {1, 5, 9}, {5, 11, 4}, {11, 10, 2}, {10, 7, 6}, {7, 1, 8},
    {3, 9, 4}, {3, 4, 2}, {3, 2, 6}, {3, 6, 8}, {3, 8, 9}, {4, 9, 5}, {2, 4, 11}, {6, 2, 10}, {8, 6, 7}, {9, 8, 1},
};

static uint32_t seed = 12345;
static int rnd(int n) {
    seed = seed * 1103515245u + 12345u;
    return (int)((seed >> 16) % (uint32_t)n);
}

// An icosahedron, each corner pushed in or out by up to `jag`
static void ico(model_t *m, float radius, int jag, uint8_t mat, float unit) {
    int8_t(*v)[3] = r3d_alloc(12 * 3);
    uint8_t(*t)[4] = r3d_alloc(20 * 4);
    for (int i = 0; i < 12; i++) {
        float x = ICO_DIR[i][0], y = ICO_DIR[i][1], z = ICO_DIR[i][2];
        // the directions above stand for (+-1, +-PHI, 0) and its turns
        x = x == 2 ? PHI : x == -2 ? -PHI : x;
        y = y == 2 ? PHI : y == -2 ? -PHI : y;
        z = z == 2 ? PHI : z == -2 ? -PHI : z;
        const float l = sqrtf(x * x + y * y + z * z);
        const float r = radius * (1.0f + (jag ? (float)(rnd(2 * jag + 1) - jag) / 100.0f : 0));
        v[i][0] = (int8_t)lroundf(x / l * r);
        v[i][1] = (int8_t)lroundf(y / l * r);
        v[i][2] = (int8_t)lroundf(z / l * r);
    }
    for (int i = 0; i < 20; i++) {
        t[i][0] = ICO_F[i][0]; t[i][1] = ICO_F[i][1]; t[i][2] = ICO_F[i][2]; t[i][3] = mat;
    }
    *m = (model_t){12, 20, (const int8_t(*)[3])v, (const uint8_t(*)[4])t, unit, 0, 0, 0, 0, 0};
}

// A ball of rings and slices; bands of materials from the top down
static void ball(model_t *m, int rings, int slices, float radius, const uint8_t *bands, float unit) {
    const int nv = 2 + (rings - 1) * slices, nt = 2 * slices * (rings - 1);
    int8_t(*v)[3] = r3d_alloc((size_t)nv * 3);
    uint8_t(*t)[4] = r3d_alloc((size_t)nt * 4);
    int k = 0;
    v[k][0] = 0; v[k][1] = (int8_t)radius; v[k][2] = 0; k++;
    for (int r = 1; r < rings; r++) {
        const float a = 3.14159265f * (float)r / (float)rings;
        for (int s = 0; s < slices; s++) {
            const float b = 2 * 3.14159265f * ((float)s + 0.5f * (float)(r & 1)) / (float)slices;
            v[k][0] = (int8_t)lroundf(radius * sinf(a) * cosf(b));
            v[k][1] = (int8_t)lroundf(radius * cosf(a));
            v[k][2] = (int8_t)lroundf(radius * sinf(a) * sinf(b));
            k++;
        }
    }
    v[k][0] = 0; v[k][1] = (int8_t)-radius; v[k][2] = 0;
    const int bottom = k;
    int n = 0;
    for (int s = 0; s < slices; s++) {
        const int a = 1 + s, b = 1 + (s + 1) % slices;
        t[n][0] = 0; t[n][1] = (uint8_t)a; t[n][2] = (uint8_t)b; t[n][3] = bands[0]; n++;
        const int c = 1 + (rings - 2) * slices + s, d = 1 + (rings - 2) * slices + (s + 1) % slices;
        t[n][0] = (uint8_t)bottom; t[n][1] = (uint8_t)d; t[n][2] = (uint8_t)c; t[n][3] = bands[rings - 1]; n++;
    }
    for (int r = 1; r < rings - 1; r++)
        for (int s = 0; s < slices; s++) {
            const int a = 1 + (r - 1) * slices + s, b = 1 + (r - 1) * slices + (s + 1) % slices;
            const int c = 1 + r * slices + s, d = 1 + r * slices + (s + 1) % slices;
            t[n][0] = (uint8_t)a; t[n][1] = (uint8_t)c; t[n][2] = (uint8_t)d; t[n][3] = bands[r]; n++;
            t[n][0] = (uint8_t)a; t[n][1] = (uint8_t)d; t[n][2] = (uint8_t)b; t[n][3] = bands[r]; n++;
        }
    *m = (model_t){nv, n, (const int8_t(*)[3])v, (const uint8_t(*)[4])t, unit, 0, 0, 0, 0, 0};
}

// A flat ring of n sides, seen from both sides
static void annulus(model_t *m, int8_t (*v)[3], uint8_t (*t)[4], int sides, float outer, float inner, uint8_t mat,
                    float tilt, float unit) {
    for (int i = 0; i < sides; i++) {
        const float a = 2 * 3.14159265f * (float)i / (float)sides;
        const float c = cosf(a), s = sinf(a);
        v[i][0] = (int8_t)lroundf(outer * c);
        v[i][1] = (int8_t)lroundf(outer * s * cosf(tilt));
        v[i][2] = (int8_t)lroundf(outer * s * sinf(tilt));
        v[sides + i][0] = (int8_t)lroundf(inner * c);
        v[sides + i][1] = (int8_t)lroundf(inner * s * cosf(tilt));
        v[sides + i][2] = (int8_t)lroundf(inner * s * sinf(tilt));
    }
    for (int i = 0; i < sides; i++) {
        const int j = (i + 1) % sides;
        t[2 * i][0] = (uint8_t)i; t[2 * i][1] = (uint8_t)j; t[2 * i][2] = (uint8_t)(sides + i); t[2 * i][3] = mat | TS;
        t[2 * i + 1][0] = (uint8_t)j; t[2 * i + 1][1] = (uint8_t)(sides + j); t[2 * i + 1][2] = (uint8_t)(sides + i);
        t[2 * i + 1][3] = mat | TS;
    }
    *m = (model_t){2 * sides, 2 * sides, (const int8_t(*)[3])v, (const uint8_t(*)[4])t, unit, 0, 0, 0, 0, 0};
}

void models_init(void) {
    // the ring around a Warden's gem
    annulus(&M_RING, RING_V, RING_T, 6, 16, 11, MAT_STEEL, 0, 0.1f);
    ico(&M_MINE, 9, 0, MAT_RED, 0.1f);
    for (int i = 0; i < 3; i++) {
        ico(&M_ROCK[i], 40, 22, MAT_ROCK, 0.05f);
        ico(&M_ICE[i], 40, 18, MAT_ICE, 0.05f);
    }
    static const uint8_t moon[5] = {MAT_WHITE, MAT_WHITE, MAT_STEEL, MAT_WHITE, MAT_STEEL};
    ball(&M_PLANET, 5, 10, 60, moon, 1.0f);
    static const uint8_t giant[6] = {MAT_GOLD, MAT_EMBER, MAT_GOLD, MAT_ROCK, MAT_EMBER, MAT_GOLD};
    ball(&M_GIANT, 6, 12, 60, giant, 1.0f);
    {
        static int8_t v[32][3];
        static uint8_t t[32][4];
        annulus(&M_GIANT_RING, v, t, 16, 110, 80, MAT_ICE, 1.25f, 1.0f);
    }
    {
        static int8_t v[12][3];
        static uint8_t t[12][4];
        annulus(&M_GATE, v, t, 6, 120, 100, MAT_CRYSTAL, 0, 0.1f);
    }
    {
        static const int8_t v[][3] = {{0, 60, 0}, {-8, 0, -8}, {8, 0, -8}, {8, 0, 8}, {-8, 0, 8}, {0, -10, 0}};
        static const uint8_t t[][4] = {{0, 1, 2, MAT_CRYSTAL}, {0, 2, 3, MAT_CRYSTAL}, {0, 3, 4, MAT_CRYSTAL},
                                       {0, 4, 1, MAT_CRYSTAL}, {5, 2, 1, MAT_DARK}, {5, 3, 2, MAT_DARK},
                                       {5, 4, 3, MAT_DARK}, {5, 1, 4, MAT_DARK}};
        M_SPIRE = (model_t){6, 8, v, t, 0.1f, 0, 0, 0, 0, 0};
    }
    ico(&M_BOSS_CORE, 30, 8, MAT_GOLD, 0.1f);

    model_t *all[] = {&M_LARK, &M_DRONE, &M_NEEDLE, &M_SPINNER, &M_MINE, &M_RING, &M_CORE, &M_CUBE, &M_CHIP,
                      &M_ROCK[0], &M_ROCK[1], &M_ROCK[2], &M_ICE[0], &M_ICE[1], &M_ICE[2], &M_PLANET, &M_GIANT,
                      &M_GIANT_RING, &M_GATE, &M_SPIRE, &M_BOSS_CORE,
                      &M_LANTERN, &M_PANEL};
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) r3d_prepare(all[i]);
}
