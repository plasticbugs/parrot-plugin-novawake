// game: Nova Wake itself (game.h).
//
// The world is kept in the Lark's frame: the Lark flies at z = 0, the
// camera rides behind it, and everything else comes down the z axis at
// SPEED a tick (or as its own course takes it). Everything in this file is
// Nova Wake's own: its stages, its ship, its enemies and its bosses.
#include "game.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "cvinput.h"
#include "models.h"
#include "r3d.h"
#include "sound.h"
#include "vid.h"

#define PI        3.14159265f
#define SPEED     0.9f          // the world going by, units a tick
#define CAM_BACK  12.0f
#define FOCAL     160.0f
#define BOUND_X   10.0f
#define BOUND_LO  (-6.0f)
#define BOUND_HI  7.0f
#define SHIP_R    1.1f

static game_record_t *rec;
static bool rec_changed;

// ---- chance --------------------------------------------------------------------------------
static uint32_t rng = 0x2545F491u;
static uint32_t rnd32(void) {
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return rng;
}
static int rnd(int n) { return (int)(rnd32() % (uint32_t)n); }
static float frnd(float a, float b) { return a + (b - a) * (float)(rnd32() & 0xFFFF) / 65535.0f; }
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }

// ---- what's in the world ---------------------------------------------------------------------
enum { E_NONE, E_ROCK, E_ICE, E_DRONE, E_NEEDLE, E_SPINNER, E_MINE, E_WARDEN, E_PICKUP, E_CHIP, E_SCENERY, E_PART };
enum { AI_DRIFT, AI_PEEL, AI_ARC, AI_RING, AI_DART, AI_CHASE, AI_HOLD, AI_PICKUP, AI_CHIP, AI_DIVE, AI_PART };
enum {
    F_LOCKABLE = 1, F_ARMOR = 2, F_SOLID = 4, F_LOCKED = 8, F_BOSS = 16, F_TARGET = 32, F_HIDDEN = 64, F_VITAL = 128,
};
enum { PK_SHIELD, PK_LASER, PK_BOMB };

typedef struct {
    uint8_t kind, ai, flags, flash;
    uint8_t mat;                // 0, or R3D_MAT(a material) for all of it
    uint8_t chipmat;            // its wreckage's material
    int8_t group;
    int16_t hp, t, arg, fire;
    uint16_t id, score;
    float r, scale;
    v3 p, v;
    float a, b, c;
    float yaw, pitch, roll, dyaw, dpitch, droll;
    const model_t *m;
} ent_t;
#define ENTS 80
static ent_t ent[ENTS];
static uint16_t serial;

typedef struct { int8_t left, killed, size; } group_t;
static group_t groups[16];
static int next_group;

typedef struct { bool on; v3 p; uint8_t life, power; } laser_t;
static laser_t lasers[16];
typedef struct { bool on; v3 p, v; int8_t target; uint16_t tid; int8_t volley; uint8_t life; } lance_t;
static lance_t lances[6];
typedef struct { int launched, resolved, kills; } volley_t;
static volley_t volleys[4];
static int volley_next;
typedef struct { bool on; v3 p, v; } shot_t;
#define SHOTS 32
static shot_t shots[SHOTS];
typedef struct { bool on; v3 p; uint8_t t, big; } burst_t;
static burst_t bursts[14];
typedef struct { bool on; int16_t x, y; uint8_t t, colour; char s[20]; } popup_t;
static popup_t popups[6];

#define DUST 26
static v3 dust[DUST];
#define STARS 44
static uint8_t star_x[STARS], star_y[STARS], star_c[STARS];
// stage 3's veil: a dithered glow, still, far behind everything (made once),
// 2 bits a pixel: space, dark red, magenta
static uint8_t veil[VID_H][VID_W / 4];

// ---- the Lark ----------------------------------------------------------------------------------
static struct {
    float x, y, vx, vy;
    int shield, lives, bombs, laser;
    int inv, dead;
    int skip, skip_dir, skip_cool, tap_l, tap_r;
    float ghost_x, ghost_y;
    int fire_cool;
    bool damaged;
    uint32_t fired, hit;
} pl;
static uint32_t score, next_life;
static int8_t locks[6];
static uint16_t lock_id[6];
static int nlocks, lock_timer;
static bool locking;
static int bomb_t, hurt_flash, white_flash;

// ---- the game's moments --------------------------------------------------------------------------
enum { S_TITLE, S_INTRO, S_PLAY, S_WARN, S_BOSS, S_CLEAR, S_OVER, S_ENTRY, S_END };
static int state, state_t, stage, start_stage = 1;
static int title_row;                   // the title's choice: 0 the stage to start at, 1 the yoke
static bool paused;
static uint32_t tick;
static char entry_name[3];
static int entry_at, entry_rank;
static uint32_t bonus_hit, bonus_shield, bonus_clean;

static void set_state(int s) {
    state = s;
    state_t = 0;
}

// ---- stages ------------------------------------------------------------------------------------------
enum { W_ROCKS = 1, W_ICE, W_VEE, W_SWEEP, W_CIRCLE, W_NEEDLES, W_SPINNERS, W_MINES, W_WARDEN, W_PICKUP, W_CLEAR, W_BOSS };
typedef struct { uint16_t delay; uint8_t wave, arg; } wave_t;

// stage 1, THE SCATTER: rocks, and the Shard's first drones
static const wave_t WAVES1[] = {
    {90, W_ROCKS, 8}, {200, W_VEE, 0}, {200, W_ROCKS, 10}, {160, W_SWEEP, 0}, {130, W_SWEEP, 1},
    {200, W_ROCKS, 12}, {150, W_VEE, 1}, {70, W_VEE, 2}, {220, W_CIRCLE, 0}, {260, W_ROCKS, 18},
    {200, W_SPINNERS, 3}, {160, W_PICKUP, PK_SHIELD}, {120, W_WARDEN, 0}, {300, W_SWEEP, 1}, {90, W_SWEEP, 0},
    {160, W_ROCKS, 12}, {200, W_VEE, 0}, {200, W_CLEAR, 0}, {60, W_BOSS, 0}, {0, 0, 0},
};
// stage 2, GLASS RINGS: ice, and needles that come from behind
static const wave_t WAVES2[] = {
    {90, W_ICE, 10}, {180, W_VEE, 0}, {160, W_NEEDLES, 2}, {220, W_SWEEP, 1}, {110, W_SWEEP, 0},
    {180, W_ICE, 14}, {160, W_CIRCLE, 0}, {220, W_NEEDLES, 3}, {220, W_SPINNERS, 4}, {180, W_PICKUP, PK_LASER},
    {120, W_WARDEN, 1}, {200, W_WARDEN, 2}, {300, W_ICE, 16}, {200, W_VEE, 1}, {60, W_VEE, 2}, {180, W_NEEDLES, 3},
    {200, W_CIRCLE, 0}, {200, W_CLEAR, 0}, {60, W_BOSS, 1}, {0, 0, 0},
};
// stage 3, EMBER VEIL: mines in the cloud, and everything at once
static const wave_t WAVES3[] = {
    {90, W_MINES, 10}, {200, W_VEE, 0}, {120, W_NEEDLES, 2}, {200, W_SWEEP, 0}, {100, W_SWEEP, 1},
    {160, W_MINES, 14}, {120, W_SPINNERS, 4}, {200, W_WARDEN, 0}, {240, W_CIRCLE, 0}, {160, W_NEEDLES, 4},
    {200, W_PICKUP, PK_BOMB}, {100, W_ROCKS, 12}, {120, W_MINES, 12}, {220, W_VEE, 1}, {50, W_VEE, 2},
    {60, W_VEE, 0}, {220, W_WARDEN, 1}, {100, W_WARDEN, 2}, {300, W_PICKUP, PK_SHIELD}, {120, W_CLEAR, 0},
    {60, W_BOSS, 2}, {0, 0, 0},
};
// stage 4, THE HIVE: the Shard's home
static const wave_t WAVES4[] = {
    {90, W_SWEEP, 0}, {90, W_SWEEP, 1}, {160, W_CIRCLE, 0}, {200, W_NEEDLES, 3}, {200, W_SPINNERS, 5},
    {200, W_WARDEN, 0}, {80, W_VEE, 1}, {80, W_VEE, 2}, {220, W_MINES, 14}, {200, W_CIRCLE, 0},
    {160, W_PICKUP, PK_LASER}, {100, W_NEEDLES, 4}, {200, W_SWEEP, 0}, {60, W_SWEEP, 1}, {60, W_SWEEP, 0},
    {200, W_WARDEN, 1}, {60, W_WARDEN, 2}, {300, W_SPINNERS, 6}, {200, W_PICKUP, PK_SHIELD}, {120, W_CIRCLE, 0},
    {200, W_CLEAR, 0}, {60, W_BOSS, 3}, {0, 0, 0},
};

typedef struct {
    const char *name;
    const wave_t *waves;
    uint8_t backdrop, dust_far, dust_near, song;
} stage_t;
static const stage_t STAGES[4] = {
    {"THE SCATTER", WAVES1, C_BLACK, C_GRAY, C_WHITE, SONG_STAGE_A},
    {"GLASS RINGS", WAVES2, C_BLACK, C_LBLUE, C_CYAN, SONG_STAGE_A},
    {"EMBER VEIL", WAVES3, C_BLACK, C_DRED, C_LYELLOW, SONG_STAGE_B},
    {"THE HIVE", WAVES4, C_BLACK, C_MAGENTA, C_LRED, SONG_STAGE_B},
};
static const char *const BOSS_NAME[4] = {"THE BREAKER", "THE LANTERN", "TWIN COILS", "QUEEN SHARD"};

static const wave_t *wave_at;
static int wave_wait, clear_wait, rain_left, rain_kind, rain_timer, scenery_timer;

// ---- sprites' patterns: 16 rows of 16, X a pixel --------------------------------------------------
enum {
    P_RET_BIG, P_RET_SMALL, P_LOCK, P_LASER_NEAR, P_LASER_FAR, P_SHOT_BIG, P_SHOT_SMALL, P_BURST0, P_BURST1,
    P_BURST2, P_BURST3, P_LANCE, P_SPARK, PATTERNS
};
static const char *const ART[PATTERNS][16] = {
    [P_RET_BIG] = {"XXXX........XXXX", "X..............X", "X..............X", "X..............X",
                   "................", "................", "................", ".......XX.......",
                   ".......XX.......", "................", "................", "................",
                   "X..............X", "X..............X", "X..............X", "XXXX........XXXX"},
    [P_RET_SMALL] = {"................", "................", "................", "................",
                     "....XX....XX....", "....X......X....", "................", "................",
                     "................", "................", "....X......X....", "....XX....XX....",
                     "................", "................", "................", "................"},
    [P_LOCK] = {"................", ".......XX.......", "......X..X......", ".....X....X.....",
                "....X......X....", "...X........X...", "..X..........X..", ".X............X.",
                ".X............X.", "..X..........X..", "...X........X...", "....X......X....",
                ".....X....X.....", "......X..X......", ".......XX.......", "................"},
    [P_LASER_NEAR] = {"................", "................", "................", ".......XX.......",
                      "......XXXX......", "......XXXX......", "......XXXX......", "......XXXX......",
                      "......XXXX......", "......XXXX......", "......XXXX......", ".......XX.......",
                      "................", "................", "................", "................"},
    [P_LASER_FAR] = {"................", "................", "................", "................",
                     "................", "................", ".......XX.......", ".......XX.......",
                     ".......XX.......", ".......XX.......", "................", "................",
                     "................", "................", "................", "................"},
    [P_SHOT_BIG] = {"................", "................", "................", "................",
                    "......XXXX......", ".....XXXXXX.....", "....XXX..XXX....", "....XX....XX....",
                    "....XX....XX....", "....XXX..XXX....", ".....XXXXXX.....", "......XXXX......",
                    "................", "................", "................", "................"},
    [P_SHOT_SMALL] = {"................", "................", "................", "................",
                      "................", "................", "......XXXX......", "......X..X......",
                      "......X..X......", "......XXXX......", "................", "................",
                      "................", "................", "................", "................"},
    [P_BURST0] = {"................", "................", "................", "................",
                  "................", ".......X........", "......XXX.......", ".....XXXXX......",
                  "......XXX.......", ".......X........", "................", "................",
                  "................", "................", "................", "................"},
    [P_BURST1] = {"................", "................", "................", ".......X........",
                  "...X...X...X....", "....X.XXX.X.....", ".....XXXXX......", "...XXXX.XXXX....",
                  ".....XXXXX......", "....X.XXX.X.....", "...X...X...X....", ".......X........",
                  "................", "................", "................", "................"},
    [P_BURST2] = {"................", ".......X........", "..X....X....X...", "...X.......X....",
                  "....X.XXX.X.....", "......X.X.......", ".....X...X......", "XXX.X.....X.XXX.",
                  ".....X...X......", "......X.X.......", "....X.XXX.X.....", "...X.......X....",
                  "..X....X....X...", ".......X........", "................", "................"},
    [P_BURST3] = {"X......X......X.", "................", "..X.........X...", "................",
                  "................", "................", "................", "X.............X.",
                  "................", "................", "................", "................",
                  "..X.........X...", "................", "X......X......X.", "................"},
    [P_LANCE] = {"................", "................", "................", "................",
                 "................", ".......X........", "......XXX.......", ".....XXXXX......",
                 "......XXX.......", ".......X........", "................", "................",
                 "................", "................", "................", "................"},
    [P_SPARK] = {"................", "................", "................", "................",
                 ".......X........", ".......X........", "................", ".XXX.......XXX..",
                 "................", ".......X........", ".......X........", "................",
                 "................", "................", "................", "................"},
};

static void patterns(void) {
    for (int n = 0; n < PATTERNS; n++) {
        uint16_t rows[16];
        for (int y = 0; y < 16; y++) {
            rows[y] = 0;
            for (int x = 0; x < 16; x++)
                if (ART[n][y][x] == 'X') rows[y] |= (uint16_t)(0x8000 >> x);
        }
        vid_sprite_pattern(n, rows);
    }
}

// ---- the camera --------------------------------------------------------------------------------
static v3 cam_pos(void) { return v3_make(pl.x * 0.35f, pl.y * 0.35f + 1.4f, -CAM_BACK); }
static m3 ident;

// ---- scoring and messages ---------------------------------------------------------------------
static void popup_at(int x, int y, uint8_t colour, const char *s) {
    int best = 0;
    for (int i = 0; i < 6; i++) {
        if (!popups[i].on) { best = i; break; }
        if (popups[i].t > popups[best].t) best = i;
    }
    popup_t *p = &popups[best];
    p->on = true;
    p->x = (int16_t)x;
    p->y = (int16_t)y;
    p->t = 0;
    p->colour = colour;
    snprintf(p->s, sizeof p->s, "%s", s);
}

static void popup_world(v3 w, uint8_t colour, const char *s) {
    float x, y, z;
    if (!r3d_project(w, &x, &y, &z)) return;
    popup_at((int)clampf(x, 30, 226), (int)clampf(y - 12, 18, 160), colour, s);
}

static void add_score(uint32_t n) {
    score += n;
    if (score > 9999999) score = 9999999;
    if (score >= next_life) {
        next_life += 50000;
        pl.lives++;
        snd_sfx(SFX_1UP);
        popup_at(128, 40, C_LGREEN, "EXTRA LARK");
    }
}

// ---- entities ----------------------------------------------------------------------------------------
static int free_slots(void) {
    int n = 0;
    for (int i = 0; i < ENTS; i++) n += !ent[i].kind;
    return n;
}

static ent_t *spawn(int kind, v3 p, float scale) {
    int i = 0;
    while (i < ENTS && ent[i].kind) i++;
    if (i == ENTS) return NULL;
    ent_t *e = &ent[i];
    memset(e, 0, sizeof *e);
    e->kind = (uint8_t)kind;
    e->id = ++serial;
    if (!e->id) e->id = ++serial;
    e->p = p;
    e->group = -1;
    e->scale = scale;
    const uint8_t hostile = F_SOLID | F_TARGET | F_LOCKABLE;
    switch (kind) {
    case E_ROCK:
    case E_ICE:
        e->m = kind == E_ROCK ? &M_ROCK[rnd(3)] : &M_ICE[rnd(3)];
        e->hp = scale > 1.4f ? 5 : 2;
        e->score = scale > 1.4f ? 50 : 30;
        e->flags = hostile;
        e->chipmat = kind == E_ROCK ? MAT_ROCK : MAT_ICE;
        e->dyaw = frnd(-0.04f, 0.04f);
        e->dpitch = frnd(-0.05f, 0.05f);
        e->droll = frnd(-0.03f, 0.03f);
        break;
    case E_DRONE: e->m = &M_DRONE; e->hp = 1; e->score = 100; e->flags = hostile; e->chipmat = MAT_CRYSTAL; break;
    case E_NEEDLE: e->m = &M_NEEDLE; e->hp = 3; e->score = 200; e->flags = hostile; e->chipmat = MAT_RED; break;
    case E_SPINNER: e->m = &M_SPINNER; e->hp = 4; e->score = 150; e->flags = hostile; e->chipmat = MAT_CYAN; break;
    case E_MINE: e->m = &M_MINE; e->hp = 1; e->score = 50; e->flags = hostile; e->chipmat = MAT_RED; break;
    case E_WARDEN: e->m = &M_RING; e->hp = 12; e->score = 600; e->flags = hostile; e->chipmat = MAT_STEEL; break;
    case E_PICKUP: e->m = &M_CORE; e->flags = 0; e->chipmat = MAT_GLOW; break;
    case E_CHIP: e->m = &M_CHIP; e->flags = 0; break;
    case E_SCENERY: e->m = &M_ROCK[0]; e->flags = 0; break;
    case E_PART: e->m = &M_CORE; e->flags = F_TARGET | F_BOSS; e->ai = AI_PART; break;
    }
    e->r = e->m->radius * scale * 0.85f;
    return e;
}

static void set_model(ent_t *e, const model_t *m, float scale) {
    e->m = m;
    e->scale = scale;
    e->r = m->radius * scale * 0.85f;
}

static int group_new(int size) {
    const int g = next_group++ & 15;
    groups[g] = (group_t){(int8_t)size, 0, (int8_t)size};
    return g;
}

static bool hostile(const ent_t *e) {
    return e->kind >= E_ROCK && e->kind <= E_WARDEN;
}

static void burst(v3 p, int big) {
    int best = 0;
    for (int i = 0; i < 14; i++) {
        if (!bursts[i].on) { best = i; break; }
        if (bursts[i].t > bursts[best].t) best = i;
    }
    bursts[best] = (burst_t){true, p, 0, (uint8_t)big};
}

static void chips(v3 p, uint8_t mat, int n, float spread) {
    if (free_slots() < 14) n = n > 1 ? 1 : n;
    for (int k = 0; k < n; k++) {
        ent_t *c = spawn(E_CHIP, p, frnd(1.2f, 2.4f));
        if (!c) return;
        c->ai = AI_CHIP;
        c->mat = (uint8_t)R3D_MAT(mat);
        c->v = v3_make(frnd(-spread, spread), frnd(-spread, spread), frnd(-spread, spread) - SPEED * 0.4f);
        c->dyaw = frnd(-0.3f, 0.3f);
        c->dpitch = frnd(-0.3f, 0.3f);
        c->arg = (int16_t)(18 + rnd(18));
    }
}

static void explode(v3 p, uint8_t mat, int size) {
    burst(p, size);
    chips(p, mat, size ? 5 : 3, size ? 0.5f : 0.3f);
    snd_sfx(size > 1 ? SFX_BOOM : SFX_EXPLODE);
}

static void spawn_pickup(v3 p, int kind) {
    ent_t *e = spawn(E_PICKUP, p, 1.6f);
    if (!e) return;
    e->ai = AI_PICKUP;
    e->arg = (int16_t)kind;
    if (kind == PK_SHIELD) { set_model(e, &M_CUBE, 1.3f); e->mat = R3D_MAT(MAT_GREEN); }
    else if (kind == PK_LASER) e->mat = R3D_MAT(MAT_CYAN);
    e->dyaw = 0.06f;
    e->dpitch = 0.03f;
}

static void formation_bonus(v3 p) {
    add_score(1000);
    popup_world(p, C_LYELLOW, "+1000");
    const int kind = pl.shield < 60 ? PK_SHIELD : pl.laser < 2 ? PK_LASER : pl.bombs < 5 ? PK_BOMB : PK_SHIELD;
    spawn_pickup(p, kind);
}

static void ent_remove(ent_t *e, bool killed) {
    if (e->group >= 0) {
        group_t *g = &groups[e->group];
        g->left--;
        if (killed) g->killed++;
        if (g->left == 0 && g->killed == g->size && g->size >= 4) formation_bonus(e->p);
    }
    e->kind = E_NONE;
}

static void boss_part_killed(ent_t *e);
static void player_hurt(int dmg);

static bool hurt(ent_t *e, int dmg, int volley);

static void kill(ent_t *e, int volley) {
    add_score(e->score);
    if (volley >= 0) volleys[volley].kills++;
    const v3 p = e->p;
    const int kind = e->kind;
    const float scale = e->scale;
    if (e->flags & F_BOSS) boss_part_killed(e);
    explode(p, e->chipmat, kind == E_WARDEN || (e->flags & F_BOSS) ? 1 : 0);
    if (kind == E_WARDEN) spawn_pickup(p, pl.laser < 2 && rnd(2) ? PK_LASER : rnd(2) ? PK_BOMB : PK_SHIELD);
    ent_remove(e, true);
    if ((kind == E_ROCK || kind == E_ICE) && scale > 1.4f) {
        for (int k = 0; k < 3; k++) {
            ent_t *s = spawn(kind, p, 0.9f);
            if (!s) break;
            const float a = (float)k * 2 * PI / 3 + frnd(0, 1);
            s->v = v3_make(cosf(a) * 0.12f, sinf(a) * 0.12f, -SPEED * 0.8f);
            s->ai = AI_DRIFT;
            s->score = 30;
        }
    }
    if (kind == E_MINE) {                       // a mine takes its neighbours with it
        const uint16_t upto = serial;
        for (int i = 0; i < ENTS; i++) {
            ent_t *o = &ent[i];
            if (!hostile(o) || o->id > upto) continue;
            const v3 d = v3_sub(o->p, p);
            if (v3_dot(d, d) < 49) hurt(o, 3, volley);
        }
        const v3 d = v3_sub(v3_make(pl.x, pl.y, 0), p);
        if (v3_dot(d, d) < 16) player_hurt(12);
    }
}

// A hit: true if it struck something (armour too)
static bool hurt(ent_t *e, int dmg, int volley) {
    if (!(e->flags & F_TARGET) || (e->flags & F_HIDDEN)) return false;
    if (e->flags & F_ARMOR) {
        e->flash = 2;
        snd_sfx(SFX_TINK);
        return true;
    }
    e->hp = (int16_t)(e->hp - dmg);
    e->flash = 4;
    if (e->hp <= 0) kill(e, volley);
    else snd_sfx(SFX_HIT);
    return true;
}

// ---- enemy shots ------------------------------------------------------------------------------------
static void shoot(v3 from, v3 dir, float speed) {
    if (pl.dead || state == S_CLEAR) return;
    for (int i = 0; i < SHOTS; i++)
        if (!shots[i].on) {
            shots[i] = (shot_t){true, from, v3_scale(v3_norm(dir), speed)};
            return;
        }
}

static float shot_speed(void) { return 0.85f + 0.08f * (float)stage; }

// At the Lark, turned by (sx, sy)
static void shoot_at(v3 from, float sx, float sy) {
    if (from.z < 12) return;
    v3 d = v3_norm(v3_sub(v3_make(pl.x + pl.vx * 20, pl.y + pl.vy * 20, 0), from));
    d.x += sx;
    d.y += sy;
    shoot(from, d, shot_speed());
}

static void shoot_spread(v3 from, int n, float gap) {
    for (int k = 0; k < n; k++) shoot_at(from, ((float)k - (float)(n - 1) / 2) * gap, 0);
}

static void shoot_ring(v3 from, int n, float turn, float out) {
    for (int k = 0; k < n; k++) {
        const float a = turn + (float)k * 2 * PI / (float)n;
        shoot(from, v3_make(cosf(a) * out, sinf(a) * out, -1), shot_speed());
    }
}

// ---- waves --------------------------------------------------------------------------------------------
static void spawn_rain(void) {
    const bool big = rnd(10) < 3;
    v3 p = v3_make(frnd(-15, 15), frnd(-9, 10), 190);
    if (rnd(5) < 2) { p.x = pl.x + frnd(-3, 3); p.y = pl.y + frnd(-3, 3); }      // some come at the Lark
    ent_t *e = spawn(rain_kind, p, big ? 1.8f : frnd(0.9f, 1.2f));
    if (!e) return;
    e->ai = AI_DRIFT;
    e->v = v3_make(frnd(-0.04f, 0.04f), frnd(-0.03f, 0.03f), -SPEED * frnd(0.5f, 0.9f));
}

static void wave_start(int w, int arg) {
    switch (w) {
    case W_ROCKS:
    case W_ICE:
    case W_MINES:
        rain_kind = w == W_ROCKS ? E_ROCK : w == W_ICE ? E_ICE : E_MINE;
        rain_left = arg;
        rain_timer = 0;
        break;
    case W_VEE: {
        const float cx = arg == 0 ? 0 : arg == 1 ? -6 : 6, cy = frnd(-2, 3);
        const int g = group_new(5);
        for (int k = 0; k < 5; k++) {
            const int off = k - 2;
            ent_t *e = spawn(E_DRONE, v3_make(cx + (float)off * 2.8f, cy + fabsf((float)off) * 1.4f, 170 + fabsf((float)off) * 8), 1.5f);
            if (!e) break;
            e->ai = AI_PEEL;
            e->v = v3_make(0, 0, -1.25f);
            e->a = 38;
            e->b = off < 0 ? -1.0f : off > 0 ? 1.0f : (rnd(2) ? 1.0f : -1.0f);
            e->group = (int8_t)g;
            e->fire = (int16_t)(30 + k * 12);
        }
        break;
    }
    case W_SWEEP: {
        const float side = arg & 1 ? -1.0f : 1.0f, base = frnd(-3, 4);
        const int g = group_new(6);
        for (int k = 0; k < 6; k++) {
            ent_t *e = spawn(E_DRONE, v3_make(0, 0, 1000), 1.5f);
            if (!e) break;
            e->ai = AI_ARC;
            e->a = side;
            e->b = base;
            e->c = 30;
            e->t = (int16_t)(-k * 12);
            e->flags |= F_HIDDEN;
            e->group = (int8_t)g;
            e->fire = (int16_t)(60 + rnd(60));
        }
        break;
    }
    case W_CIRCLE: {
        const float cx = frnd(-4, 4), cy = frnd(-2, 3);
        const int g = group_new(8);
        for (int k = 0; k < 8; k++) {
            ent_t *e = spawn(E_DRONE, v3_make(cx, cy, 180), 1.5f);
            if (!e) break;
            e->ai = AI_RING;
            e->a = (float)k * PI / 4;
            e->b = cx;
            e->c = cy;
            e->group = (int8_t)g;
        }
        break;
    }
    case W_NEEDLES:
        for (int k = 0; k < arg; k++) {
            ent_t *e = spawn(E_NEEDLE, v3_make(frnd(-14, 14), frnd(-6, 10), -22), 1.6f);
            if (!e) break;
            e->ai = AI_DART;
            e->t = (int16_t)(-k * 25);
            e->flags |= F_HIDDEN;
            e->flags &= (uint8_t)~F_SOLID;
            e->a = frnd(-9, 9);
            e->b = frnd(-4, 7);
            e->c = frnd(42, 60);
            e->arg = 3;
            e->fire = 50;
        }
        break;
    case W_SPINNERS:
        for (int k = 0; k < arg; k++) {
            ent_t *e = spawn(E_SPINNER, v3_make(frnd(-10, 10), frnd(-5, 7), 180 + (float)k * 35), 1.5f);
            if (!e) break;
            e->ai = AI_CHASE;
            e->droll = 0.2f;
        }
        break;
    case W_WARDEN: {
        const float x = arg == 0 ? 0 : arg == 1 ? -7 : 7;
        ent_t *e = spawn(E_WARDEN, v3_make(x, frnd(0, 4), 190), 2.2f);
        if (!e) break;
        e->ai = AI_HOLD;
        e->a = 46;
        e->b = x;
        e->c = e->p.y;
        e->fire = 90;
        e->droll = 0.04f;
        break;
    }
    case W_PICKUP: spawn_pickup(v3_make(frnd(-6, 6), frnd(-3, 4), 170), arg); break;
    }
}

static int hostiles(void) {
    int n = 0;
    for (int i = 0; i < ENTS; i++) n += hostile(&ent[i]);
    return n + rain_left;
}

static void boss_start(int kind);

static void waves_step(void) {
    if (rain_left > 0 && --rain_timer <= 0) {
        if (rain_kind == E_MINE) {
            ent_t *e = spawn(E_MINE, v3_make(frnd(-11, 11), frnd(-6, 8), 180), 1.6f);
            if (e) { e->ai = AI_DRIFT; e->v = v3_make(0, 0, -SPEED * 0.85f); e->dyaw = 0.03f; }
            rain_timer = 12 + rnd(10);
        } else {
            spawn_rain();
            rain_timer = 10 + rnd(12);
        }
        rain_left--;
    }
    if (state != S_PLAY) return;
    if (wave_wait > 0) { wave_wait--; return; }
    const wave_t *w = wave_at;
    if (!w->wave) return;
    if (w->wave == W_CLEAR) {
        if (hostiles() && clear_wait++ < 600) return;
        clear_wait = 0;
    } else if (w->wave == W_BOSS) {
        set_state(S_WARN);
        snd_music(SONG_NONE);
        snd_sfx(SFX_WARN);
    } else {
        wave_start(w->wave, w->arg);
    }
    wave_at++;
    wave_wait = wave_at->delay;
}

// ---- scenery --------------------------------------------------------------------------------------
static void scenery_step(void) {
    if (--scenery_timer > 0) return;
    ent_t *e;
    const float side = rnd(2) ? 1.0f : -1.0f;
    switch (stage) {
    case 1:
    case 2:
        e = spawn(E_SCENERY, v3_make(side * frnd(30, 60), frnd(-25, 25), 320), frnd(2.5f, 4.5f));
        if (!e) return;
        set_model(e, stage == 1 ? &M_ROCK[rnd(3)] : &M_ICE[rnd(3)], e->scale);
        e->dyaw = frnd(-0.01f, 0.01f);
        e->dpitch = frnd(-0.01f, 0.01f);
        scenery_timer = 40 + rnd(40);
        break;
    case 3:     // embers drifting in the veil
        e = spawn(E_SCENERY, v3_make(side * frnd(28, 55), frnd(-25, 25), 320), frnd(1.5f, 3.0f));
        if (!e) return;
        set_model(e, &M_ROCK[rnd(3)], e->scale);
        e->mat = R3D_MAT(MAT_EMBER);
        e->dyaw = frnd(-0.02f, 0.02f);
        e->dpitch = frnd(-0.02f, 0.02f);
        scenery_timer = 50 + rnd(40);
        break;
    case 4:
        if (rnd(3) == 0) {
            e = spawn(E_SCENERY, v3_make(0, 1, 330), 1.5f);
            if (!e) return;
            set_model(e, &M_GATE, 1.5f);
            e->droll = 0.01f;
            scenery_timer = 90;
        } else {
            e = spawn(E_SCENERY, v3_make(side * frnd(14, 34), -16, 330), frnd(2.0f, 3.5f));
            if (!e) return;
            set_model(e, &M_SPIRE, e->scale);
            e->dyaw = 0.01f;
            scenery_timer = 25 + rnd(20);
        }
        break;
    }
}

// ---- bosses ---------------------------------------------------------------------------------------
#define PARTS 24
static struct {
    int kind, phase, t, dying, nparts, timer;
    int8_t part[PARTS];
    uint16_t pid[PARTS];
    int16_t hp_max;
    v3 centre;
    float spin, rate;
    // the coils
    v3 trail[2][64];
    int trail_at[2];
    int8_t head[2];
    int seg_from[2], seg_n;
    int pop_timer[2];
} boss;
static bool boss_on;

static ent_t *bpart(int k) {
    if (k < 0 || k >= boss.nparts || boss.part[k] < 0) return NULL;
    ent_t *e = &ent[boss.part[k]];
    return e->kind == E_PART && e->id == boss.pid[k] ? e : NULL;
}

static int add_part(const model_t *m, float scale, int hp, uint8_t flags, uint16_t sc, uint8_t chipmat) {
    if (boss.nparts >= PARTS) return -1;
    ent_t *e = spawn(E_PART, v3_make(0, 0, 300), scale);
    if (!e) return -1;
    set_model(e, m, scale);
    e->hp = (int16_t)hp;
    e->flags |= flags;
    e->score = sc;
    e->chipmat = chipmat;
    const int k = boss.nparts++;
    boss.part[k] = (int8_t)(e - ent);
    boss.pid[k] = e->id;
    if (flags & F_VITAL) boss.hp_max = (int16_t)(boss.hp_max + hp);
    return k;
}

static int boss_hp(void) {
    int n = 0;
    for (int k = 0; k < boss.nparts; k++) {
        const ent_t *e = bpart(k);
        if (e && (e->flags & F_VITAL)) n += e->hp;
    }
    return n;
}

// Parts 0.. of each boss: 0 is its heart
static void boss_start(int kind) {
    memset(&boss, 0, sizeof boss);
    boss_on = true;
    boss.kind = kind;
    boss.centre = v3_make(0, 2, 240);
    const uint8_t L = F_LOCKABLE | F_SOLID | F_VITAL;
    switch (kind) {
    case 0:     // THE BREAKER: a gold heart in a turning ring of eight crystals
        add_part(&M_BOSS_CORE, 2.4f, 70, L | F_ARMOR, 5000, MAT_GOLD);
        for (int k = 0; k < 8; k++) add_part(&M_DRONE, 3.0f, 6, L, 300, MAT_CRYSTAL);
        break;
    case 1:     // THE LANTERN: a tall turning crystal with four windows that fire
        add_part(&M_LANTERN, 3.2f, 70, L | F_ARMOR, 6000, MAT_ICE);
        for (int k = 0; k < 4; k++) add_part(&M_PANEL, 3.0f, 10, L, 500, MAT_GLOW);
        break;
    case 2:     // TWIN COILS: two heads, each dragging a body that shrugs off lasers
        for (int h = 0; h < 2; h++) {
            boss.head[h] = (int8_t)add_part(&M_NEEDLE, 3.6f, 45, L, 4000, MAT_RED);
            ent_t *e = bpart(boss.head[h]);
            if (e) e->mat = h ? R3D_MAT(MAT_GOLD) : 0;
        }
        boss.seg_from[0] = boss.nparts;
        for (int k = 0; k < 9; k++) add_part(&M_CUBE, 2.4f, 1, F_SOLID | F_ARMOR, 100, MAT_EMBER);
        boss.seg_from[1] = boss.nparts;
        for (int k = 0; k < 9; k++) add_part(&M_CUBE, 2.4f, 1, F_SOLID | F_ARMOR, 100, MAT_EMBER);
        boss.seg_n = 9;
        for (int h = 0; h < 2; h++)
            for (int i = 0; i < 64; i++) boss.trail[h][i] = boss.centre;
        break;
    case 3: {   // QUEEN SHARD: a crystal heart, a great ring, and six nodes that guard her
        add_part(&M_BOSS_CORE, 2.8f, 120, L | F_ARMOR, 10000, MAT_CRYSTAL);
        ent_t *q = bpart(0);
        if (q) q->mat = R3D_MAT(MAT_CRYSTAL);
        add_part(&M_RING, 10.0f, 1, F_ARMOR, 0, MAT_STEEL);
        ent_t *r = bpart(1);
        if (r) r->flags &= (uint8_t)~F_TARGET;
        for (int k = 0; k < 6; k++) add_part(&M_CORE, 2.6f, 8, L, 400, MAT_GLOW);
        break;
    }
    }
    boss.rate = 1;
}

static void boss_part_killed(ent_t *e) {
    (void)e;
    snd_sfx(SFX_EXPLODE);
}

static float ease(float t) { t = clampf(t, 0, 1); return t * t * (3 - 2 * t); }

// The heart's place: in from far away, then its own path
static void boss_move(float x_amp, float y_amp, float z, float speed) {
    const float in = ease((float)boss.t / 200.0f);
    const float tt = (float)boss.t * speed;
    boss.centre = v3_make(x_amp * sinf(tt * 0.010f) * in, 1.5f + y_amp * sinf(tt * 0.017f) * in, 240 + (z - 240) * in);
}

static void boss_breaker(void) {
    ent_t *core = bpart(0);
    if (!core) return;
    boss_move(7, 3, 38, boss.phase ? 1.6f : 1);
    core->p = boss.centre;
    core->yaw += 0.012f;
    core->pitch += 0.007f;
    boss.spin += boss.phase ? 0 : 0.014f;
    int left = 0;
    for (int k = 1; k <= 8; k++) {
        ent_t *c = bpart(k);
        if (!c) continue;
        left++;
        if (c->ai != AI_PART) continue;
        const float a = boss.spin + (float)(k - 1) * PI / 4;
        c->p = v3_add(boss.centre, v3_make(14 * cosf(a), 14 * sinf(a), 0));
        c->roll = a + PI / 2;
    }
    if (boss.t < 200) return;
    // a crystal breaks away and dives at the Lark
    if (!boss.phase && ++boss.timer >= 110 - stage * 4) {
        boss.timer = 0;
        int tries = 8;
        while (tries--) {
            ent_t *c = bpart(1 + rnd(8));
            if (c && c->ai == AI_PART) {
                c->ai = AI_DIVE;
                c->v = v3_make(0, 0, -0.3f);
                c->t = 0;
                break;
            }
        }
    }
    if (!left && !boss.phase) {
        boss.phase = 1;
        core->flags &= (uint8_t)~F_ARMOR;
        popup_at(128, 60, C_LRED, "CORE OPEN");
    }
    if (boss.t % (boss.phase ? 55 : 120) == 0) {
        if (boss.phase && (boss.t / 55) % 2) shoot_ring(core->p, 10, (float)boss.t * 0.1f, 0.22f);
        else shoot_spread(core->p, boss.phase ? 5 : 3, 0.1f);
    }
}

static void boss_lantern(void) {
    ent_t *body = bpart(0);
    if (!body) return;
    float z = 42;
    if (boss.phase) {           // the charge: in close, a ring of shots, and back
        const int c = boss.t % 260;
        if (c < 120) z = 42 - 26 * sinf((float)c / 120.0f * PI);
        if (c == 60) shoot_ring(body->p, 12, (float)boss.t, 0.3f);
    }
    boss_move(8, 2, z, 1);
    if (boss.phase) boss.centre.z = boss.t > 200 ? z : boss.centre.z;
    body->p = boss.centre;
    boss.spin += boss.phase ? 0.03f : 0.012f;
    body->yaw = boss.spin;
    int left = 0;
    for (int k = 1; k <= 4; k++) {
        ent_t *w = bpart(k);
        if (!w) continue;
        left++;
        const float a = boss.spin + (float)(k - 1) * PI / 2;
        const v3 d = v3_make(-sinf(a), 0, -cosf(a));
        w->p = v3_add(boss.centre, v3_scale(d, 5.6f));
        w->yaw = a;
        // a window facing the Lark fires
        if (boss.t > 200 && d.z < -0.75f && ++w->fire >= 40 - stage * 2) {
            w->fire = 0;
            shoot_spread(w->p, 3, 0.07f);
        }
        // one turned away can't be hit
        if (d.z > 0.2f) w->flags |= F_ARMOR;
        else w->flags &= (uint8_t)~F_ARMOR;
    }
    if (!left && !boss.phase) {
        boss.phase = 1;
        body->flags &= (uint8_t)~F_ARMOR;
        popup_at(128, 60, C_LRED, "LANTERN BARE");
    }
    if (boss.phase && boss.t % 70 == 0) shoot_spread(body->p, 3, 0.12f);
}

static void boss_coils(void) {
    boss.timer++;
    int alive = 0;
    for (int h = 0; h < 2; h++) {
        ent_t *head = bpart(boss.head[h]);
        if (head) {
            alive++;
            const float rage = bpart(boss.head[!h]) ? 1.0f : 1.6f;
            const float ph = (float)h * PI, tt = (float)boss.t * rage;
            const float in = ease((float)boss.t / 200.0f);
            const v3 old = head->p;
            head->p = v3_make(13 * sinf(tt * 0.017f + ph) * in, 1.5f + 6 * sinf(tt * 0.023f + ph * 0.5f) * in,
                              240 + (36 + 12 * sinf(tt * 0.011f + ph) - 240) * in);
            v3 d = v3_sub(head->p, old);
            if (v3_dot(d, d) > 1e-4f) {
                d = v3_norm(d);
                head->pitch = asinf(clampf(d.y, -1, 1));
                head->yaw = atan2f(-d.x, -d.z);
            }
            const v3 last = v3_sub(head->p, boss.trail[h][boss.trail_at[h]]);
            if (v3_dot(last, last) >= 1.0f) {
                boss.trail_at[h] = (boss.trail_at[h] + 1) & 63;
                boss.trail[h][boss.trail_at[h]] = head->p;
            }
            if (boss.t > 200 && boss.t % (int)(90 / rage) == h * 30) shoot_spread(head->p, 3, 0.09f);
        } else if (boss.pop_timer[h] < boss.seg_n) {
            // its body comes apart, a piece at a time
            if (boss.timer % 7 == 0) {
                ent_t *s = bpart(boss.seg_from[h] + boss.pop_timer[h]);
                if (s) { explode(s->p, MAT_EMBER, 0); add_score(100); ent_remove(s, true); }
                boss.pop_timer[h]++;
            }
        }
        for (int k = 0; k < boss.seg_n; k++) {
            ent_t *s = bpart(boss.seg_from[h] + k);
            if (!s) continue;
            if (head) s->p = boss.trail[h][(boss.trail_at[h] - (k + 1) * 4) & 63];
            s->yaw += 0.03f;
            s->roll += 0.02f;
        }
    }
    if (!alive) boss.phase = 9;
}

static void boss_queen(void) {
    ent_t *q = bpart(0), *ring = bpart(1);
    if (!q) return;
    const float speed = boss.phase == 2 ? 2.2f : 1;
    boss_move(boss.phase == 2 ? 9 : 5, 3, 42, speed);
    q->p = boss.centre;
    q->yaw += 0.01f;
    q->pitch += 0.006f;
    boss.spin += 0.01f;
    if (ring) {
        ring->p = boss.centre;
        ring->roll = boss.spin * 0.5f;
        ring->pitch = 0.5f * sinf((float)boss.t * 0.01f);
    }
    int left = 0;
    for (int k = 2; k < 8; k++) {
        ent_t *n = bpart(k);
        if (!n) continue;
        left++;
        const float a = boss.spin + (float)(k - 2) * PI / 3;
        n->p = v3_add(boss.centre, v3_make(13.5f * cosf(a), 13.5f * sinf(a), 0));
        n->yaw += 0.05f;
        if (boss.t > 200 && (boss.t + k * 37) % 150 == 0) shoot_at(n->p, 0, 0);
    }
    if (boss.t < 200) return;
    if (!left && !boss.phase) {
        boss.phase = 1;
        q->flags &= (uint8_t)~F_ARMOR;
        popup_at(128, 60, C_LRED, "THE QUEEN IS OPEN");
    }
    if (boss.phase && q->hp < 50 && boss.phase < 2) {
        boss.phase = 2;
        popup_at(128, 60, C_LRED, "SHE IS ANGRY");
    }
    if (boss.phase) {
        const int c = boss.t % 300;
        if (c < 150 && c % (boss.phase == 2 ? 5 : 7) == 0) {
            const float a = (float)boss.t * 0.13f;
            shoot(q->p, v3_make(cosf(a) * 0.25f, sinf(a) * 0.25f, -1), shot_speed() * 0.9f);
            shoot(q->p, v3_make(-cosf(a) * 0.25f, -sinf(a) * 0.25f, -1), shot_speed() * 0.9f);
        }
        if (c == 200 || (boss.phase == 2 && c == 250)) shoot_spread(q->p, 5, 0.08f);
        if (c == 220) wave_start(W_VEE, (uint8_t)rnd(3));
    }
}

static void boss_over(void);

static void boss_step(void) {
    if (!boss_on) return;
    boss.t++;
    if (boss.dying) {
        boss.dying++;
        if (boss.dying % 6 == 0) {
            const v3 at = v3_add(boss.centre, v3_make(frnd(-7, 7), frnd(-5, 5), frnd(-3, 3)));
            burst(at, 1);
            chips(at, MAT_GOLD, 2, 0.6f);
            snd_sfx(SFX_EXPLODE);
        }
        if (boss.dying == 120) boss_over();
        return;
    }
#ifdef NW_TEST_CLEAR
    if (boss.t == 420) {                                // (tests: the boss gives up)
        for (int k = 0; k < boss.nparts; k++) { ent_t *e = bpart(k); if (e) ent_remove(e, true); }
        if (boss.kind == 2) { boss.phase = 9; boss.pop_timer[0] = boss.pop_timer[1] = boss.seg_n; }
    }
#endif
    switch (boss.kind) {
    case 0: boss_breaker(); break;
    case 1: boss_lantern(); break;
    case 2: boss_coils(); break;
    case 3: boss_queen(); break;
    }
    // beaten: the heart is gone (or both heads)
    const bool beaten = boss.kind == 2 ? boss.phase == 9 && boss.pop_timer[0] >= boss.seg_n && boss.pop_timer[1] >= boss.seg_n
                                       : !bpart(0);
    if (beaten) {
        boss.dying = 1;
        for (int i = 0; i < SHOTS; i++) shots[i].on = false;
        snd_music(SONG_NONE);
        snd_sfx(SFX_BOOM);
    }
}

static void boss_over(void) {
    for (int k = 0; k < boss.nparts; k++) {
        ent_t *e = bpart(k);
        if (e) { burst(e->p, 1); ent_remove(e, true); }
    }
    explode(boss.centre, MAT_GLOW, 2);
    white_flash = 24;
    boss_on = false;
    if (state == S_BOSS) set_state(S_CLEAR);           // (not if the Lark went down with it: that's game over)
}

// ---- the Lark's weapons --------------------------------------------------------------------------
static void fire_lasers(void) {
    const int power = pl.laser >= 2 ? 2 : 1;
    const int n = pl.laser ? 2 : 1;
    for (int k = 0; k < n; k++) {
        for (int i = 0; i < 16; i++)
            if (!lasers[i].on) {
                const float x = n == 1 ? 0 : (k ? 1.3f : -1.3f);
                lasers[i] = (laser_t){true, v3_make(pl.x + x, pl.y - 0.1f, 2.0f), 48, (uint8_t)power};
                pl.fired++;
                break;
            }
    }
    snd_sfx(SFX_LASER);
}

static void lasers_step(void) {
    for (int i = 0; i < 16; i++) {
        laser_t *l = &lasers[i];
        if (!l->on) continue;
        l->p.z += 4.0f;
        if (!--l->life) { l->on = false; continue; }
        for (int j = 0; j < ENTS; j++) {
            ent_t *e = &ent[j];
            if (!e->kind || !(e->flags & F_TARGET) || (e->flags & F_HIDDEN)) continue;
            const float r = e->r + 0.5f;
            if (e->p.z - e->r > l->p.z + 1 || e->p.z + e->r < l->p.z - 5.5f) continue;
            const float dx = e->p.x - l->p.x, dy = e->p.y - l->p.y;
            if (dx * dx + dy * dy > r * r) continue;
            if (hurt(e, l->power, -1)) {
                if (!(e->flags & F_ARMOR)) pl.hit++;
                l->on = false;
                burst(l->p, 0);
                break;
            }
        }
    }
}

static int find_lock(void) {
    float rx1, ry1, rx2, ry2, z;
    const bool a = r3d_project(v3_make(pl.x, pl.y, 24), &rx1, &ry1, &z);
    const bool b = r3d_project(v3_make(pl.x, pl.y, 70), &rx2, &ry2, &z);
    int best = -1;
    float best_d = 36 * 36;
    for (int i = 0; i < ENTS; i++) {
        const ent_t *e = &ent[i];
        if (!e->kind || !(e->flags & F_LOCKABLE) || (e->flags & (F_LOCKED | F_HIDDEN | F_ARMOR))) continue;
        if (e->p.z < 8 || e->p.z > 170) continue;
        float x, y;
        if (!r3d_project(e->p, &x, &y, &z)) continue;
        if (x < 0 || x > 255 || y < 0 || y > 191) continue;
        float d = 1e9f;
        if (a) d = (x - rx1) * (x - rx1) + (y - ry1) * (y - ry1);
        if (b) {
            const float d2 = (x - rx2) * (x - rx2) + (y - ry2) * (y - ry2);
            if (d2 < d) d = d2;
        }
        // and along the line between the two marks
        if (a && b) {
            const float lx = rx2 - rx1, ly = ry2 - ry1, l2 = lx * lx + ly * ly;
            if (l2 > 1) {
                const float t = clampf(((x - rx1) * lx + (y - ry1) * ly) / l2, 0, 1);
                const float px = rx1 + lx * t - x, py = ry1 + ly * t - y, d3 = px * px + py * py;
                if (d3 < d) d = d3;
            }
        }
        if (d < best_d) { best_d = d; best = i; }
    }
    return best;
}

static void lances_launch(void) {
    if (!nlocks) return;
    const int v = volley_next++ & 3;
    volleys[v] = (volley_t){0, 0, 0};
    for (int k = 0; k < nlocks; k++) {
        ent_t *e = &ent[locks[k]];
        const bool alive = e->kind && e->id == lock_id[k];
        if (alive) e->flags &= (uint8_t)~F_LOCKED;
        for (int i = 0; i < 6; i++)
            if (!lances[i].on) {
                const float side = (float)k - (float)(nlocks - 1) / 2;
                lances[i] = (lance_t){true, v3_make(pl.x, pl.y, 1), v3_make(side * 0.35f, 0.5f, 0.6f), locks[k], lock_id[k],
                                      (int8_t)v, 110};
                volleys[v].launched++;
                break;
            }
    }
    nlocks = 0;
    snd_sfx(SFX_LANCE);
}

static void volley_done(int v) {
    volley_t *w = &volleys[v];
    if (++w->resolved < w->launched) return;
    if (w->kills >= 2) {
        const uint32_t bonus = 100u << (w->kills - 1);
        add_score(bonus);
        char s[20];
        snprintf(s, sizeof s, "CHAIN %d +%lu", w->kills, (unsigned long)bonus);
        popup_at(128, 34, w->kills >= 5 ? C_LRED : C_LYELLOW, s);
    }
}

static void lances_step(void) {
    for (int i = 0; i < 6; i++) {
        lance_t *l = &lances[i];
        if (!l->on) continue;
        ent_t *e = &ent[l->target];
        const bool alive = e->kind && e->id == l->tid && !(e->flags & F_HIDDEN);
        const float speed = 1.6f + (110 - l->life) * 0.04f;
        if (alive) {
            const v3 d = v3_norm(v3_sub(e->p, l->p));
            l->v = v3_add(v3_scale(l->v, 0.8f), v3_scale(d, 0.2f * speed));
            l->v = v3_scale(v3_norm(l->v), speed);
        } else {
            l->v.z = fmaxf(l->v.z, 2.0f);
        }
        l->p = v3_add(l->p, l->v);
        if (alive) {
            const v3 d = v3_sub(e->p, l->p);
            if (v3_dot(d, d) < (e->r + 1.2f) * (e->r + 1.2f)) {
                hurt(e, 6, l->volley);
                burst(l->p, 0);
                l->on = false;
                volley_done(l->volley);
                continue;
            }
        }
        if (!--l->life || l->p.z > 260) {
            l->on = false;
            volley_done(l->volley);
        }
    }
}

// ---- the Lark ----------------------------------------------------------------------------------------
static void player_lost(void) {
    explode(v3_make(pl.x, pl.y, 0), MAT_GOLD, 2);
    burst(v3_make(pl.x + 1, pl.y, 0), 1);
    pl.dead = 1;
    nlocks = 0;
    locking = false;
    hurt_flash = 20;
}

static void player_hurt(int dmg) {
    if (pl.inv || pl.skip || pl.dead || state == S_CLEAR || state == S_END || state == S_OVER) return;
#ifdef NW_TEST_FRAIL
    if (stage < NW_TEST_FRAIL) return;                  // (tests: untouchable until then)
#endif
    pl.shield -= dmg;
    pl.damaged = true;
    pl.inv = 70;
    hurt_flash = 10;
    snd_sfx(SFX_HURT);
    if (pl.shield <= 0) {
        pl.shield = 0;
        player_lost();
    }
}

static void collect(ent_t *e) {
    snd_sfx(SFX_PICKUP);
    const v3 at = e->p;
    switch (e->arg) {
    case PK_SHIELD:
        pl.shield = pl.shield + 40 > 100 ? 100 : pl.shield + 40;
        popup_world(at, C_LGREEN, "SHIELD");
        break;
    case PK_LASER:
        if (pl.laser < 2) {
            pl.laser++;
            popup_world(at, C_CYAN, pl.laser == 1 ? "TWIN LASER" : "HOT LASER");
        } else {
            add_score(2000);
            popup_world(at, C_CYAN, "+2000");
        }
        break;
    case PK_BOMB:
        if (pl.bombs < 5) {
            pl.bombs++;
            popup_world(at, C_LYELLOW, "NOVA +1");
        } else {
            add_score(2000);
            popup_world(at, C_LYELLOW, "+2000");
        }
        break;
    }
    ent_remove(e, false);
}

static void nova(void) {
    pl.bombs--;
    bomb_t = 48;
    snd_sfx(SFX_BOMB);
    for (int i = 0; i < SHOTS; i++) shots[i].on = false;
    const uint16_t upto = serial;
    for (int i = 0; i < ENTS; i++) {
        ent_t *e = &ent[i];
        if (!e->kind || e->id > upto || !(e->flags & F_TARGET)) continue;
        if (e->p.z < -2 || e->p.z > 140) continue;
        hurt(e, e->flags & F_BOSS ? 8 : 12, -1);
    }
}

static void player_step(const game_input_t *in) {
    if (pl.dead) {
        if (++pl.dead >= 140) {
            if (pl.lives <= 0) {
                if (state != S_OVER) {
                    set_state(S_OVER);
                    snd_music(SONG_OVER);
                }
                return;
            }
            pl.lives--;
            pl.dead = 0;
            pl.shield = 100;
            pl.inv = 150;
            pl.laser = pl.laser ? pl.laser - 1 : 0;
            if (pl.bombs < 2) pl.bombs = 2;
            pl.x = pl.y = pl.vx = pl.vy = 0;
        }
        return;
    }
    if (pl.inv) pl.inv--;
    if (pl.skip_cool) pl.skip_cool--;
    if (pl.tap_l) pl.tap_l--;
    if (pl.tap_r) pl.tap_r--;
    // a phase skip: a double tap left or right (or a pad's shoulder button)
    int skip = in->skip;
    if (in->pressed & CVIN_LEFT) { if (pl.tap_l) skip = -1; pl.tap_l = 14; }
    if (in->pressed & CVIN_RIGHT) { if (pl.tap_r) skip = 1; pl.tap_r = 14; }
    if (skip && !pl.skip && !pl.skip_cool) {
        pl.skip = 18;
        pl.skip_dir = skip;
        pl.skip_cool = 45;
        pl.ghost_x = pl.x;
        pl.ghost_y = pl.y;
        pl.tap_l = pl.tap_r = 0;
        snd_sfx(SFX_PHASE);
    }
    float tx, ty;
    if (in->analog) {
        tx = in->ax;
        ty = in->ay;
    } else {
        tx = (float)(!!(in->held & CVIN_RIGHT) - !!(in->held & CVIN_LEFT));
        ty = (float)(!!(in->held & CVIN_UP) - !!(in->held & CVIN_DOWN));
    }
    if (rec->invert) ty = -ty;
    const float MAX = 0.36f;
    pl.vx += (tx * MAX - pl.vx) * 0.16f;
    pl.vy += (ty * MAX - pl.vy) * 0.16f;
    if (pl.skip) {
        pl.vx = (float)pl.skip_dir * 0.2f * (float)pl.skip / 6.0f;
        if (!--pl.skip) pl.vx = (float)pl.skip_dir * 0.3f;
    }
    pl.x += pl.vx;
    pl.y += pl.vy;
    if (pl.x < -BOUND_X) { pl.x = -BOUND_X; pl.vx = 0; }
    if (pl.x > BOUND_X) { pl.x = BOUND_X; pl.vx = 0; }
    if (pl.y < BOUND_LO) { pl.y = BOUND_LO; pl.vy = 0; }
    if (pl.y > BOUND_HI) { pl.y = BOUND_HI; pl.vy = 0; }
    if (state == S_CLEAR || state == S_END) return;
    // the laser
    if (pl.fire_cool) pl.fire_cool--;
    if ((in->held & CVIN_FIRE_L) && !pl.fire_cool) {
        fire_lasers();
        pl.fire_cool = pl.laser >= 2 ? 5 : 7;
    }
    // locks, while the right button is held; the lances when it's let go
    if (in->held & CVIN_FIRE_R) {
        if (!locking) { locking = true; lock_timer = 4; }
        if (++lock_timer >= 6 && nlocks < 6) {
            const int i = find_lock();
            if (i >= 0) {
                ent[i].flags |= F_LOCKED;
                locks[nlocks] = (int8_t)i;
                lock_id[nlocks] = ent[i].id;
                nlocks++;
                lock_timer = 0;
                snd_sfx(SFX_LOCK);
            }
        }
    } else if (locking) {
        locking = false;
        lances_launch();
    }
    if (in->key == CVIN_STAR && pl.bombs > 0 && !bomb_t) nova();
}

// ---- everything else, a tick ------------------------------------------------------------------------
static void ent_step(ent_t *e) {
    e->t++;
    if (e->flash) e->flash--;
    if (e->t < 0) return;
    if (e->flags & F_HIDDEN) e->flags &= (uint8_t)~F_HIDDEN;
    const float tt = (float)e->t;
    switch (e->ai) {
    case AI_DRIFT: e->p = v3_add(e->p, e->v); break;
    case AI_PEEL:
        e->p = v3_add(e->p, e->v);
        if (e->p.z < e->a) { e->v.x += e->b * 0.035f; e->v.y += 0.012f; }
        if (stage >= 2 && e->fire && !--e->fire && e->p.z > 40) shoot_at(e->p, 0, 0);
        e->roll += 0.05f;
        break;
    case AI_ARC:
        e->p = v3_make(e->a * (-34 + 0.5f * tt), e->b + 3 * sinf(tt * 0.06f), e->c - 0.04f * tt);
        e->roll = e->a * 0.6f;
        if (e->fire && !--e->fire && fabsf(e->p.x) < 14) shoot_at(e->p, 0, 0);
        if (e->t > 150) { ent_remove(e, false); return; }
        break;
    case AI_RING: {
        const float a = e->a + tt * 0.035f;
        e->p = v3_make(e->b + 7 * cosf(a), e->c + 6 * sinf(a), 180 - tt * 1.05f);
        e->roll = a;
        break;
    }
    case AI_DART:
        e->p = v3_add(e->p, v3_scale(v3_sub(v3_make(e->a, e->b, e->c), e->p), 0.06f));
        e->roll = (e->a - e->p.x) * 0.1f;
        if (e->t == 40) e->flags |= F_SOLID;
        if (e->arg > 0 && e->t % 80 == 79) {
            if (--e->arg) { e->a = frnd(-9, 9); e->b = frnd(-4, 7); e->c = frnd(38, 60); }
            else { e->b += 18; e->c = 280; }
        }
        if (e->t % 80 == 30) shoot_at(e->p, 0, 0);
        break;
    case AI_CHASE:
        e->p.z -= 0.75f;
        if (e->p.z > 16) {
            e->p.x += (pl.x - e->p.x) * 0.012f;
            e->p.y += (pl.y - e->p.y) * 0.012f;
        }
        break;
    case AI_HOLD:
        if (e->t < 700) {
            if (e->p.z > e->a) e->p.z -= (e->p.z - e->a) * 0.03f + 0.2f;
            e->p.x = e->b + 5 * sinf(tt * 0.015f);
            e->p.y = e->c + 2 * sinf(tt * 0.023f);
            if (--e->fire <= 0 && e->p.z < 70) {
                e->fire = (int16_t)(85 - stage * 6);
                shoot_spread(e->p, 3, 0.11f);
            }
        } else {
            e->p.z += 1.2f;
            e->p.y += 0.1f;
        }
        break;
    case AI_PICKUP:
        e->p.z -= SPEED * 0.5f;
        if (e->p.z < 30 && !pl.dead) {
            e->p.x += (pl.x - e->p.x) * 0.06f;
            e->p.y += (pl.y - e->p.y) * 0.06f;
        }
        break;
    case AI_CHIP:
        e->p = v3_add(e->p, e->v);
        e->v = v3_scale(e->v, 0.96f);
        if (--e->arg <= 0) { ent_remove(e, false); return; }
        break;
    case AI_DIVE: {
        const float speed = 1.5f;
        if (e->p.z > 14) {
            const v3 d = v3_norm(v3_sub(v3_make(pl.x, pl.y, 0), e->p));
            e->v = v3_add(v3_scale(e->v, 0.9f), v3_scale(d, 0.1f * speed));
        }
        e->p = v3_add(e->p, e->v);
        e->roll += 0.2f;
        break;
    }
    case AI_PART: break;
    }
    e->yaw += e->dyaw;
    e->pitch += e->dpitch;
    e->roll += e->droll;
    if (e->kind == E_SCENERY) {
        e->p.z -= SPEED;
        if (e->p.z < -40) ent_remove(e, false);
        return;
    }
    if (e->p.z < -14 || e->p.z > 400 || fabsf(e->p.x) > 70 || fabsf(e->p.y) > 60) {
        if (e->ai == AI_PART || e->ai == AI_DIVE) {
            if (e->ai == AI_DIVE) { e->kind = E_NONE; }  // a diving crystal that missed is gone
            return;
        }
        ent_remove(e, false);
    }
}

static void collisions(void) {
    if (pl.dead) return;
    const v3 me = v3_make(pl.x, pl.y, 0);
    for (int i = 0; i < SHOTS; i++) {
        shot_t *s = &shots[i];
        if (!s->on) continue;
        if (fabsf(s->p.z) < 1.3f) {
            const float dx = s->p.x - me.x, dy = s->p.y - me.y;
            if (dx * dx + dy * dy < 1.25f * 1.25f && !pl.inv && !pl.skip) {
                s->on = false;
                player_hurt(10);
            }
        }
    }
    for (int i = 0; i < ENTS; i++) {
        ent_t *e = &ent[i];
        if (!e->kind || (e->flags & F_HIDDEN)) continue;
        const float r = e->r + SHIP_R;
        if (fabsf(e->p.z) > r) continue;
        const float dx = e->p.x - me.x, dy = e->p.y - me.y;
        if (dx * dx + dy * dy > r * r) continue;
        if (e->kind == E_PICKUP) { collect(e); continue; }
        if (!(e->flags & F_SOLID) || pl.inv || pl.skip) continue;
        const int dmg = e->flags & F_BOSS ? 25 : e->kind == E_ROCK || e->kind == E_ICE ? (e->scale > 1.4f ? 25 : 14) : 15;
        player_hurt(dmg);
        if (!(e->flags & F_BOSS)) hurt(e, 20, -1);
        else if (e->ai == AI_DIVE) { explode(e->p, e->chipmat, 0); e->kind = E_NONE; }
    }
}

static void shots_step(void) {
    for (int i = 0; i < SHOTS; i++) {
        shot_t *s = &shots[i];
        if (!s->on) continue;
        s->p = v3_add(s->p, s->v);
        if (s->p.z < -14 || s->p.z > 300 || fabsf(s->p.x) > 60 || fabsf(s->p.y) > 50) s->on = false;
    }
}

static void dust_step(void) {
    for (int i = 0; i < DUST; i++) {
        dust[i].z -= SPEED * 1.4f;
        if (dust[i].z < 2) dust[i] = v3_make(frnd(-40, 40), frnd(-30, 30), frnd(180, 230));
    }
}

static void effects_step(void) {
    for (int i = 0; i < 14; i++)
        if (bursts[i].on && ++bursts[i].t >= (bursts[i].big ? 24 : 12)) bursts[i].on = false;
    for (int i = 0; i < 6; i++)
        if (popups[i].on && ++popups[i].t >= 75) popups[i].on = false;
    if (bomb_t) bomb_t--;
    if (hurt_flash) hurt_flash--;
    if (white_flash) white_flash--;
}

static void clear_world(void) {
    memset(ent, 0, sizeof ent);
    memset(shots, 0, sizeof shots);
    memset(lasers, 0, sizeof lasers);
    memset(lances, 0, sizeof lances);
    memset(bursts, 0, sizeof bursts);
    memset(popups, 0, sizeof popups);
    nlocks = 0;
    locking = false;
    boss_on = false;
    rain_left = 0;
}

static void stage_start(int n) {
    stage = n;
    clear_world();
    wave_at = STAGES[n - 1].waves;
#ifdef NW_TEST_BOSS
    while (wave_at->wave != W_CLEAR) wave_at++;         // (tests: straight to the boss)
#endif
    wave_wait = wave_at->delay;
    clear_wait = 0;
    scenery_timer = 1;
    pl.damaged = false;
    pl.fired = pl.hit = 0;
    set_state(S_INTRO);
    snd_music(STAGES[n - 1].song);
    if (n > rec->reached) { rec->reached = (uint8_t)n; rec_changed = true; }
}

static void game_start(int first) {
    memset(&pl, 0, sizeof pl);
    pl.shield = 100;
    pl.lives = 2;
    pl.bombs = 3;
    pl.laser = first > 1 ? 1 : 0;
#ifdef NW_TEST_FRAIL
    pl.lives = 0;                                       // (tests: a quick game over)
#endif
    score = 0;
    next_life = 30000;
    paused = false;
    stage_start(first);
}

static int rank_of(uint32_t s) {
    for (int i = 0; i < HISCORES; i++)
        if (s > rec->table[i].score) return i;
    return -1;
}

static void game_over_next(void) {
    entry_rank = rank_of(score);
    if (entry_rank >= 0) {
        set_state(S_ENTRY);
        memcpy(entry_name, "AAA", 3);
        entry_at = 0;
        snd_music(SONG_NONE);
    } else {
        set_state(S_TITLE);
        snd_music(SONG_TITLE);
    }
}

// ---- the tick ----------------------------------------------------------------------------------------
static const char ENTRY_CHARS[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.- ";

static void entry_step(const game_input_t *in) {
    const int n = (int)strlen(ENTRY_CHARS);
    const char *at = strchr(ENTRY_CHARS, entry_name[entry_at]);
    int c = at ? (int)(at - ENTRY_CHARS) : 0;
    static int repeat;
    const bool up = in->held & CVIN_UP, down = in->held & CVIN_DOWN;
    if ((in->pressed & (CVIN_UP | CVIN_DOWN)) || ((up || down) && ++repeat > 18 && repeat % 5 == 0)) {
        c = (c + (up ? 1 : n - 1)) % n;
        entry_name[entry_at] = ENTRY_CHARS[c];
        snd_sfx(SFX_MENU);
    }
    if (!up && !down) repeat = 0;
    if ((in->pressed & CVIN_LEFT) && entry_at > 0) { entry_at--; snd_sfx(SFX_MENU); }
    if (in->pressed & (CVIN_FIRE_L | CVIN_FIRE_R | CVIN_RIGHT)) {
        snd_sfx(SFX_MENU);
        if (++entry_at == 3) {
            for (int i = HISCORES - 1; i > entry_rank; i--) rec->table[i] = rec->table[i - 1];
            rec->table[entry_rank].score = score;
            memcpy(rec->table[entry_rank].name, entry_name, 3);
            rec->table[entry_rank].stage = (uint8_t)stage;
            rec_changed = true;
            set_state(S_TITLE);
            state_t = 600;              // the table first
            snd_music(SONG_TITLE);
        }
    }
}

// Left or right switches the yoke between normal and inverted, and the card keeps it
static void yoke_switch(const game_input_t *in) {
    if (!(in->pressed & (CVIN_LEFT | CVIN_RIGHT))) return;
    rec->invert ^= 1;
    rec_changed = true;
    snd_sfx(SFX_MENU);
}

static const char *yoke_line(bool chosen) {
    static char s[24];
    const char *v = rec->invert ? "YOKE: INVERTED" : "YOKE: NORMAL";
    snprintf(s, sizeof s, chosen ? "< %s >" : "  %s  ", v);
    return s;
}

void game_tick(const game_input_t *in) {
    tick++;
    state_t++;
    dust_step();
    if (state == S_TITLE) {
        // up and down choose a line, left and right change it; while the scores show, they bring the lines back
        const uint8_t dirs = CVIN_UP | CVIN_DOWN | CVIN_LEFT | CVIN_RIGHT;
        if ((state_t / 600) % 2 == 1) {
            if (in->pressed & dirs) { state_t = 30; snd_sfx(SFX_MENU); }
            if (state_t > 20 && (in->pressed & (CVIN_FIRE_L | CVIN_FIRE_R))) game_start(start_stage);
            return;
        }
        if (rec->reached < 2) title_row = 1;
        else if (in->pressed & (CVIN_UP | CVIN_DOWN)) { title_row ^= 1; snd_sfx(SFX_MENU); }
        if (title_row == 0) {
            if ((in->pressed & CVIN_LEFT) && start_stage > 1) { start_stage--; snd_sfx(SFX_MENU); }
            if ((in->pressed & CVIN_RIGHT) && start_stage < rec->reached) { start_stage++; snd_sfx(SFX_MENU); }
        } else {
            yoke_switch(in);
        }
        if (in->key >= 1 && in->key <= 4 && in->key <= rec->reached) { start_stage = in->key; snd_sfx(SFX_MENU); }
        if (state_t > 20 && (in->pressed & (CVIN_FIRE_L | CVIN_FIRE_R))) game_start(start_stage);
        return;
    }
    if (state == S_ENTRY) { entry_step(in); return; }
    if (in->key == CVIN_HASH && state != S_OVER) {
        paused = !paused;
        snd_pause(paused);
        snd_sfx(SFX_MENU);
    }
    if (paused) { yoke_switch(in); state_t--; tick--; return; }
    player_step(in);
    if (state == S_OVER) {
        // the world goes on without the Lark for a while
    }
    lasers_step();
    lances_step();
    shots_step();
    for (int i = 0; i < ENTS; i++)
        if (ent[i].kind) ent_step(&ent[i]);
    boss_step();
    collisions();
    waves_step();
    scenery_step();
    effects_step();
    switch (state) {
    case S_INTRO:
        if (state_t >= 170) set_state(S_PLAY);
        break;
#ifdef NW_TEST_FRAIL
    case S_BOSS:
        if (state_t == 60 && stage >= NW_TEST_FRAIL) player_hurt(200);     // (tests: lost, for the game over)
        break;
#endif
    case S_WARN:
        if (state_t >= 200) {
            boss_start(stage - 1);
            set_state(S_BOSS);
            snd_music(SONG_BOSS);
        }
        break;
    case S_CLEAR:
        if (state_t == 1) {
            const uint32_t pct = pl.fired ? pl.hit * 100 / pl.fired : 0;
            bonus_hit = pct * 100;
            bonus_shield = (uint32_t)pl.shield * 50;
            bonus_clean = pl.damaged ? 0 : 10000;
            add_score(bonus_hit + bonus_shield + bonus_clean);
            snd_music(SONG_CLEAR);
            for (int i = 0; i < SHOTS; i++) shots[i].on = false;
        }
        if (state_t >= 420) {
            if (stage == 4) {
                set_state(S_END);
                snd_music(SONG_END);
            } else {
                stage_start(stage + 1);
            }
        }
        break;
    case S_OVER:
        if (state_t >= 330 || (state_t > 90 && (in->pressed & (CVIN_FIRE_L | CVIN_FIRE_R)))) game_over_next();
        break;
    case S_END:
        if (state_t >= 900 || (state_t > 240 && (in->pressed & (CVIN_FIRE_L | CVIN_FIRE_R)))) game_over_next();
        break;
    }
}

// ---- the picture -----------------------------------------------------------------------------------------
static void text_shadow(int x, int y, const char *s, uint8_t c, int scale) {
    vid_text(x + 1, y + 1, s, C_BLACK, scale);
    vid_text(x, y, s, c, scale);
}

static void text_c(int y, const char *s, uint8_t c, int scale) {
    text_shadow(128 - vid_text_w(s, scale) / 2, y, s, c, scale);
}

static void stars_draw(void) {
    if (stage == 3 && state != S_TITLE && state != S_ENTRY) {
        // four pixels a byte, into four pens at once
        static uint32_t four[256];
        if (!four[255]) {
            static const uint8_t PEN[4] = {VID_SPACE, C_DRED, C_MAGENTA, C_MAGENTA};
            for (int b = 0; b < 256; b++) {
                const uint8_t q[4] = {PEN[b & 3], PEN[b >> 2 & 3], PEN[b >> 4 & 3], PEN[b >> 6]};
                memcpy(&four[b], q, 4);
            }
        }
        for (int y = 0; y < VID_H; y++)
            for (int x = 0; x < VID_W / 4; x++) memcpy(&vid_pen[y][4 * x], &four[veil[y][x]], 4);
    }
    for (int i = 0; i < STARS; i++) vid_pen[star_y[i]][star_x[i]] = star_c[i];
}

// A band of cloud across the sky, thick at its hearts, drawn in dots
// through a 4x4 ordered dither: dark red, magenta at the thickest
static void veil_make(void) {
    static const uint8_t BAYER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    static const struct { float x, y, rx, ry, a; } BLOB[6] = {
        {20, 40, 70, 30, 0.9f}, {90, 70, 60, 26, 1.0f}, {160, 100, 70, 30, 0.8f},
        {235, 130, 60, 34, 1.0f}, {200, 30, 40, 16, 0.5f}, {60, 160, 50, 18, 0.5f},
    };
    for (int y = 0; y < VID_H; y++)
        for (int x = 0; x < VID_W; x++) {
            float d = 0;
            for (int k = 0; k < 6; k++) {
                const float dx = ((float)x - BLOB[k].x) / BLOB[k].rx, dy = ((float)y - BLOB[k].y) / BLOB[k].ry;
                const float q = dx * dx + dy * dy;
                if (q < 4) d += BLOB[k].a * (1 - q / 4) * (1 - q / 4);
            }
            d *= 0.7f + 0.3f * sinf((float)x * 0.09f + (float)y * 0.05f) * sinf((float)y * 0.13f - (float)x * 0.03f);
            const float t = ((float)BAYER[y & 3][x & 3] + 0.5f) / 16.0f;
            const int v = d > 1.05f + t * 0.5f ? 2 : d > 0.4f + t * 1.6f ? 1 : 0;
            veil[y][x / 4] |= (uint8_t)(v << (2 * (x & 3)));
        }
}

static void dust_draw(uint8_t far_c, uint8_t near_c) {
    const v3 cp = cam_pos();
    for (int i = 0; i < DUST; i++) {
        const v3 p = v3_add(cp, dust[i]);
        if (dust[i].z < 70) r3d_streak(p, v3_add(p, v3_make(0, 0, SPEED * 5)), near_c);
        else r3d_point(p, far_c, 1);
    }
}

static void world_draw(void) {
    const stage_t *st = &STAGES[stage - 1];
    const v3 cp = cam_pos();
    r3d_begin(cp, &ident, FOCAL);
    // the far things, fixed in the sky
    if (stage == 1) {
        static m3 tilt;
        tilt = m3_euler(0.6f, 0.3f, 0.2f);
        r3d_model(&M_PLANET, v3_add(cp, v3_make(-250, 120, 700)), &tilt, 1.1f, 0);
    } else if (stage == 2) {
        const m3 t = m3_euler(0.2f, 0.1f, 0.35f);
        r3d_model(&M_GIANT, v3_add(cp, v3_make(210, 100, 700)), &t, 1.4f, 0);
        r3d_model(&M_GIANT_RING, v3_add(cp, v3_make(210, 100, 700)), &t, 0.85f, 0);
    }
    for (int i = 0; i < ENTS; i++) {
        const ent_t *e = &ent[i];
        if (!e->kind || (e->flags & F_HIDDEN)) continue;
        const m3 rot = m3_euler(e->yaw, e->pitch, e->roll);
        uint8_t over = e->mat;
        if (e->flash) over = C_WHITE;
        else if (e->kind == E_MINE && (e->t / 10) & 1) over = R3D_MAT(MAT_EMBER);
        else if (e->kind == E_PICKUP && (e->t / 6) % 4 == 0) over = C_WHITE;
        r3d_model(e->m, e->p, &rot, e->scale, over);
        if (e->kind == E_WARDEN) {          // its gem
            const m3 g = m3_euler(e->t * 0.05f, 0, 0);
            r3d_model(&M_CORE, e->p, &g, 1.4f, e->flash ? C_WHITE : 0);
        }
    }
    if (!pl.dead && state != S_TITLE) {
        const m3 rot = m3_euler(pl.vx * 0.5f, -pl.vy * 0.5f, -pl.vx * 1.4f);
        uint8_t over = 0;
        if (pl.skip) over = (tick / 2) & 1 ? C_CYAN : C_WHITE;
        else if (pl.inv && (tick / 6) & 1) over = C_LBLUE;
        r3d_model(&M_LARK, v3_make(pl.x, pl.y, 0), &rot, 1.0f, over);
        if (pl.skip) r3d_model(&M_LARK, v3_make(pl.ghost_x, pl.ghost_y, 0), &rot, 1.0f, C_DBLUE);
    }
    dust_draw(st->dust_far, st->dust_near);
    r3d_end();
}

static void hud_draw(void) {
    char s[32];
    snprintf(s, sizeof s, "%07lu", (unsigned long)score);
    text_shadow(18, 8, s, C_WHITE, 1);
    snprintf(s, sizeof s, "LARK %d", pl.lives);
    text_shadow(238 - vid_text_w(s, 1), 8, s, C_LYELLOW, 1);
    // the shield
    vid_box(18, 178, 66, 6, C_GRAY);
    vid_box(19, 179, 64, 4, C_BLACK);
    const int w = pl.shield * 64 / 100;
    if (w > 0) vid_box(19, 179, w, 4, pl.shield < 30 ? ((tick / 8) & 1 ? C_LRED : C_DRED) : C_LGREEN);
    // nova bombs and the laser
    s[0] = 0;
    for (int i = 0; i < pl.bombs; i++) strcat(s, "*");
    text_shadow(238 - vid_text_w(s, 1), 177, s, C_LYELLOW, 1);
    if (pl.laser) vid_text(92, 177, pl.laser == 1 ? "II" : "III", C_CYAN, 1);
    // the boss's health
    if (boss_on && boss.hp_max) {
        const int bw = boss_hp() * 120 / boss.hp_max;
        vid_box(68, 19, 122, 4, C_DBLUE);
        if (bw > 0) vid_box(69, 20, bw, 2, C_MAGENTA);
    }
    for (int i = 0; i < 6; i++) {
        const popup_t *p = &popups[i];
        if (!p->on) continue;
        const int y = p->y - p->t / 6;
        text_shadow(p->x - vid_text_w(p->s, 1) / 2, y, p->s, p->colour, 1);
    }
}

static void title_draw(void) {
    const bool table = (state_t / 600) % 2 == 1;
    char s[40];
    if (!table) {
        const m3 rot = m3_euler((float)tick * 0.02f, 0.45f, 0.25f * sinf((float)tick * 0.03f));
        r3d_begin(v3_make(0, 0, -14), &ident, FOCAL);
        r3d_model(&M_LARK, v3_make(0, -1.0f, 8), &rot, 2.0f, 0);
        for (int i = 0; i < DUST; i++) {
            const v3 p = v3_add(v3_make(0, 0, -14), dust[i]);
            if (dust[i].z < 70) r3d_streak(p, v3_add(p, v3_make(0, 0, SPEED * 5)), C_WHITE);
            else r3d_point(p, C_GRAY, 1);
        }
        r3d_end();
        vid_text(22, 22, "NOVA WAKE", C_DRED, 3);
        vid_text(20, 20, "NOVA WAKE", C_LYELLOW, 3);
        if (rec->reached > 1) {
            snprintf(s, sizeof s, title_row == 0 ? "< START AT STAGE %d >" : "  START AT STAGE %d  ", start_stage);
            text_c(126, s, title_row == 0 ? C_CYAN : C_GRAY, 1);
        }
        text_c(140, yoke_line(title_row == 1), title_row == 1 ? C_CYAN : C_GRAY, 1);
        if ((state_t / 30) & 1) text_c(154, "PRESS FIRE", C_WHITE, 1);
        snprintf(s, sizeof s, "HI %07lu", (unsigned long)rec->table[0].score);
        text_c(168, s, C_LGREEN, 1);
    } else {
        text_c(22, "THE BEST LARKS", C_LYELLOW, 2);
        for (int i = 0; i < HISCORES; i++) {
            const hiscore_t *h = &rec->table[i];
            snprintf(s, sizeof s, "%d  %.3s  %07lu  %d", i + 1, h->name, (unsigned long)h->score, h->stage);
            text_c(56 + i * 16, s, i == 0 ? C_WHITE : C_CYAN, 1);
        }
        text_c(160, "STAGE: THE LAST ONE REACHED", C_GRAY, 1);
    }
}

void game_picture(void) {
    vid_clear();
    stars_draw();
    if (state == S_TITLE) {
        title_draw();
        vid_encode();
        return;
    }
    char s[40];
    if (state == S_ENTRY) {
        text_c(30, "A NEW BEST LARK", C_LYELLOW, 2);
        snprintf(s, sizeof s, "%07lu", (unsigned long)score);
        text_c(60, s, C_WHITE, 2);
        text_c(96, "YOUR NAME", C_CYAN, 1);
        for (int i = 0; i < 3; i++) {
            const char c[2] = {entry_name[i], 0};
            const int x = 128 - 36 + i * 28;
            vid_text(x, 116, c, i == entry_at ? C_LYELLOW : C_WHITE, 2);
            if (i == entry_at && (tick / 10) & 1) vid_box(x, 136, 16, 2, C_LYELLOW);
        }
        text_c(160, "UP DOWN: LETTER  FIRE: NEXT", C_GRAY, 1);
        vid_encode();
        return;
    }
    world_draw();
    hud_draw();
    switch (state) {
    case S_INTRO:
        snprintf(s, sizeof s, "STAGE %d", stage);
        text_c(64, s, C_WHITE, 2);
        text_c(88, STAGES[stage - 1].name, C_LYELLOW, 2);
        break;
    case S_WARN:
        if ((state_t / 15) & 1) text_c(64, "WARNING", C_LRED, 3);
        if (state_t > 60) text_c(100, BOSS_NAME[stage - 1], C_LYELLOW, 2);
        break;
    case S_CLEAR:
        if (state_t > 30) {
            text_c(40, "STAGE CLEAR", C_LYELLOW, 2);
            snprintf(s, sizeof s, "HITS   %3lu%%  %6lu", (unsigned long)(pl.fired ? pl.hit * 100 / pl.fired : 0),
                     (unsigned long)bonus_hit);
            if (state_t > 80) text_c(80, s, C_WHITE, 1);
            snprintf(s, sizeof s, "SHIELD %3d%%  %6lu", pl.shield, (unsigned long)bonus_shield);
            if (state_t > 120) text_c(96, s, C_WHITE, 1);
            if (state_t > 160 && bonus_clean) text_c(112, "NOT A SCRATCH  10000", C_LGREEN, 1);
        }
        break;
    case S_OVER:
        text_c(76, "GAME OVER", C_LRED, 3);
        break;
    case S_END:
        text_c(40, "THE SHARD IS BROKEN", C_LYELLOW, 1);
        if (state_t > 120) text_c(64, "THE LARK FLIES HOME", C_WHITE, 1);
        if (state_t > 240) {
            snprintf(s, sizeof s, "FINAL SCORE %07lu", (unsigned long)score);
            text_c(96, s, C_CYAN, 1);
        }
        if (state_t > 360) text_c(128, "THANK YOU FOR FLYING", C_GRAY, 1);
        break;
    }
    if (paused) {
        const char *y = yoke_line(true);
        const int w = vid_text_w(y, 1) + 16;
        vid_box(128 - w / 2, 82, w, 42, C_BLACK);
        text_c(88, "PAUSED", C_WHITE, 2);
        text_c(110, y, C_CYAN, 1);
    }
    vid_encode();
}

// ---- the sprites, every TV frame ------------------------------------------------------------------------
static void sprite_at(v3 p, int pattern, uint8_t colour, bool keep) {
    float x, y, z;
    if (!r3d_project(p, &x, &y, &z)) return;
    const int sx = (int)x - 8, sy = (int)y - 8;
    if (sx < -15 || sx > 255 || sy < -15 || sy > 191) return;
    vid_sprite(sx, sy, pattern, colour, keep);
}

void game_sprites(void) {
    vid_sprites_clear();
    if (state == S_TITLE || state == S_ENTRY) return;
    r3d_camera(cam_pos(), &ident, FOCAL);
    if (!pl.dead && !paused && state != S_CLEAR && state != S_END && state != S_OVER) {
        sprite_at(v3_make(pl.x, pl.y, 24), P_RET_BIG, locking ? C_LRED : C_LGREEN, true);
        sprite_at(v3_make(pl.x, pl.y, 70), P_RET_SMALL, locking ? C_LRED : C_LGREEN, true);
    }
    for (int k = 0; k < nlocks; k++) {
        const ent_t *e = &ent[locks[k]];
        if (e->kind && e->id == lock_id[k]) sprite_at(e->p, P_LOCK, (tick / 4) & 1 ? C_LRED : C_LYELLOW, false);
    }
    for (int i = 0; i < SHOTS; i++)
        if (shots[i].on) sprite_at(shots[i].p, shots[i].p.z < 45 ? P_SHOT_BIG : P_SHOT_SMALL, (tick / 3) & 1 ? C_LRED : C_LYELLOW, false);
    for (int i = 0; i < 6; i++)
        if (lances[i].on) sprite_at(lances[i].p, P_LANCE, C_LYELLOW, false);
    for (int i = 0; i < 16; i++)
        if (lasers[i].on) sprite_at(lasers[i].p, lasers[i].p.z < 40 ? P_LASER_NEAR : P_LASER_FAR,
                                    lasers[i].power > 1 ? C_WHITE : C_CYAN, false);
    for (int i = 0; i < 14; i++) {
        const burst_t *b = &bursts[i];
        if (!b->on) continue;
        const int f = b->big ? b->t / 6 : b->t / 3;
        static const uint8_t COL[4] = {C_WHITE, C_LYELLOW, C_LRED, C_DRED};
        sprite_at(b->p, P_BURST0 + (f > 3 ? 3 : f), COL[f > 3 ? 3 : f], false);
    }
}

uint8_t game_backdrop(void) {
    if (bomb_t > 40) return C_WHITE;
    if (bomb_t > 30) return C_CYAN;
    if (bomb_t > 20) return C_LBLUE;
    if (bomb_t > 10) return C_DBLUE;
    if (white_flash) return (white_flash / 4) & 1 ? C_WHITE : C_LYELLOW;
    if (hurt_flash) return (hurt_flash / 2) & 1 ? C_DRED : C_BLACK;
    if (state == S_TITLE || state == S_ENTRY) return C_BLACK;
    return STAGES[(stage ? stage : 1) - 1].backdrop;
}

// ---- the start ---------------------------------------------------------------------------------------------
void game_record_defaults(game_record_t *r) {
    static const struct { const char *n; uint32_t s; } D[HISCORES] = {
        {"ACE", 60000}, {"LRK", 45000}, {"SKY", 30000}, {"ORB", 20000}, {"VEX", 12000}, {"NIL", 6000},
    };
    memset(r, 0, sizeof *r);
    for (int i = 0; i < HISCORES; i++) {
        r->table[i].score = D[i].s;
        memcpy(r->table[i].name, D[i].n, 3);
        r->table[i].stage = 1;
    }
    r->reached = 1;
}

bool game_record_valid(const game_record_t *r) {
    if (r->reached < 1 || r->reached > 4 || r->invert > 1) return false;
    for (int i = 0; i < HISCORES; i++) {
        if (r->table[i].score > 9999999 || r->table[i].stage > 4) return false;
        if (i && r->table[i].score > r->table[i - 1].score) return false;
        for (int k = 0; k < 3; k++)
            if (!strchr(ENTRY_CHARS, r->table[i].name[k]) || !r->table[i].name[k]) return false;
    }
    return true;
}

bool game_record_changed(void) {
    const bool c = rec_changed;
    rec_changed = false;
    return c;
}

void game_init(game_record_t *r) {
    rec = r;
    ident = m3_ident();
    models_init();
    patterns();
    r3d_light(v3_make(-0.45f, 0.65f, -0.6f));
    for (int i = 0; i < DUST; i++) dust[i] = v3_make(frnd(-40, 40), frnd(-30, 30), frnd(5, 230));
    veil_make();
    for (int i = 0; i < STARS; i++) {
        star_x[i] = (uint8_t)(8 + rnd(240));
        star_y[i] = (uint8_t)(14 + rnd(160));
        static const uint8_t C[4] = {C_DBLUE, C_GRAY, C_LBLUE, C_WHITE};
        star_c[i] = C[rnd(10) < 6 ? rnd(2) : 2 + rnd(2)];
    }
#ifdef NW_TEST_BOSS
    rec->reached = 4;                                   // (tests: every stage on the title)
#endif
    stage = 1;
    set_state(S_TITLE);
    snd_music(SONG_TITLE);
}
