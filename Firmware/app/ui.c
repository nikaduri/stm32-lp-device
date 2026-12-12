/**
 * @file    ui.c
 * @brief   See ui.h. STUB: graphics and UI workstream.
 */
#include "ui.h"
#include <string.h>

void ui_init(Ui *u, Frog *frog, MusicPlayer *music, Show *show,
             UiStart start, const UiEnv *env, uint32_t seed, uint32_t now_ms)
{
  memset(u, 0, sizeof(*u));
  u->frog = frog; u->music = music; u->show = show; u->rng = seed;
  (void)start; (void)env; (void)now_ms;
}
void ui_button(Ui *u, ButtonEvent ev, const UiEnv *env, uint32_t now_ms)  { (void)u; (void)ev; (void)env; (void)now_ms; }
void ui_power_action(Ui *u, uint8_t a, uint32_t now_ms)                  { (void)u; (void)a; (void)now_ms; }
void ui_update(Ui *u, const UiEnv *env, UiOutput *out, uint32_t now_ms)
{
  (void)u; (void)env; (void)now_ms; memset(out, 0, sizeof(*out));
}
void ui_draw(const Ui *u, const UiEnv *env, Canvas *c, uint32_t now_ms)  { (void)u; (void)env; (void)c; (void)now_ms; }
