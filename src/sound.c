// sound: Nova Wake's music and sound effects (sound.h). All of it is written
// for this game.
//
// A song is four strings, one a voice, in a small notation:
//   c d e f g a b     a note, then + (sharp) or - (flat), then its length
//                     in sixteenths (or the last length set with l)
//   r                 a rest;   k s h: a kick, snare or hat (the drums)
//   o4 < >            the octave, down one, up one
//   l4                the length for notes without one
//   [ ... ]3          what's between, three times
#include "sound.h"

#include <math.h>
#include <string.h>

#define PSG_CLOCK 3579545.0f

typedef struct {
    const char *voice[4];
    uint8_t tempo;              // frames a sixteenth
    bool loop;
} song_t;

// ---- the songs -----------------------------------------------------------------------------
// Title: D minor, steady and wide.
static const song_t TITLE = {{
    "o4 l4 [d8 f4 a4  b-6 a2 g4 f4  e8 g4 >c4<  a12 g+2 a2  >d8< a4 f4  g6 a2 b-4 >d4<  f8 e4 d4  e8 c+4 e4]2",
    "o3 l2 [d f a f d f a f  d f b- f d f b- f  e g >c< g e g >c< g  c+ e a e c+ e a e"
    "  d f a f d f a f  d g b- g d g b- g  d f b- f d f b- f  c+ e a e c+ e a e]2",
    "o3 l4 [d d d d  <b- b- b- b-  >c c c c  <a a a a  >d d d d  g g g g  <b- b- b- b-  a a a a>]2",
    "l4 [k h s h]16",
}, 8, true};

// Stages 1 and 2: E minor, driving. 32 bars in each voice.
static const song_t STAGE_A = {{
    "o4 l4 [e g b6 a2  c e g6 e2  f+ a >d6 c2<  b8 a f+  e g b >e<  >d6 c2 <b g  a >c e c<  b8 f+ d+"
    "  e g b6 >c2  d c <b g  a g f+ a  g e f+ d+  e8 g b  >c8 <b a  g f+ e f+  e16]2",
    "o3 l1 [[e g b g]4 [c e g e]4 [d f+ a f+]4 [<b >d+ f+ d+]4 [e g b g]4 [<b >d g d]4 [c e a e]4 [<b >d+ f+ d+]4"
    " [e g b g]4 [<b >d g d]4 [d f+ a f+]4 [<b >d+ f+ d+]4 [e g b g]4 [c e a e]4 [<b >d+ f+ d+]4 [e g b g]4]2",
    "o3 l2 [[e >e<]4 [c >c<]4 [d >d<]4 [<b >b]4 [e >e<]4 [g >g<]4 [<a >a]4 [<b >b]4"
    " [e >e<]4 [g >g<]4 [d >d<]4 [<b >b]4 [e >e<]4 [<a >a]4 [<b >b]4 [e >e<]4]2",
    "l2 [k h s h k k s h]32",
}, 6, true};

// Stages 3 and 4: A minor, faster and pushier.
static const song_t STAGE_B = {{
    "o4 [a3 a3 >c2 e4 d2 c2<  f3 f3 a2 >c4 <b-2 a2  g3 g3 b2 >d4 c2 <b2  g+8 b4 >e4<"
    "  >e3 d3 c2 <a4 >c2 d2<  >d3 c3 <a2 f4 a2 >d2<  b4 >e4 g+4 b4<  a12 g+4]2",
    "o3 l1 [[a >c e c<]4 [f a >c< a]4 [g b >d< b]4 [e g+ b g+]4 [a >c e c<]4 [d f a f]4 [e g+ b g+]4 [e g+ b >e<]4]2",
    "o3 l2 [[a a >a< a]2 [f f >f< f]2 [g g >g< g]2 [e e >e< e]2 [a a >a< a]2 [d d >d< d]2 [e e >e< e]2 [e e >e< e]2]2",
    "l2 [k h s k h k s h]16",
}, 5, true};

// Bosses: C minor, a ground that won't let go. 16 bars in each voice.
static const song_t BOSS = {{
    "o4 [g16  e-8 g8  a-12 f4  d-8 f8  >c16<  g8 e-8  f12 d4  <b8> r8]2",
    "o4 l1 [[c e- g e-]8 [d- f a- f]8 [c e- g e-]8 [<b >d f d]8]2",
    "o3 l2 [[c c c >c<]4 [d- d- d- >d-<]4 [c c c >c<]4 [<b b b >b]4]2",
    "l2 [k k s h k h s s]16",
}, 6, true};

// A stage is clear: C major, up and done.
static const song_t CLEAR = {{
    "o4 l2 c e g >c6 <g2 >c4 e8 r8 r16",
    "o4 l2 <g >c e g6 e2 g4 g8 r8 r16",
    "o3 l2 c c c c4 c c c4 c8 r8 r16",
    "l2 k h k s4 k h s4 s8 r8 r16",
}, 7, false};

// Game over: down and quiet.
static const song_t OVER = {{
    "o4 l4 a g e d c8 r8 <a16 r16",
    "o4 l4 e d c <b a8 r8 e16 r16",
    "o3 l4 a g e d a8 r8 a16 r16",
    "l4 r r r r r8 r8 r16 r16",
}, 9, false};

static const song_t *const SONG[SONGS] = {&TITLE, &STAGE_A, &STAGE_B, &BOSS, &CLEAR, &OVER, &TITLE};

// ---- the notation, made into events --------------------------------------------------------
enum { EV_END = 255, EV_REST = 0, EV_KICK = 129, EV_SNARE, EV_HAT };
#define MAX_EV 1200              // one voice's, at most
#define POOL 4200               // every song's voices together
typedef struct { uint8_t code, len; } ev_t;
static ev_t pool[POOL];
static const ev_t *evs[SONGS][4];

static const char *parse(const char *s, ev_t *out, int *n, int *oct, int *deflen, int depth) {
    static const int8_t STEP[7] = {9, 11, 0, 2, 4, 5, 7};          // a b c d e f g
    while (*s) {
        const char c = *s++;
        if (c == ' ') continue;
        if (c == 'o') { *oct = *s++ - '0'; continue; }
        if (c == '<') { (*oct)--; continue; }
        if (c == '>') { (*oct)++; continue; }
        if (c == 'l') {
            int v = 0;
            while (*s >= '0' && *s <= '9') v = v * 10 + *s++ - '0';
            *deflen = v;
            continue;
        }
        if (c == '[') {
            const int start = *n;
            const int o0 = *oct;
            s = parse(s, out, n, oct, deflen, depth + 1);      // up to its ]
            int times = 0;
            while (*s >= '0' && *s <= '9') times = times * 10 + *s++ - '0';
            const int body = *n - start;
            const int dif = *oct - o0;                          // what the body did to the octave, again each time
            for (int t = 1; t < times && *n + body < MAX_EV; t++) {
                memcpy(out + *n, out + start, sizeof(ev_t) * (size_t)body);
                *n += body;
            }
            *oct += dif * (times - 1);
            continue;
        }
        if (c == ']') return s;
        int code;
        if (c >= 'a' && c <= 'g') {
            int k = STEP[c - 'a'];
            if (*s == '+' || *s == '#') { k++; s++; }
            else if (*s == '-') { k--; s++; }
            code = 12 * (*oct + 1) + k;                         // MIDI: c4 is 60
        } else if (c == 'r') code = EV_REST;
        else if (c == 'k') code = EV_KICK;
        else if (c == 's') code = EV_SNARE;
        else if (c == 'h') code = EV_HAT;
        else continue;
        int len = 0;
        bool num = false;
        while (*s >= '0' && *s <= '9') { len = len * 10 + *s++ - '0'; num = true; }
        if (!num) len = *deflen;
        if (*n < MAX_EV - 1) out[(*n)++] = (ev_t){(uint8_t)code, (uint8_t)len};
    }
    (void)depth;
    return s;
}

// ---- the chip -------------------------------------------------------------------------------
static uint16_t period[128];    // a MIDI note's tone period

static uint16_t hz_period(float hz) {
    const float n = PSG_CLOCK / (32.0f * hz);
    return (uint16_t)(n < 1 ? 1 : n > 1023 ? 1023 : n);
}

void snd_init(void) {
    for (int i = 0; i < 128; i++) {
        int k = i;
        while (k < 45) k += 12;                                 // the chip's lowest is about A2
        period[i] = hz_period(440.0f * powf(2.0f, (float)(k - 69) / 12.0f));
    }
    int used = 0;
    for (int s = 0; s < SONGS; s++) {
        int same = -1;                                      // a song played twice is kept once
        for (int o = 0; o < s; o++)
            if (SONG[o] == SONG[s]) same = o;
        for (int v = 0; v < 4; v++) {
            if (same >= 0) { evs[s][v] = evs[same][v]; continue; }
            static ev_t one[MAX_EV];
            int n = 0, oct = 4, len = 4;
            parse(SONG[s]->voice[v], one, &n, &oct, &len, 0);
            one[n++] = (ev_t){EV_END, 0};
            if (used + n > POOL) n = 0;                     // (the tests see it: a silent voice)
            memcpy(pool + used, one, sizeof(ev_t) * (size_t)n);
            evs[s][v] = n ? pool + used : pool;
            used += n;
        }
    }
}

// ---- playing ----------------------------------------------------------------------------------
typedef struct {
    int i, left, code, age;
} voice_t;
static voice_t voice[4];
static int song = SONG_NONE;
static bool paused, done;
static uint8_t noise_kind = 0xFF, noise_sent = 0xFF;

void snd_music(int s) {
    if (s == song && !done) return;
    song = s;
    done = false;
    memset(voice, 0, sizeof voice);
}

bool snd_song_done(void) { return done; }
void snd_pause(bool p) { paused = p; }

// the sound effect on each of the two voices it can take: the harmony's tone, the noise
typedef struct { int sfx, age; } fx_t;
static fx_t fx_tone = {-1, 0}, fx_noise = {-1, 0};
static const uint8_t PRIORITY[SFXS] = {
    [SFX_LASER] = 1, [SFX_HIT] = 2, [SFX_TINK] = 2, [SFX_EXPLODE] = 4, [SFX_BOOM] = 6, [SFX_LOCK] = 3,
    [SFX_LANCE] = 4, [SFX_PICKUP] = 5, [SFX_HURT] = 6, [SFX_PHASE] = 4, [SFX_BOMB] = 7, [SFX_WARN] = 5,
    [SFX_MENU] = 3, [SFX_1UP] = 7,
};
static bool on_noise(int s) { return s == SFX_LASER || s == SFX_HIT || s == SFX_EXPLODE || s == SFX_BOOM || s == SFX_BOMB; }

void snd_sfx(int s) {
    fx_t *f = on_noise(s) ? &fx_noise : &fx_tone;
    if (f->sfx >= 0 && PRIORITY[f->sfx] > PRIORITY[s]) return;
    f->sfx = s;
    f->age = 0;
    if (s == SFX_HURT || s == SFX_BOMB) { fx_noise.sfx = s == SFX_HURT ? SFX_EXPLODE : SFX_BOMB; fx_noise.age = 0; }
    if (s == SFX_BOMB) { fx_tone.sfx = SFX_BOMB; fx_tone.age = 0; }
}

// A voice's loudness (0 off .. 15 full) and tone, this frame
static void voice_step(int v, int *loud, uint16_t *per) {
    voice_t *c = &voice[v];
    *loud = 0;
    *per = 1;
    if (song < 0) return;
    const ev_t *e = evs[song][v];
    if (c->left <= 0) {
        if (e[c->i].code == EV_END) {
            if (!SONG[song]->loop) { done = true; c->code = EV_REST; return; }
            c->i = 0;
        }
        c->code = e[c->i].code;
        c->left = e[c->i].len * SONG[song]->tempo;
        c->age = 0;
        c->i++;
    }
    c->left--;
    const int age = c->age++;
    const int code = c->code;
    if (code == EV_REST) return;
    if (v == 3) {                                       // drums: the loudness; the kind is set where the hit starts
        *loud = code == EV_KICK ? 14 - age * 2 : code == EV_SNARE ? 13 - age : 9 - age * 3;
        return;
    }
    int l;
    float bend = 1.0f;
    if (v == 0) {                                       // the lead: holds, sags a little, and sings
        l = 12 - (age < 18 ? age / 6 : 3);
        if (age > 10) bend = 1.0f + 0.006f * sinf((float)age * 0.55f);
    } else if (v == 1) {                                // the harmony: plucked
        l = 9 - age / 2;
    } else {                                            // the bass: plucked, holds
        l = 12 - (age < 12 ? age / 3 : 4);
    }
    if (c->left == 0) l -= 4;                           // a breath before the next note
    *loud = l < 0 ? 0 : l;
    *per = bend == 1.0f ? period[code] : (uint16_t)((float)period[code] / bend);
}

static void tone(uint8_t *p, int ch, uint16_t per, int loud) {
    if (per < 1) per = 1;
    if (per > 1023) per = 1023;
    if (loud < 0) loud = 0;
    if (loud > 15) loud = 15;
    p[3 * ch + 0] = (uint8_t)(0x80 | ch << 5 | (per & 15));
    p[3 * ch + 1] = (uint8_t)(per >> 4);
    p[3 * ch + 2] = (uint8_t)(0x90 | ch << 5 | (15 - loud));
}

// The tone voice's effect this frame: false when it's over
static bool fx_tone_step(int *loud, uint16_t *per) {
    const int a = fx_tone.age++;
    float hz = 0;
    int l = 0, end = 0;
    switch (fx_tone.sfx) {
    case SFX_TINK: hz = 2800; l = 11 - a * 4; end = 3; break;
    case SFX_LOCK: hz = a < 2 ? 1600 : 2100; l = 12; end = 4; break;
    case SFX_LANCE: hz = 500 + (float)a * 160; l = 13 - a / 2; end = 12; break;
    case SFX_PICKUP: { static const float A[] = {523, 659, 784, 1047, 1319}; hz = A[(a / 3) % 5]; l = 13; end = 15; } break;
    case SFX_HURT: hz = 160 - (float)a * 4; l = 15 - a / 2; end = 20; break;
    case SFX_PHASE: hz = 2200 - (float)a * 150; l = 12 - a / 2; end = 13; break;
    case SFX_BOMB: hz = 300 - (float)a * 3; l = 15 - a / 5; end = 70; break;
    case SFX_WARN: hz = (a / 12) & 1 ? 440 : 660; l = 13; end = 96; break;
    case SFX_MENU: hz = 1200; l = 12 - a * 2; end = 5; break;
    case SFX_1UP: { static const float A[] = {784, 988, 1175, 1568}; hz = A[(a / 5) % 4]; l = 14; end = 40; } break;
    default: end = 0;
    }
    if (a >= end) { fx_tone.sfx = -1; return false; }
    *loud = l;
    *per = hz_period(hz < 60 ? 60 : hz);
    return true;
}

// The noise's effect this frame: its loudness and kind (white, rate 0-2)
static bool fx_noise_step(int *loud, uint8_t *kind) {
    const int a = fx_noise.age++;
    int l = 0, end = 0;
    uint8_t k = 0xE4;
    switch (fx_noise.sfx) {
    case SFX_LASER: l = 11 - a * 3; k = 0xE4; end = 4; break;
    case SFX_HIT: l = 12 - a * 4; k = 0xE5; end = 3; break;
    case SFX_EXPLODE: l = 15 - a / 2; k = a < 4 ? 0xE5 : 0xE6; end = 30; break;
    case SFX_BOOM: l = 15 - a / 5; k = a < 10 ? 0xE5 : 0xE6; end = 75; break;
    case SFX_BOMB: l = 15 - a / 6; k = 0xE6; end = 90; break;
    default: end = 0;
    }
    if (a >= end) { fx_noise.sfx = -1; return false; }
    *loud = l;
    *kind = k;
    return true;
}

int snd_frame(uint8_t psg[11]) {
    int loud[4];
    uint16_t per[4];
    for (int v = 0; v < 4; v++) voice_step(v, &loud[v], &per[v]);
    // a drum's kind starts with it
    uint8_t kind = noise_kind;
    if (song >= 0 && voice[3].age == 1) {
        const int code = voice[3].code;
        if (code == EV_KICK) kind = 0xE6;
        else if (code == EV_SNARE) kind = 0xE5;
        else if (code == EV_HAT) kind = 0xE4;
        if (code != EV_REST) noise_sent = 0xFF;             // a hit starts the noise again
    }
    int fl;
    uint16_t fp;
    if (fx_tone.sfx >= 0 && fx_tone_step(&fl, &fp)) { loud[1] = fl; per[1] = fp; }
    uint8_t fk;
    if (fx_noise.sfx >= 0 && fx_noise_step(&fl, &fk)) {
        loud[3] = fl;
        if (fx_noise.age == 1 || fk != kind) noise_sent = 0xFF;
        kind = fk;
    }
    if (paused) loud[0] = loud[1] = loud[2] = loud[3] = 0;
    for (int ch = 0; ch < 3; ch++) tone(psg, ch, per[ch], loud[ch]);
    psg[9] = (uint8_t)(0xF0 | (15 - (loud[3] < 0 ? 0 : loud[3] > 15 ? 15 : loud[3])));
    noise_kind = kind;
    if (kind != 0xFF && kind != noise_sent) {               // the noise's kind: only when it changes (it restarts the noise)
        psg[10] = kind;
        noise_sent = kind;
        return 11;
    }
    return 10;
}
