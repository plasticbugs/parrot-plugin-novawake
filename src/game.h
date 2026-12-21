// game: Nova Wake itself. Its stages, the Lark, the Shard, the bosses, the
// screens between, and the picture and sprites of each moment.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint8_t held;               // CVIN_* down now
    uint8_t pressed;            // CVIN_* gone down since the last tick
    int key;                    // a keypad key gone down (0-9, CVIN_STAR, CVIN_HASH), or -1
    float ax, ay;               // an analog stick, -1..1, y up (when analog)
    bool analog;
    int skip;                   // a pad's shoulder button gone down: -1 left, 1 right, or 0
} game_input_t;

#define HISCORES 6
typedef struct {
    uint32_t score;
    char name[3];
    uint8_t stage;              // reached
} hiscore_t;

// What the card keeps
typedef struct {
    hiscore_t table[HISCORES];
    uint8_t reached;            // the furthest stage reached (1-4): the title offers each to start from
    uint8_t invert;             // 1: the yoke is inverted, up dives and down climbs (the title and pause switch it)
    uint8_t pad[2];
} game_record_t;

void game_init(game_record_t *rec);     // rec stays main's: it saves it when game_record_changed()
void game_tick(const game_input_t *in); // 60 times a second
void game_picture(void);                // a new picture: vid_pen, then vid_encode()
void game_sprites(void);                // every TV frame
uint8_t game_backdrop(void);            // the colour behind space, this TV frame
bool game_record_changed(void);         // and forgets it was
void game_record_defaults(game_record_t *rec);
bool game_record_valid(const game_record_t *rec);
