// vid: the picture on the console (vid.h).
#include "vid.h"

#include <string.h>

#include "font8.h"

uint8_t vid_pen[VID_H][VID_W];
// The picture vid_encode() last turned into tables, a run of 8 pens to a
// word (a pen is 4 bits): a run that is the same again keeps the bytes it
// had, which the console has already
static uint32_t last_run[VID_H][32];
static bool encode_all = true;

// The console's video RAM: what the game wants there, and what it will hold
// once every list made so far has run. The kernel cleared it all to 0.
#define PAT 0x0000              // patterns: 6144 bytes, 8 to a cell, cells in rows of 32
#define NAM 0x1800              // names: 768, cell i of each third shows tile i (a bitmap)
#define SAT 0x1B00              // sprite attributes: sent whole in every list, not diffed
#define COL 0x2000              // colours: 6144, one to each pattern byte (fg << 4 | bg)
#define SPP 0x3800              // sprite patterns: 64 of 32 bytes
static uint8_t want[0x4000], shown[0x4000];

// The order the tables go in, 256 bytes at a time: the names and sprite
// patterns (only at the start), then the screen from the top, each row of
// cells' patterns and then its colours, so a list that ends mid-picture
// leaves at most one row with new patterns and old colours.
#define CHUNKS (3 + 8 + 24 * 2)
static uint16_t chunk_at[CHUNKS];
static bool chunk_dirty[CHUNKS];
static int cursor;              // the chunk being sent
static uint32_t pending;

// How alike two colours look (smaller is nearer), for a run with three
static uint16_t near_[16][16];
static const uint8_t RGB[16][3] = {
    {0, 0, 0},       {0, 0, 0},       {33, 200, 66},  {94, 220, 120}, {84, 85, 237},   {125, 118, 252},
    {212, 82, 77},   {66, 235, 245},  {252, 85, 84},  {255, 121, 120}, {212, 193, 84}, {230, 206, 128},
    {33, 176, 59},   {201, 91, 186},  {204, 204, 204}, {255, 255, 255},
};

static vid_sprite_t spr[VID_SPRITES];
static bool spr_keep[VID_SPRITES];
static int nspr;
static uint8_t backdrop = C_BLACK;

void vid_init(void) {
    memset(want, 0, sizeof want);
    memset(shown, 0, sizeof shown);
    for (int i = 0; i < 768; i++) want[NAM + i] = (uint8_t)i;              // a bitmap: tile i at place i
    int n = 0;
    for (int i = 0; i < 3; i++) chunk_at[n++] = (uint16_t)(NAM + 256 * i);
    for (int i = 0; i < 8; i++) chunk_at[n++] = (uint16_t)(SPP + 256 * i);
    for (int r = 0; r < 24; r++) {
        chunk_at[n++] = (uint16_t)(PAT + 256 * r);
        chunk_at[n++] = (uint16_t)(COL + 256 * r);
    }
    for (int a = 0; a < 16; a++)
        for (int b = 0; b < 16; b++) {
            const int dr = RGB[a][0] - RGB[b][0], dg = RGB[a][1] - RGB[b][1], db = RGB[a][2] - RGB[b][2];
            const int d = (3 * dr * dr + 4 * dg * dg + 2 * db * db) >> 6;
            near_[a][b] = (uint16_t)(d > 65535 ? 65535 : d);
        }
    encode_all = true;
    vid_clear();
    vid_encode();
}

void vid_clear(void) { memset(vid_pen, VID_SPACE, sizeof vid_pen); }

// One 8x1 run of pixels into its pattern and colour bytes. Of the ways to
// say the same thing, it picks the one nearest what the console shows, so
// a run that only gained or lost a few pixels changes one byte, not two.
static inline void encode_run(const uint8_t *p, uint8_t sc, uint8_t *pat, uint8_t *col) {
    uint32_t w0, w1;
    memcpy(&w0, p, 4);
    memcpy(&w1, p + 4, 4);
    const uint32_t c4 = p[0] * 0x01010101u;
    if (w0 == c4 && w1 == c4) {                                 // one colour
        const uint8_t c = p[0];
        if ((sc & 15) == c) { *pat = 0x00; *col = sc; }
        else if ((sc >> 4) == c) { *pat = 0xFF; *col = sc; }
        else { *pat = 0x00; *col = (uint8_t)(c == VID_SPACE ? 0xF0 : c); }    // fg: white for a star, space for an edge
        return;
    }
    uint8_t cols[8], cnt[8];
    int k = 0;
    for (int i = 0; i < 8; i++) {
        int j = 0;
        while (j < k && cols[j] != p[i]) j++;
        if (j == k) { cols[k] = p[i]; cnt[k++] = 1; }
        else cnt[j]++;
    }
    int ia = 0;
    for (int j = 1; j < k; j++) if (cnt[j] > cnt[ia]) ia = j;
    int ib = ia == 0 ? 1 : 0;
    for (int j = 0; j < k; j++) if (j != ia && cnt[j] > cnt[ib]) ib = j;
    const uint8_t a = cols[ia], b = cols[ib];
    uint8_t fg, bg;
    if (sc == (uint8_t)(a << 4 | b)) { fg = a; bg = b; }
    else if (sc == (uint8_t)(b << 4 | a)) { fg = b; bg = a; }
    else if (a == VID_SPACE) { fg = b; bg = a; }
    else if (b == VID_SPACE) { fg = a; bg = b; }
    else if ((sc & 15) == b || (sc >> 4) == a) { fg = a; bg = b; }
    else { fg = b; bg = a; }
    uint8_t bits = 0;
    for (int i = 0; i < 8; i++) {
        const uint8_t c = p[i];
        const bool f = c == fg || (c != bg && near_[c][fg] < near_[c][bg]);
        bits = (uint8_t)(bits << 1 | f);
    }
    *pat = bits;
    *col = (uint8_t)(fg << 4 | bg);
}

void vid_encode(void) {
    for (int y = 0; y < VID_H; y++) {
        const uint8_t *row = vid_pen[y];
        uint32_t *last = last_run[y];
        const int base = (y >> 3) << 8 | (y & 7);
        for (int cx = 0; cx < 32; cx++) {
            uint32_t a0, a1;
            memcpy(&a0, row + 8 * cx, 4);
            memcpy(&a1, row + 8 * cx + 4, 4);
            const uint32_t run = (a0 & 0x0F0F0F0Fu) | (a1 & 0x0F0F0F0Fu) << 4;
            if (run == last[cx] && !encode_all) continue;
            last[cx] = run;
            const int a = base | cx << 3;
            encode_run(row + 8 * cx, shown[COL + a], &want[PAT + a], &want[COL + a]);
        }
    }
    encode_all = false;
    pending = 0;
    for (int i = 0; i < CHUNKS; i++) {
        const uint8_t *w = want + chunk_at[i], *s = shown + chunk_at[i];
        uint32_t d = 0;
        if (memcmp(w, s, 256))
            for (int j = 0; j < 256; j++) d += w[j] != s[j];
        chunk_dirty[i] = d != 0;
        pending += d;
    }
    cursor = 0;
}

bool vid_busy(void) { return pending != 0; }
uint32_t vid_pending(void) { return pending; }

// ---- drawing ------------------------------------------------------------------------
void vid_box(int x, int y, int w, int h, uint8_t c) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > VID_W) w = VID_W - x;
    if (y + h > VID_H) h = VID_H - y;
    for (int j = 0; j < h; j++) memset(&vid_pen[y + j][x], c, (size_t)(w > 0 ? w : 0));
}

// the SDK's font has no arrows (it draws them as '?'): the menus' own
static const uint8_t ARROW_L[8] = {0x00, 0x0C, 0x18, 0x30, 0x30, 0x18, 0x0C, 0x00};
static const uint8_t ARROW_R[8] = {0x00, 0x30, 0x18, 0x0C, 0x0C, 0x18, 0x30, 0x00};

void vid_text(int x, int y, const char *s, uint8_t c, int scale) {
    for (; *s; s++, x += 8 * scale) {
        int ch = (unsigned char)*s;
        if (ch >= 'a' && ch <= 'z') ch -= 32;
        if (ch < 32 || ch > 95) ch = '?';
        if (ch == ' ') continue;
        const uint8_t *g = ch == '<' ? ARROW_L : ch == '>' ? ARROW_R : font8[ch - 32];
        for (int r = 0; r < 8; r++)
            for (int b = 0; b < 8; b++)
                if (g[r] & (0x80 >> b)) vid_box(x + b * scale, y + r * scale, scale, scale, c);
    }
}

int vid_text_w(const char *s, int scale) { return (int)strlen(s) * 8 * scale; }

void vid_text_c(int y, const char *s, uint8_t c, int scale) {
    vid_text((VID_W - vid_text_w(s, scale)) / 2, y, s, c, scale);
}

// ---- sprites --------------------------------------------------------------------------
void vid_sprite_pattern(int n, const uint16_t rows[16]) {
    uint8_t *d = want + SPP + 32 * n;               // 16x16: the left 8 columns' 16 rows, then the right's
    for (int r = 0; r < 16; r++) {
        d[r] = (uint8_t)(rows[r] >> 8);
        d[16 + r] = (uint8_t)rows[r];
    }
    for (int i = 0; i < 8; i++) chunk_dirty[3 + i] = true;     // sent with the next picture
    pending++;
}

void vid_sprites_clear(void) { nspr = 0; }

void vid_sprite(int x, int y, int pattern, uint8_t colour, bool keep) {
    if (nspr >= VID_SPRITES || x <= -16 || x >= VID_W || y <= -16 || y >= VID_H) return;
    spr[nspr] = (vid_sprite_t){(int16_t)x, (int16_t)y, (uint8_t)pattern, colour};
    spr_keep[nspr++] = keep;
}

void vid_backdrop(uint8_t c) { backdrop = c; }

// ---- lists ------------------------------------------------------------------------------
// What each command costs in Z80 cycles (gbkernel.asm's header)
#define FRAME_T     (262 * 228)
#define BLANK_T     (70 * 228)
#define BLANK_LIMIT (BLANK_T - 2000)        // the first part must end inside the blank...
#define LIST_LIMIT  (FRAME_T - 4000)        // ...and the list well inside the frame
#define RUN_T       106
#define PSG_T(n)    (75 + 52 * (n))
#define REG_T       114
#define END_T       54

static uint8_t *L;
static size_t len;
static uint32_t cost;

static void run(uint16_t at, const uint8_t *d, int n, int per_byte) {
    L[len++] = 1;
    L[len++] = (uint8_t)at;
    L[len++] = (uint8_t)(at >> 8 | 0x40);
    L[len++] = (uint8_t)n;
    memcpy(L + len, d, (size_t)n);
    len += (size_t)n;
    cost += (uint32_t)(RUN_T + per_byte * n);
}

// The changed bytes, a chunk at a time from the cursor, until `limit`
static void picture(uint32_t limit, int per_byte) {
    while (cursor < CHUNKS) {
        if (!chunk_dirty[cursor]) { cursor++; continue; }
        const uint16_t at = chunk_at[cursor];
        uint8_t *w = want + at, *s = shown + at;
        int i = 0;
        for (;;) {
            for (uint32_t x, y; i <= 252; i += 4) {             // the same, four at a time
                memcpy(&x, w + i, 4);
                memcpy(&y, s + i, 4);
                if (x != y) break;
            }
            while (i < 256 && w[i] == s[i]) i++;
            if (i == 256) break;
            if (cost + RUN_T + (uint32_t)per_byte > limit) return;
            // a run from here, to the chunk's end, while the time lasts,
            // stopping at 4 bytes in a row that are right already
            int n = 0, same = 0;
            while (i + n < 256 && n < 255 && cost + RUN_T + (uint32_t)(per_byte * (n + 1)) <= limit) {
                same = w[i + n] == s[i + n] ? same + 1 : 0;
                if (same == 4) break;
                n++;
            }
            n -= same == 4 ? 3 : same;
            for (int j = 0; j < n; j++) pending -= w[i + j] != s[i + j];
            run((uint16_t)(at + i), w + i, n, per_byte);
            memcpy(s + i, w + i, (size_t)n);         // it will be so, once this list has run
            i += n;
        }
        chunk_dirty[cursor++] = false;
    }
    pending = 0;
}

// One sprite's 4 bytes: Y is the line above its top (0xD0 would end the
// table: that line is below the screen anyway), X past 0 with the early
// clock bit for a sprite partly off the left
static int sat_entry(uint8_t *sat, int n, const vid_sprite_t *s) {
    uint8_t y = (uint8_t)(s->y - 1);
    if (y == 0xD0) y = 0xD1;
    int x = s->x;
    uint8_t ec = 0;
    if (x < 0) { x += 32; ec = 0x80; }
    sat[n++] = y;
    sat[n++] = (uint8_t)x;
    sat[n++] = (uint8_t)(s->pattern * 4);
    sat[n++] = (uint8_t)(s->colour | ec);
    return n;
}

size_t vid_list(uint8_t *list, const uint8_t *psg, int npsg, uint32_t frame) {
    L = list;
    len = 0;
    cost = 480;                                     // the kernel's own start of a frame
    // registers, every list (a byte the console misread doesn't last):
    // 16x16 sprites, and the backdrop
    L[len++] = 3; L[len++] = 0xE2; L[len++] = 0x81;
    L[len++] = 3; L[len++] = backdrop; L[len++] = 0x87;
    cost += 2 * REG_T;
    // the sound chip, whole
    L[len++] = 2;
    L[len++] = (uint8_t)npsg;
    memcpy(L + len, psg, (size_t)npsg);
    len += (size_t)npsg;
    cost += PSG_T(npsg);
    // the sprites, whole, in the blank. More than 4 on a line: the ones not
    // kept take turns at the end of the table, where the chip leaves them out
    {
        uint8_t sat[4 * VID_SPRITES + 1];
        int n = 0, others = 0;
        for (int i = 0; i < nspr; i++) {
            if (spr_keep[i]) n = sat_entry(sat, n, &spr[i]);
            else others++;
        }
        for (int k = 0; k < others; k++) {
            int m = (int)((k + frame) % (uint32_t)others);
            for (int i = 0; i < nspr; i++)
                if (!spr_keep[i] && m-- == 0) { n = sat_entry(sat, n, &spr[i]); break; }
        }
        sat[n++] = 0xD0;                            // the end of the table
        run(SAT, sat, n, 23);
    }
    picture(BLANK_LIMIT, 23);                       // the blank part: 23 cycles a byte
    L[len++] = 0;
    cost += END_T;
    picture(LIST_LIMIT, 31);                        // while the picture is drawn: 31
    L[len++] = 0;
    return len;
}
