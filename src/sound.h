// sound: Nova Wake's music and sound effects on the console's SN76489.
//
// Three square-wave voices and a noise voice. The music has a lead, a
// harmony and a bass on the three voices and drums on the noise. Sound
// effects borrow the harmony's voice or the noise for as long as they
// last, so the lead and the bass carry on under them.
#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { SONG_NONE = -1, SONG_TITLE, SONG_STAGE_A, SONG_STAGE_B, SONG_BOSS, SONG_CLEAR, SONG_OVER, SONG_END, SONGS };
enum {
    SFX_LASER, SFX_HIT, SFX_TINK, SFX_EXPLODE, SFX_BOOM, SFX_LOCK, SFX_LANCE, SFX_PICKUP, SFX_HURT, SFX_PHASE,
    SFX_BOMB, SFX_WARN, SFX_MENU, SFX_1UP, SFXS
};

void snd_init(void);
void snd_music(int song);       // from its start (the same song again: carries on)
void snd_sfx(int sfx);
void snd_pause(bool paused);
bool snd_song_done(void);       // a song that doesn't loop has ended
// once a TV frame: the chip's ten bytes, and an eleventh (the noise's kind
// and rate) when it changed. Returns how many.
int snd_frame(uint8_t psg[11]);
