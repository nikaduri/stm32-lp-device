/**
 * @file    frog.c
 * @brief   See frog.h. STUB: frog and shows workstream.
 */
#include "frog.h"
#include <string.h>

void    frog_init(Frog *f, uint32_t seed)                  { memset(f, 0, sizeof(*f)); f->rng = seed; f->y = CFG_STATUSBAR_H; }
void    frog_set_outfit(Frog *f, uint8_t outfit)           { f->outfit = outfit; }
void    frog_play(Frog *f, FrogAction a, uint32_t now_ms)  { f->action = a; f->action_start_ms = now_ms; }
bool    frog_action_done(const Frog *f, uint32_t now_ms)   { (void)f; (void)now_ms; return true; }
void    frog_set_beat(Frog *f, uint16_t beat_ms, bool note_started) { (void)f; (void)beat_ms; (void)note_started; }
void    frog_update(Frog *f, uint32_t now_ms)              { (void)f; (void)now_ms; }
FrogSfx frog_take_sfx(Frog *f)                             { (void)f; return FROG_SFX_NONE; }
void    frog_draw(const Frog *f, Canvas *c, uint32_t now_ms, uint8_t scale)
{
  (void)f; (void)c; (void)now_ms; (void)scale;
}
