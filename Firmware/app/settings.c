/**
 * @file    settings.c
 * @brief   See settings.h. STUB: power, input and persistence workstream.
 */
#include "settings.h"

void settings_defaults(Settings *s)
{
  s->brightness = BRIGHT_MEDIUM;
  s->click_sound = true;
  s->battery_saved = 0xFFU;
  s->last_xmas_song = 0xFFU;
}
bool settings_load(Settings *s, const NvPort *nv) { (void)nv; settings_defaults(s); return false; }
int  settings_save(Settings *s, const NvPort *nv) { (void)s; (void)nv; return 0; }
