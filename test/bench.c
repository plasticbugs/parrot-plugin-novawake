// SPDX-License-Identifier: MIT
// test/bench.c -- Nova Wake's work for each list, for tools/armcount: a game
// played by a script (fire held, the stick swept about, locks and lances,
// a nova bomb), each list's tick, picture and list as main.c makes them.
//
//   tools/armcount/build.sh /tmp/nw.elf test/bench.c src/game.c src/r3d.c src/models.c src/vid.c src/sound.c \
//       -- -Isrc -Isdk/firmware/revc/sdk -Isdk/firmware/revc/midihello
//   ~/armcount-venv/bin/python3 tools/armcount/armcount.py /tmp/nw.elf --lists 1800 --mhz 150,200
//
// BENCH_STAGE (1-4, -DBENCH_STAGE=3) starts at that stage.
#include <stdint.h>
#include <string.h>

#include "benchclock.h"
#include "cvinput.h"
#include "game.h"
#include "sound.h"
#include "vid.h"

#ifndef BENCH_STAGE
#define BENCH_STAGE 1
#endif

uint8_t bench_data[4];
static game_record_t record;
static uint8_t list[4096];
static uint32_t frame;
static uint8_t last_held;

static void script(game_input_t *g) {
    memset(g, 0, sizeof *g);
    g->key = -1;
    const uint32_t f = frame;
    uint8_t held = 0;
    if (f == 30) g->key = BENCH_STAGE;
    if (f >= 60 && f < 64) held |= CVIN_FIRE_L;
    if (f > 120) {
        // sweep the stick around, a quarter second a way
        static const uint8_t WAY[8] = {CVIN_LEFT, CVIN_LEFT | CVIN_UP, CVIN_UP, CVIN_RIGHT | CVIN_UP, CVIN_RIGHT,
                                       CVIN_RIGHT | CVIN_DOWN, CVIN_DOWN, 0};
        held |= WAY[(f / 15) % 8];
        // lasers mostly; every 6 seconds, 2 seconds of locks
        if ((f / 120) % 3 == 2) held |= CVIN_FIRE_R;
        else held |= CVIN_FIRE_L;
        if (f % 1500 == 900) g->key = CVIN_STAR;
    }
    g->held = held;
    g->pressed = (uint8_t)(held & ~last_held);
    last_held = held;
}

static void bench_list(void) {
    frame++;
    game_input_t g;
    script(&g);
    game_tick(&g);
    if (!vid_busy()) game_picture();
    game_sprites();
    vid_backdrop(game_backdrop());
    uint8_t psg[11];
    const int n = snd_frame(psg);
    vid_list(list, psg, n, frame);
}

#ifdef BENCH_HOST
#include <stdio.h>
#include <stdlib.h>
void bench_mark(void) {
    static uint32_t lists, limit, t0, pictures;
    if (!limit) {
        const char *n = getenv("BENCH_LISTS");
        limit = n && atoi(n) > 0 ? (uint32_t)atoi(n) : 600;
        t0 = bench_us();
    }
    if (!vid_busy()) pictures++;
    if (++lists >= limit) {
        printf("%u lists in %u ms on this computer, about %u pictures\n", (unsigned)lists,
               (unsigned)((bench_us() - t0) / 1000), (unsigned)pictures);
        exit(0);
    }
}
#else
void __attribute__((noinline)) bench_mark(void) { __asm volatile("" ::: "memory"); }
#endif

int main(void) {
    bench_load(bench_data, sizeof bench_data);
    vid_init();
    snd_init();
    game_record_defaults(&record);
    record.reached = 4;
    game_init(&record);
    for (;;) {
        bench_list();
        bench_mark();
    }
}

#ifndef BENCH_HOST
extern uint32_t __stack_top;
void __attribute__((naked, noreturn)) _start(void) {
    __asm volatile("ldr sp, =__stack_top\n bl main\n b .");
}
void *_sbrk(int n) { (void)n; return (void *)-1; }
#endif
