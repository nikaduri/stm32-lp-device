/**
 * @file    music.c
 * @brief   See music.h (player). STUB: music workstream.
 */
#include "music.h"
#include <string.h>

void     mp_init(MusicPlayer *p, const TonePort *out) { memset(p, 0, sizeof(*p)); p->out = out; }
void     mp_play(MusicPlayer *p, SongId id, uint32_t now_ms) { p->song = id; p->start_ms = now_ms; p->playing = false; }
void     mp_stop(MusicPlayer *p)                      { p->playing = false; }
void     mp_update(MusicPlayer *p, uint32_t now_ms)   { (void)p; (void)now_ms; }
bool     mp_is_playing(const MusicPlayer *p)          { return p->playing; }
uint32_t mp_elapsed_ms(const MusicPlayer *p, uint32_t now_ms) { return p->playing ? (now_ms - p->start_ms) : 0U; }
uint16_t mp_beat_ms(const MusicPlayer *p)             { (void)p; return 0U; }
bool     mp_note_started(const MusicPlayer *p)        { (void)p; return false; }
void     mp_click(MusicPlayer *p, uint32_t now_ms)    { (void)p; (void)now_ms; }
