// vid: the picture on the console, as the frame kernel's lists carry it.
//
// The game draws into vid_pen[], 256x192 pixels, each a TMS9918 colour
// (VID_SPACE, 0, is the transparent colour: it shows the backdrop, so a
// flash of the whole sky is one register). vid_encode() turns the picture
// into the console's Graphics II tables, two colours to each 8x1 run, and
// each list carries as many of the bytes that changed as its time allows
// (vid_list_*). The hardware sprites (the reticle, shots, bursts) go in every
// list whole, so they move every TV frame however busy the picture is.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define VID_W 256
#define VID_H 192

// The TMS9918's colours
enum {
    VID_SPACE = 0, C_BLACK = 1, C_MGREEN = 2, C_LGREEN = 3, C_DBLUE = 4, C_LBLUE = 5, C_DRED = 6, C_CYAN = 7,
    C_MRED = 8, C_LRED = 9, C_DYELLOW = 10, C_LYELLOW = 11, C_DGREEN = 12, C_MAGENTA = 13, C_GRAY = 14, C_WHITE = 15,
};

extern uint8_t vid_pen[VID_H][VID_W];

void vid_init(void);
void vid_clear(void);                                   // all of it VID_SPACE
void vid_encode(void);                                  // vid_pen -> the tables the console should have
bool vid_busy(void);                                    // bytes of the last picture still to send
uint32_t vid_pending(void);                             // how many

// Drawing in vid_pen: boxes and the 8x8 font (ASCII 32-95, lower case shown as upper)
void vid_box(int x, int y, int w, int h, uint8_t c);
void vid_text(int x, int y, const char *s, uint8_t c, int scale);
int vid_text_w(const char *s, int scale);
void vid_text_c(int y, const char *s, uint8_t c, int scale);    // centred

// Sprites: 16x16, one colour each, at most 4 on a line (the rest take turns)
#define VID_SPRITES 32
typedef struct {
    int16_t x, y;               // the top left corner on the screen
    uint8_t pattern;            // 0-63 (vid_sprite_pattern)
    uint8_t colour;
} vid_sprite_t;
void vid_sprite_pattern(int n, const uint16_t rows[16]);       // bit 15 the left pixel
void vid_sprites_clear(void);
void vid_sprite(int x, int y, int pattern, uint8_t colour, bool keep);   // keep: never the one dropped

// Lists
void vid_backdrop(uint8_t c);                           // the colour behind VID_SPACE, and the border
// psg: the sound chip's bytes (10, or 11 with the noise's kind)
size_t vid_list(uint8_t *list, const uint8_t *psg, int npsg, uint32_t frame);   // the next list: its length
