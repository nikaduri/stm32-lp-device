/**
 * @file    show.c
 * @brief   See show.h. STUB: frog and shows workstream.
 */
#include "show.h"
#include <string.h>

void show_start(Show *s, EventKind kind, uint16_t number, uint8_t xmas_pick,
                Frog *frog, MusicPlayer *music, uint32_t seed, uint32_t now_ms)
{
  memset(s, 0, sizeof(*s));
  s->kind = kind; s->number = number; s->frog = frog; s->music = music;
  s->rng = seed; s->start_ms = now_ms; (void)xmas_pick;
  s->running = false;
}
void show_update(Show *s, uint32_t now_ms)                  { (void)s; (void)now_ms; }
void show_draw(const Show *s, Canvas *c, uint32_t now_ms)   { (void)s; (void)c; (void)now_ms; }
bool show_running(const Show *s)                            { return s->running; }
void show_skip(Show *s)                                     { s->running = false; }
