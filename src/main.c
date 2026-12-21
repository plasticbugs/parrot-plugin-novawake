// SPDX-License-Identifier: MIT
// Copyright (c) 2026 plasticbugs
//
// Nova Wake: a flat-shaded 3D space rail shooter. Fly the Lark through four
// stages and break the Shard swarm.
//
// How it runs. The cart has two cores:
//
//   core 1  is the cartridge: it answers every read the console makes,
//           from a small Z80 program (the SDK's frame kernel) that runs one
//           list of video and sound writes every TV frame and reports the
//           controller. cvf_start() starts it; it's never touched again.
//   core 0  is this file: one loop that never waits for long. Each TV frame
//           it moves the game on a tick (game.c), and when the console has
//           every byte of the last picture, it draws the next one (r3d.c),
//           turns it into the console's tables (vid.c), and the lists carry
//           what changed. The sprites and the sound go in every list.
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"

#include "cvdiag.h"             // a crash becomes a note on the menu's bottom line
#include "cvframes.h"           // the console: cvf_*
#include "gbkernel.h"           // made by the build: the frame kernel
#include "handoff.h"            // made by the build: the ROM that parks the console between firmwares
#include "cvinput.h"            // player 1: the console's controller and USB pad 1
#include "cvusb.h"              // the USB port: pads
#include "cvsd.h"               // the card: cvsd_*, and fsro.h's files and folders

#include "game.h"
#include "sound.h"
#include "vid.h"

#define NAME "Nova Wake"

// ---- the save file ----------------------------------------------------------------------
// SAVE_FILE in SAVE_FOLDER, 512 bytes: the best scores, the yoke and the furthest
// stage reached, twice over, each with a count and a sum, so a write the
// power cut short leaves the other whole.
#define SAVE_FOLDER "/Nova Wake"
#define SAVE_FILE   "NOVAWAKE.SAV"
#define SAVE_MAGIC  "NOVAWAK1"
typedef struct {
    char magic[8];
    uint32_t count;             // which save this is: the higher of two copies is the newer
    game_record_t rec;
    uint32_t sum;
} save_t;
static save_t save;
static game_record_t record;
static fs_t fs;                 // the file system's structures are big (an open file's map is 12K): static
static fs_file_t save_f;
static bool save_ok;
static uint8_t sector[512];

static uint32_t save_sum(const save_t *s) {
    const uint8_t *p = (const uint8_t *)s;
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < offsetof(save_t, sum); i++) h = (h ^ p[i]) * 16777619u;
    return h;
}

static bool save_good(const save_t *s) {
    return !memcmp(s->magic, SAVE_MAGIC, 8) && s->sum == save_sum(s) && game_record_valid(&s->rec);
}

// Write the record to the card, in place: the newer copy goes over the older
static bool save_write(void) {
    if (!save_ok) return false;
    memcpy(save.magic, SAVE_MAGIC, 8);
    save.count++;
    save.rec = record;
    save.sum = save_sum(&save);
    memset(sector, 0, sizeof sector);
    const size_t at = (save.count & 1) ? 256 : 0;
    // keep the other copy as it is on the card
    if (cvsd_read(fs_lba(&fs, 0), sector) == false) memset(sector, 0, sizeof sector);
    memcpy(sector + at, &save, sizeof save);
    return fs_write_sec(&fs, 0, sector) == FS_OK;
}

static void save_on_exit(void) {
    // everything that matters was written as it changed
}

static int make_folder(const char *path) {
    char up[64] = "/";
    for (const char *p = path; *p;) {
        if (*p == '/') { p++; continue; }
        uint16_t name[32];
        int n = 0;
        for (; p[n] && p[n] != '/' && n < 32; n++) name[n] = (uint8_t)p[n];
        fs_file_t dir;
        bool made;
        const int r = fs_mkdir(&fs, up, name, n, &dir, &made);
        if (r != FS_OK) return r;
        p += n;
        snprintf(up, sizeof up, "%.*s", (int)(p - path), path);
    }
    return FS_OK;
}

// Once, at the start: the card's start takes a second or so
static void save_start(void) {
    game_record_defaults(&record);
    if (!cvsd_card_in() || !cvsd_init() || fs_mount(&fs, cvsd_read) != FS_OK) return;
    fs_set_writer(&fs, cvsd_write);
    uint16_t name[16];
    int n = 0;
    for (; SAVE_FILE[n]; n++) name[n] = (uint8_t)SAVE_FILE[n];
    bool made;
    if (make_folder(SAVE_FOLDER) != FS_OK) return;
    if (fs_create(&fs, SAVE_FOLDER, name, n, 512, &save_f, &made) != FS_OK || fs_open(&fs, &save_f) != FS_OK) return;
    save_ok = true;
    if (!made && cvsd_read(fs_lba(&fs, 0), sector)) {
        save_t a, b;
        memcpy(&a, sector, sizeof a);
        memcpy(&b, sector + 256, sizeof b);
        const bool ga = save_good(&a), gb = save_good(&b);
        if (ga && (!gb || a.count >= b.count)) save = a;
        else if (gb) save = b;
        if (ga || gb) record = save.rec;
    }
    if (!save.count) save_write();                          // new: the defaults, so the file is never blank
    cvf_on_exit(save_on_exit);
}

// ---- player 1 ---------------------------------------------------------------------------
static cvin_t in;
static uint32_t pad_buttons;

static void input(game_input_t *g) {
    cvin_update(&in);
    g->held = in.held;
    g->pressed = cvin_pressed(&in);
    g->key = cvin_key(&in);
    g->analog = false;
    g->ax = g->ay = 0;
    g->skip = 0;
    gamepad_t p;
    if (cvusb_pad(0, &p)) {
        // the left stick, past a dead zone, steers as far as it's pushed
        const int dz = 420;
        const int lx = p.lx, ly = p.ly;
        if (lx > dz || lx < -dz || ly > dz || ly < -dz) {
            g->analog = true;
            g->ax = (float)(lx > dz ? lx - dz : lx < -dz ? lx + dz : 0) / (2047.0f - dz);
            g->ay = (float)(ly > dz ? ly - dz : ly < -dz ? ly + dz : 0) / (2047.0f - dz);
            if (g->ax > 1) g->ax = 1;
            if (g->ax < -1) g->ax = -1;
            if (g->ay > 1) g->ay = 1;
            if (g->ay < -1) g->ay = -1;
            // the d-pad still steers too
            if (g->held & (CVIN_LEFT | CVIN_RIGHT | CVIN_UP | CVIN_DOWN)) g->analog = false;
        }
        const uint32_t down = p.buttons & ~pad_buttons;
        if (down & (GP_L | GP_ZL)) g->skip = -1;
        if (down & (GP_R | GP_ZR)) g->skip = 1;
        pad_buttons = p.buttons;
    } else {
        pad_buttons = 0;
    }
}

// ---- the start, and the loop ------------------------------------------------------------
static uint8_t list[CVF_LIST_MAX];

int main(void) {
    static const cvf_config_t cfg = {gbkernel_bin, GBKERNEL_BIN_LEN, handoff_bin, HANDOFF_BIN_LEN};
    cvf_start(&cfg);
    cvd_start();
    cvin_init(&in);
    cvf_note(NAME);
    vid_init();
    snd_init();
    save_start();
    cvusb_start();              // after the kernel's start: a host, for what is plugged into the hub
    game_init(&record);

    bool pending = false;       // a list is made and not taken yet
    size_t len = 0;
    uint32_t seen = 0;
    for (;;) {
        const uint32_t t = time_us_32();
        cvf_task(t);            // every pass: is the console on, has RESET been pressed?
        cvusb_task();
        // never drop a list: vid's shown[] already counts on it
        if (pending && cvf_publish(list, len)) pending = false;
        if (pending || cvf_frames() == seen) continue;
        seen = cvf_frames();
        uint8_t joy, fire, key;
        cvf_input(&joy, &fire, &key);
        cvin_frame(&in, joy, fire, key);
        game_input_t g;
        input(&g);
        game_tick(&g);
        if (game_record_changed()) save_write();
        // a new picture once the console has all of the last
        if (!vid_busy()) game_picture();
        game_sprites();
        vid_backdrop(game_backdrop());
        uint8_t psg[11];
        const int n = snd_frame(psg);
        len = vid_list(list, psg, n, seen);
        pending = true;
    }
}
