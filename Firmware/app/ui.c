/**
 * @file    ui.c
 * @brief   Ui: every screen of the UI/UX doc, the navigation between them,
 *          and drawing. See ui.h. Pure C, no hardware.
 *
 * One rule everywhere: BTN1 moves (NEXT, long = BACK), BTN2 acts (OK).
 * Screen changes fade through black in CFG_UI_TRANSITION_MS (the status bar
 * stays put when both screens have it); the menu slides; the panel fades in
 * at wake-up and out before Shutdown (dither + contrast together).
 */
#include "ui.h"
#include "rng.h"
#include "power_policy.h"
#include <string.h>

/* ------------------------------------------------------------ state */

#define NO_SCREEN   UI_SCR_COUNT    /* "black": the wake-up fade starts from it */
#define MENU_MAX    5U
#define SOUND_ROWS  3U              /* Volume, Clicks, Back */
#define SB_H        CFG_STATUSBAR_H
#define HINT_Y      57
#define LIST_ROWS   2U              /* visible music list rows (blue part) */

typedef struct
{
  uint8_t  screen;
  uint8_t  from;              /* screen being faded out, NO_SCREEN = black */
  uint8_t  menu_items[MENU_MAX];
  uint8_t  menu_count;
  uint8_t  menu_sel;
  uint8_t  list_sel;
  uint8_t  list_prev;
  uint8_t  bright_sel;
  uint8_t  bright_orig;
  uint8_t  song_row;
  uint8_t  last_contrast;
  uint8_t  pending_bright;
  uint8_t  xmas_song;
  int8_t   pending_adjust;
  bool     contrast_sent;
  bool     bowing;
  bool     sleep_fade;        /* goodnight / please charge: fading out */
  bool     pending_save;
  bool     pending_set_bright;
  bool     pending_xmas;
  bool     pending_sound;
  uint8_t  snd_volume;
  bool     snd_click;
  bool     song_was_playing;
  int16_t  fix_total;         /* clock fix: minutes moved so far */
  uint32_t start_ms;          /* ui_init: the wake-up fade */
  uint32_t screen_ms;         /* current screen entered */
  uint32_t anim_ms;           /* menu slide / list highlight start */
  uint32_t phase_ms;          /* bow start, sleep fade start */
  uint32_t fix_press_ms;      /* clock fix: last press (or entry) */
} UiState;

_Static_assert(sizeof(UiState) <= sizeof(((Ui *)0)->priv), "Ui.priv too small for UiState");

static UiState *st(Ui *u)             { return (UiState *)(void *)u->priv; }
static const UiState *cst(const Ui *u) { return (const UiState *)(const void *)u->priv; }

static bool is_home_layout(uint8_t s) { return (s == UI_SCR_HOME) || (s == UI_SCR_GOODNIGHT); }

static uint8_t list_rows(void) { return (uint8_t)(song_menu_count() + 1U); }

/* ------------------------------------------------------------ navigation */

static void go(Ui *u, uint8_t scr, uint32_t now)
{
  UiState *s = st(u);
  s->from = s->screen;
  s->screen = scr;
  s->screen_ms = now;
  s->anim_ms = now - CFG_UI_SLIDE_MS;   /* no slide in progress */
  s->sleep_fade = false;
  switch (scr)
  {
    case UI_SCR_GOODNIGHT:     frog_play(u->frog, FROG_ACT_GOODNIGHT, now); break;
    case UI_SCR_CLOCK_ERROR:   frog_play(u->frog, FROG_ACT_SAD, now); break;
    case UI_SCR_LOW_NOTICE:
    case UI_SCR_PLEASE_CHARGE: frog_play(u->frog, FROG_ACT_TIRED, now); break;
    case UI_SCR_CHARGING:      frog_play(u->frog, FROG_ACT_SLEEPING, now); break;
    case UI_SCR_PLAYING:       frog_play(u->frog, FROG_ACT_DANCE, now); break;
    case UI_SCR_SHOW:          break;   /* the show owns the frog */
    default:                   if (u->frog->action != FROG_ACT_IDLE) { frog_play(u->frog, FROG_ACT_IDLE, now); } break;
  }
}

static void open_menu(Ui *u, const UiEnv *env, UiMenuItem select, uint32_t now)
{
  UiState *s = st(u);
  s->menu_count = 0U;
  if (env->today != EVENT_NONE) { s->menu_items[s->menu_count++] = UI_MENU_PARTY; }
  s->menu_items[s->menu_count++] = UI_MENU_MUSIC;
  s->menu_items[s->menu_count++] = UI_MENU_BRIGHTNESS;
  s->menu_items[s->menu_count++] = UI_MENU_SOUND;
  s->menu_items[s->menu_count++] = UI_MENU_HOME;
  s->menu_sel = 0U;
  for (uint8_t i = 0; i < s->menu_count; i++) { if (s->menu_items[i] == (uint8_t)select) { s->menu_sel = i; } }
  go(u, UI_SCR_MENU, now);
}

static void start_show(Ui *u, const UiEnv *env, uint32_t now)
{
  UiState *s = st(u);
  uint8_t pick = 0U;
  if (env->today == EVENT_NONE) { go(u, UI_SCR_HOME, now); return; }
  if (env->today == EVENT_NEW_YEAR)
  {
    pick = song_xmas_pick(env->last_xmas_song, rng_next(&u->rng));
    s->xmas_song = pick;
    s->pending_xmas = true;
  }
  mp_stop(u->music);
  show_start(u->show, env->today, env->show_number, pick, u->frog, u->music, rng_next(&u->rng), now);
  go(u, UI_SCR_SHOW, now);
}

static void play_song(Ui *u, uint8_t row, uint32_t now)
{
  UiState *s = st(u);
  s->song_row = row;
  s->bowing = false;
  s->song_was_playing = false;
  mp_play(u->music, song_menu_at(row), now);
  frog_set_outfit(u->frog, (uint8_t)(u->frog->outfit | FROG_HEADPHONES));
  go(u, UI_SCR_PLAYING, now);
}

static void leave_playing(Ui *u, uint32_t now)
{
  mp_stop(u->music);
  st(u)->bowing = false;
  frog_set_outfit(u->frog, (uint8_t)(u->frog->outfit & ~FROG_HEADPHONES));
  go(u, UI_SCR_MUSIC, now);
}

static void set_preview(UiState *s, uint8_t level)
{
  s->bright_sel = level;
  s->pending_set_bright = true;
  s->pending_bright = level;
}

/* ------------------------------------------------------------ public */

void ui_init(Ui *u, Frog *frog, MusicPlayer *music, Show *show,
             UiStart start, const UiEnv *env, uint32_t seed, uint32_t now_ms)
{
  UiState *s;
  memset(u, 0, sizeof(*u));
  u->frog = frog; u->music = music; u->show = show; u->rng = seed;
  s = st(u);
  s->screen = NO_SCREEN;
  s->start_ms = now_ms;
  switch (start)
  {
    case UI_START_SHOW:          start_show(u, env, now_ms); break;
    case UI_START_LOW_NOTICE:    go(u, UI_SCR_LOW_NOTICE, now_ms); break;
    case UI_START_EMPTY_ICON:    go(u, UI_SCR_EMPTY_ICON, now_ms); break;
    case UI_START_PLEASE_CHARGE: go(u, UI_SCR_PLEASE_CHARGE, now_ms); break;
    case UI_START_CHARGING:      go(u, UI_SCR_CHARGING, now_ms); break;
    case UI_START_CLOCK_ERROR:   go(u, UI_SCR_CLOCK_ERROR, now_ms); break;
    case UI_START_HOME:
    default:                     go(u, UI_SCR_HOME, now_ms); frog_play(frog, FROG_ACT_WAKE, now_ms); break;
  }
}

void ui_button(Ui *u, ButtonEvent ev, const UiEnv *env, uint32_t now_ms)
{
  UiState *s = st(u);
  if (ev == BTN_NONE) { return; }

  switch (s->screen)
  {
    case UI_SCR_SHOW:
      if ((ev == BTN_BACK) || (ev == BTN_HOME)) { show_skip(u->show); }   /* ends on home */
      return;
    case UI_SCR_EMPTY_ICON:
    case UI_SCR_PLEASE_CHARGE:
      return;
    case UI_SCR_CLOCK_FIX:
      if (ev == BTN_SECRET) { go(u, env->clock_trusted ? UI_SCR_HOME : UI_SCR_CLOCK_ERROR, now_ms); }
      else if (ev == BTN_HOME) { s->fix_press_ms = now_ms; }   /* a slow -1 press: not a minute */
      else
      {
        int8_t d = (ev == BTN_OK) ? -1 : 1;
        s->fix_press_ms = now_ms;
        s->pending_adjust = (int8_t)(s->pending_adjust + d);
        s->fix_total = (int16_t)(s->fix_total + d);
      }
      return;
    case UI_SCR_GOODNIGHT:
      if (ev == BTN_HOME) { return; }   /* asked for it: keep going to sleep */
      if (ev != BTN_SECRET)
      {
        go(u, UI_SCR_HOME, now_ms);
        frog_play(u->frog, FROG_ACT_STARTLED, now_ms);
        return;
      }
      break;
    default:
      break;
  }

  if (ev == BTN_SECRET)
  {
    if (s->screen == UI_SCR_PLAYING) { mp_stop(u->music); s->bowing = false; }
    s->fix_total = 0;
    s->fix_press_ms = now_ms;
    go(u, UI_SCR_CLOCK_FIX, now_ms);
    return;
  }

  if (ev == BTN_HOME)
  {
    switch (s->screen)
    {
      case UI_SCR_HOME:
      case UI_SCR_CLOCK_ERROR:
        go(u, UI_SCR_GOODNIGHT, now_ms);          /* yawn, fade, Shutdown */
        break;
      case UI_SCR_PLAYING:
        mp_stop(u->music);
        s->bowing = false;
        frog_set_outfit(u->frog, (uint8_t)(u->frog->outfit & ~FROG_HEADPHONES));
        go(u, UI_SCR_HOME, now_ms);
        break;
      case UI_SCR_BRIGHTNESS:
        if (!env->brightness_locked) { set_preview(s, s->bright_orig); }   /* unsaved: undo */
        go(u, UI_SCR_HOME, now_ms);
        break;
      default:                                     /* menu, lists, notices, charging */
        go(u, UI_SCR_HOME, now_ms);
        break;
    }
    return;
  }

  switch (s->screen)
  {
    case UI_SCR_HOME:
      if (ev == BTN_OK)        { frog_play(u->frog, FROG_ACT_BOOP, now_ms); }
      else if (ev == BTN_NEXT) { open_menu(u, env, UI_MENU_PARTY, now_ms); }
      break;

    case UI_SCR_MENU:
      if (ev == BTN_NEXT)
      {
        s->menu_sel = (uint8_t)((s->menu_sel + 1U) % s->menu_count);
        s->anim_ms = now_ms;
      }
      else if (ev == BTN_BACK) { go(u, UI_SCR_HOME, now_ms); }
      else
      {
        switch (s->menu_items[s->menu_sel])
        {
          case UI_MENU_PARTY:      start_show(u, env, now_ms); break;
          case UI_MENU_MUSIC:      s->list_sel = 0U; s->list_prev = 0U; go(u, UI_SCR_MUSIC, now_ms); break;
          case UI_MENU_BRIGHTNESS:
            s->bright_orig = (uint8_t)env->brightness;
            s->bright_sel = (uint8_t)env->brightness;
            go(u, UI_SCR_BRIGHTNESS, now_ms);
            break;
          case UI_MENU_SOUND:
            s->snd_volume = (uint8_t)env->volume;
            s->snd_click = env->click_sound;
            s->list_sel = 0U; s->list_prev = 0U;
            go(u, UI_SCR_SOUND, now_ms);
            break;
          default:                 go(u, UI_SCR_HOME, now_ms); break;
        }
      }
      break;

    case UI_SCR_MUSIC:
      if (ev == BTN_NEXT)
      {
        s->list_prev = s->list_sel;
        s->list_sel = (uint8_t)((s->list_sel + 1U) % list_rows());
        s->anim_ms = now_ms;
      }
      else if ((ev == BTN_BACK) || (s->list_sel == list_rows() - 1U)) { open_menu(u, env, UI_MENU_MUSIC, now_ms); }
      else { play_song(u, s->list_sel, now_ms); }
      break;

    case UI_SCR_SOUND:
      if (ev == BTN_NEXT)
      {
        s->list_prev = s->list_sel;
        s->list_sel = (uint8_t)((s->list_sel + 1U) % SOUND_ROWS);
        s->anim_ms = now_ms;
      }
      else if ((ev == BTN_BACK) || (s->list_sel == SOUND_ROWS - 1U)) { open_menu(u, env, UI_MENU_SOUND, now_ms); }
      else if (s->list_sel == 0U)
      {
        s->snd_volume = (uint8_t)((s->snd_volume + 1U) % (uint8_t)VOL_COUNT);
        s->pending_sound = true;
        mp_giggle(u->music, now_ms);      /* hear the new level (the app sets it this frame) */
      }
      else
      {
        s->snd_click = !s->snd_click;
        s->pending_sound = true;
      }
      break;

    case UI_SCR_PLAYING:
      if (ev == BTN_OK) { leave_playing(u, now_ms); }   /* BTN1 does nothing: no stray skips */
      break;

    case UI_SCR_BRIGHTNESS:
      if (env->brightness_locked) { open_menu(u, env, UI_MENU_BRIGHTNESS, now_ms); }
      else if (ev == BTN_NEXT)    { set_preview(s, (uint8_t)((s->bright_sel + 1U) % BRIGHT_COUNT)); }
      else if (ev == BTN_OK)
      {
        s->pending_save = true;
        s->pending_bright = s->bright_sel;
        open_menu(u, env, UI_MENU_BRIGHTNESS, now_ms);
      }
      else
      {
        set_preview(s, s->bright_orig);
        open_menu(u, env, UI_MENU_BRIGHTNESS, now_ms);
      }
      break;

    case UI_SCR_LOW_NOTICE:
    case UI_SCR_CHARGING:
      go(u, UI_SCR_HOME, now_ms);
      break;

    case UI_SCR_CLOCK_ERROR:
      if (ev == BTN_NEXT)    { open_menu(u, env, UI_MENU_PARTY, now_ms); }
      else if (ev == BTN_OK) { go(u, UI_SCR_HOME, now_ms); }
      break;

    default:
      break;
  }
}

bool ui_power_action(Ui *u, uint8_t power_action, uint32_t now_ms)
{
  UiState *s = st(u);
  uint8_t scr = s->screen;
  bool busy = (scr == UI_SCR_SHOW) || (scr == UI_SCR_PLAYING) || (scr == UI_SCR_CLOCK_FIX);
  bool ending = (scr == UI_SCR_EMPTY_ICON) || (scr == UI_SCR_PLEASE_CHARGE);

  if (power_action == (uint8_t)PP_EMPTY_SHUTDOWN)
  {
    if (ending) { return true; }          /* already on its way down */
    if ((scr == UI_SCR_SHOW) && show_running(u->show)) { show_skip(u->show); }
    mp_stop(u->music);
    s->bowing = false;
    go(u, UI_SCR_PLEASE_CHARGE, now_ms);
  }
  else if (power_action == (uint8_t)PP_GOODNIGHT)
  {
    if (scr == UI_SCR_GOODNIGHT) { return true; }
    if (busy || ending || (scr == UI_SCR_CHARGING)) { return false; }
    go(u, UI_SCR_GOODNIGHT, now_ms);
  }
  else if (power_action == (uint8_t)PP_CHARGE_SCREEN)
  {
    if (scr == UI_SCR_CHARGING) { return true; }
    if (busy || ending) { return false; }
    go(u, UI_SCR_CHARGING, now_ms);
  }
  return true;
}

void ui_event_began(Ui *u, const UiEnv *env, uint32_t now_ms)
{
  UiState *s = st(u);
  uint8_t scr = s->screen;
  if (env->today == EVENT_NONE) { return; }
  if ((scr == UI_SCR_EMPTY_ICON) || (scr == UI_SCR_PLEASE_CHARGE)) { return; }
  if ((scr == UI_SCR_SHOW) && show_running(u->show)) { return; }
  s->bowing = false;
  start_show(u, env, now_ms);      /* stops any song; go() ends a sleep fade */
}

static uint8_t wanted_contrast(const UiState *s, const UiEnv *env, uint32_t now)
{
  uint32_t base, scale = 256U;
  if (s->screen == UI_SCR_CHARGING)                                { base = CFG_UI_DIM_CONTRAST; }
  else if ((s->screen == UI_SCR_BRIGHTNESS) && !env->brightness_locked) { base = gfx_contrast_for(s->bright_sel); }
  else                                                             { base = gfx_contrast_for((uint8_t)env->brightness); }
  if ((uint32_t)(now - s->start_ms) < CFG_UI_WAKE_FADE_MS) { scale = gfx_ease(now - s->start_ms, CFG_UI_WAKE_FADE_MS); }
  if (s->sleep_fade) { scale = 256U - gfx_ease(now - s->phase_ms, CFG_UI_SLEEP_FADE_MS); }
  return (uint8_t)((base * scale) >> 8);
}

void ui_update(Ui *u, const UiEnv *env, UiOutput *out, uint32_t now_ms)
{
  UiState *s = st(u);
  uint32_t t = now_ms - s->screen_ms;
  uint8_t outfit;
  memset(out, 0, sizeof(*out));

  /* screen logic */
  switch (s->screen)
  {
    case UI_SCR_SHOW:
      show_update(u->show, now_ms);
      out->busy = true;
      if (!show_running(u->show))
      {
        mp_stop(u->music);
        go(u, UI_SCR_HOME, now_ms);
        out->busy = false;
      }
      break;

    case UI_SCR_PLAYING:
      out->busy = true;
      frog_set_beat(u->frog, mp_beat_ms(u->music), mp_note_started(u->music));
      if (!s->bowing)
      {
        if (mp_is_playing(u->music)) { s->song_was_playing = true; }
        else
        {
          s->bowing = true;
          s->phase_ms = now_ms;
          frog_play(u->frog, FROG_ACT_BOW, now_ms);
        }
      }
      else if (((uint32_t)(now_ms - s->phase_ms) >= CFG_UI_BOW_MS) && frog_action_done(u->frog, now_ms))
      {
        leave_playing(u, now_ms);
        out->busy = false;
      }
      break;

    case UI_SCR_CLOCK_FIX:
      out->busy = true;
      if ((uint32_t)(now_ms - s->fix_press_ms) >= CFG_UI_FIX_IDLE_MS)
      {
        /* nobody is setting the clock (both buttons pressed in a bag?) */
        go(u, env->clock_trusted ? UI_SCR_HOME : UI_SCR_CLOCK_ERROR, now_ms);
        out->busy = false;
      }
      break;

    case UI_SCR_LOW_NOTICE:
      if (t >= CFG_UI_LOW_NOTICE_MS) { go(u, UI_SCR_HOME, now_ms); frog_play(u->frog, FROG_ACT_WAKE, now_ms); }
      break;

    case UI_SCR_EMPTY_ICON:
      if (t >= CFG_UI_EMPTY_ICON_MS) { out->sleep_now = true; }
      break;

    case UI_SCR_PLEASE_CHARGE:
      if (!s->sleep_fade && (t >= CFG_UI_PLEASE_CHARGE_MS)) { s->sleep_fade = true; s->phase_ms = now_ms; }
      break;

    case UI_SCR_GOODNIGHT:
      if (!s->sleep_fade && (t >= CFG_UI_GOODNIGHT_MS) && frog_action_done(u->frog, now_ms))
      {
        s->sleep_fade = true;
        s->phase_ms = now_ms;
      }
      break;

    case UI_SCR_CHARGING:
      if ((env->battery_state != BATT_CHARGING) && (env->battery_state != BATT_FULL)) { go(u, UI_SCR_HOME, now_ms); }
      break;

    default:
      break;
  }
  if (s->sleep_fade && ((uint32_t)(now_ms - s->phase_ms) >= CFG_UI_SLEEP_FADE_MS)) { out->sleep_now = true; }

  /* the frog: outfit, idle after one-shot moves, animation, sounds */
  if (s->screen != UI_SCR_SHOW)
  {
    outfit = (env->today != EVENT_NONE) ? FROG_HAT : 0U;
    if (s->screen == UI_SCR_PLAYING) { outfit |= FROG_HEADPHONES; }
    if (u->frog->outfit != outfit) { frog_set_outfit(u->frog, outfit); }
    if ((s->screen == UI_SCR_HOME) &&
        ((u->frog->action == FROG_ACT_WAKE) || (u->frog->action == FROG_ACT_BOOP) || (u->frog->action == FROG_ACT_STARTLED)) &&
        frog_action_done(u->frog, now_ms))
    {
      frog_play(u->frog, FROG_ACT_IDLE, now_ms);
    }
    frog_update(u->frog, now_ms);
    out->sfx = frog_take_sfx(u->frog);
  }

  /* requests to the app */
  if (s->pending_set_bright) { out->set_brightness = true; out->brightness = (Brightness)s->pending_bright; }
  if (s->pending_save)       { out->save_settings = true; out->brightness = (Brightness)s->pending_bright; }
  if (s->pending_xmas)       { out->xmas_song_set = true; out->xmas_song = s->xmas_song; }
  if (s->pending_sound)      { out->sound_set = true; out->volume = (Volume)s->snd_volume; out->click_sound = s->snd_click; }
  s->pending_sound = false;
  out->clock_adjust_min = s->pending_adjust;
  s->pending_set_bright = false;
  s->pending_save = false;
  s->pending_xmas = false;
  s->pending_adjust = 0;
  out->dim = (s->screen == UI_SCR_CHARGING);

  {
    uint8_t c = wanted_contrast(s, env, now_ms);
    if (!s->contrast_sent || (c != s->last_contrast))
    {
      out->set_contrast = true;
      out->contrast = c;
      s->last_contrast = c;
      s->contrast_sent = true;
    }
  }
}

UiScreen   ui_screen(const Ui *u)              { return (UiScreen)cst(u)->screen; }
UiMenuItem ui_menu_selected(const Ui *u)       { return (UiMenuItem)cst(u)->menu_items[cst(u)->menu_sel]; }
uint8_t    ui_list_selected(const Ui *u)       { return cst(u)->list_sel; }
Brightness ui_brightness_selected(const Ui *u) { return (Brightness)cst(u)->bright_sel; }

/* ============================================================ drawing */

static const GfxColor W = GFX_WHITE;
static const GfxColor K = GFX_BLACK;

static char *fmt_u(char *p, uint32_t v)
{
  char tmp[10];
  uint8_t n = 0;
  do { tmp[n++] = (char)('0' + v % 10U); v /= 10U; } while (v != 0U);
  while (n != 0U) { *p++ = tmp[--n]; }
  *p = '\0';
  return p;
}

static char *fmt_2(char *p, uint32_t v)
{
  *p++ = (char)('0' + (v / 10U) % 10U);
  *p++ = (char)('0' + v % 10U);
  *p = '\0';
  return p;
}

static void fmt_mmss(char *p, uint32_t ms)
{
  uint32_t s = ms / 1000U;
  p = fmt_u(p, s / 60U);
  *p++ = ':';
  (void)fmt_2(p, s % 60U);
}

/* Text cut to max_w pixels, ending in ".." when it doesn't fit. */
static void text_fit(Canvas *c, int16_t x, int16_t y, const Font *f, const char *s, int16_t max_w, GfxColor col)
{
  char buf[40];
  uint8_t n = 0;
  if (gfx_text_width(f, s) <= max_w) { (void)gfx_text(c, x, y, f, s, col); return; }
  while ((s[n] != '\0') && (n < sizeof(buf) - 3U))
  {
    buf[n] = s[n];
    buf[n + 1U] = '.'; buf[n + 2U] = '.'; buf[n + 3U] = '\0';
    if (gfx_text_width(f, buf) > max_w) { break; }
    n++;
  }
  buf[n] = '.'; buf[n + 1U] = '.'; buf[n + 2U] = '\0';
  (void)gfx_text(c, x, y, f, buf, col);
}

/* ------------------------------------------------------------ icons */

static const uint8_t k_bolt_data[] = { 0x18, 0x30, 0x60, 0xF8, 0x30, 0x60, 0xC0 };   /* 5x7 */
static const Bitmap  k_bolt = { 5, 7, 0U, k_bolt_data, NULL };
static const uint8_t k_note_data[] = { 0x30, 0x28, 0x24, 0x20, 0xE0, 0xE0, 0x40 };   /* 6x7 eighth note */
static const Bitmap  k_note = { 6, 7, 0U, k_note_data, NULL };
static const uint8_t k_back_data[] = { 0x20, 0x60, 0xFC, 0x64, 0x24, 0x04, 0x18 };   /* 6x7 return arrow */
static const Bitmap  k_back = { 6, 7, 0U, k_back_data, NULL };

static GfxColor other(GfxColor c) { return (c == W) ? K : W; }

static void icon_notes(Canvas *c, int16_t cx, int16_t cy, GfxColor col)
{
  gfx_fill_circle(c, (int16_t)(cx - 5), (int16_t)(cy + 5), 2, col);
  gfx_fill_circle(c, (int16_t)(cx + 4), (int16_t)(cy + 3), 2, col);
  gfx_vline(c, (int16_t)(cx - 3), (int16_t)(cy - 5), 10, col);
  gfx_vline(c, (int16_t)(cx + 6), (int16_t)(cy - 7), 10, col);
  for (int16_t i = 0; i < 3; i++) { gfx_line(c, (int16_t)(cx - 3), (int16_t)(cy - 5 + i), (int16_t)(cx + 6), (int16_t)(cy - 7 + i), col); }
}

static void icon_sun(Canvas *c, int16_t cx, int16_t cy, uint8_t r, GfxColor col)
{
  static const int8_t dir[8][2] = { { 10, 0 }, { 7, 7 }, { 0, 10 }, { -7, 7 }, { -10, 0 }, { -7, -7 }, { 0, -10 }, { 7, -7 } };
  int16_t a = (int16_t)(r + 2), b = (int16_t)(r + 2 + (r + 1) / 2);
  gfx_fill_circle(c, cx, cy, r, col);
  for (uint8_t i = 0; i < 8U; i++)
  {
    gfx_line(c, (int16_t)(cx + dir[i][0] * a / 10), (int16_t)(cy + dir[i][1] * a / 10),
             (int16_t)(cx + dir[i][0] * b / 10), (int16_t)(cy + dir[i][1] * b / 10), col);
  }
}

/* Speaker with `waves` arcs (0..2), about 18 x 13 px around cx, cy. */
static void icon_speaker(Canvas *c, int16_t cx, int16_t cy, uint8_t waves, GfxColor col)
{
  int16_t x = (int16_t)(cx - 8);
  gfx_fill_rect(c, x, (int16_t)(cy - 2), 3, 5, col);
  for (int16_t i = 0; i < 4; i++) { gfx_vline(c, (int16_t)(x + 3 + i), (int16_t)(cy - 2 - i), (int16_t)(5 + 2 * i), col); }
  for (uint8_t w = 0; w < waves; w++)
  {
    int16_t ax = (int16_t)(cx + 1 + w * 4), r = (int16_t)(2 + w * 2);
    gfx_vline(c, (int16_t)(ax + 1), (int16_t)(cy - r + 1), (int16_t)(2 * r - 1), col);
    gfx_pixel(c, ax, (int16_t)(cy - r), col);
    gfx_pixel(c, ax, (int16_t)(cy + r), col);
  }
}

static void icon_frog_face(Canvas *c, int16_t cx, int16_t cy, GfxColor col)
{
  GfxColor o = other(col);
  gfx_fill_round_rect(c, (int16_t)(cx - 10), (int16_t)(cy - 3), 21, 11, 5, col);
  gfx_fill_circle(c, (int16_t)(cx - 5), (int16_t)(cy - 4), 4, col);
  gfx_fill_circle(c, (int16_t)(cx + 5), (int16_t)(cy - 4), 4, col);
  gfx_fill_circle(c, (int16_t)(cx - 5), (int16_t)(cy - 4), 2, o);
  gfx_fill_circle(c, (int16_t)(cx + 5), (int16_t)(cy - 4), 2, o);
  gfx_pixel(c, (int16_t)(cx - 4), (int16_t)(cy - 5), col);     /* eye shine */
  gfx_pixel(c, (int16_t)(cx + 6), (int16_t)(cy - 5), col);
  gfx_hline(c, (int16_t)(cx - 3), (int16_t)(cy + 4), 7, o);    /* smile */
  gfx_pixel(c, (int16_t)(cx - 4), (int16_t)(cy + 3), o);
  gfx_pixel(c, (int16_t)(cx + 4), (int16_t)(cy + 3), o);
}

static void icon_cake(Canvas *c, int16_t cx, int16_t cy, GfxColor col, uint32_t now)
{
  GfxColor o = other(col);
  gfx_fill_round_rect(c, (int16_t)(cx - 9), (int16_t)(cy - 1), 19, 10, 2, col);
  for (int16_t x = -7; x <= 7; x += 2) { gfx_pixel(c, (int16_t)(cx + x), (int16_t)(cy + 2 + ((x / 2) & 1)), o); }  /* icing */
  gfx_hline(c, (int16_t)(cx - 9), (int16_t)(cy + 5), 19, o);
  gfx_fill_rect(c, (int16_t)(cx - 1), (int16_t)(cy - 7), 3, 5, col);
  gfx_fill_circle(c, cx + 0, (int16_t)(cy - 10), 1, col);
  gfx_pixel(c, (int16_t)(cx + (((now / 160U) & 1U) ? 1 : 0)), (int16_t)(cy - 12), col);   /* flicker */
}

static void icon_firework(Canvas *c, int16_t cx, int16_t cy, GfxColor col, uint32_t now)
{
  static const int8_t dir[8][2] = { { 10, 0 }, { 7, 7 }, { 0, 10 }, { -7, 7 }, { -10, 0 }, { -7, -7 }, { 0, -10 }, { 7, -7 } };
  uint8_t pulse = (uint8_t)((now / 200U) % 3U);
  gfx_fill_circle(c, cx, cy, 1, col);
  for (uint8_t i = 0; i < 8U; i++)
  {
    int16_t a = 3 + pulse, b = 7 + pulse;
    gfx_line(c, (int16_t)(cx + dir[i][0] * a / 10), (int16_t)(cy + dir[i][1] * a / 10),
             (int16_t)(cx + dir[i][0] * b / 10), (int16_t)(cy + dir[i][1] * b / 10), col);
    gfx_pixel(c, (int16_t)(cx + dir[i][0] * (b + 2) / 10), (int16_t)(cy + dir[i][1] * (b + 2) / 10), col);
  }
}

static void icon_lock(Canvas *c, int16_t cx, int16_t cy, GfxColor col)
{
  GfxColor o = other(col);
  gfx_round_rect(c, (int16_t)(cx - 5), (int16_t)(cy - 10), 11, 14, 5, col);
  gfx_round_rect(c, (int16_t)(cx - 4), (int16_t)(cy - 9), 9, 12, 4, col);
  gfx_fill_round_rect(c, (int16_t)(cx - 8), (int16_t)(cy - 3), 17, 12, 2, col);
  gfx_fill_circle(c, cx, (int16_t)(cy + 1), 1, o);
  gfx_vline(c, cx, (int16_t)(cy + 2), 4, o);
}

/* Battery outline with a nub; fill_px of the inside filled. */
static void icon_battery(Canvas *c, int16_t x, int16_t y, int16_t w, int16_t h, int16_t fill_px, bool outline, GfxColor col)
{
  int16_t nub_h = (int16_t)(h / 2);
  if (outline) { gfx_round_rect(c, x, y, w, h, 2, col); }
  gfx_fill_rect(c, (int16_t)(x + w), (int16_t)(y + (h - nub_h) / 2), 2, nub_h, col);
  if (fill_px > 0) { gfx_fill_rect(c, (int16_t)(x + 2), (int16_t)(y + 2), fill_px, (int16_t)(h - 4), col); }
}

static void icon_plug(Canvas *c, int16_t x, int16_t y, GfxColor col)
{
  /* cable from the left edge into a plug whose prongs point right, x..x+20 */
  gfx_line(c, 0, (int16_t)(y + 9), (int16_t)(x - 4), (int16_t)(y + 9), col);
  gfx_line(c, (int16_t)(x - 4), (int16_t)(y + 9), x, (int16_t)(y + 5), col);
  gfx_fill_round_rect(c, x, (int16_t)(y + 1), 10, 9, 2, col);
  gfx_fill_rect(c, (int16_t)(x + 10), (int16_t)(y + 2), 2, 7, col);
  gfx_fill_rect(c, (int16_t)(x + 12), (int16_t)(y + 2), 5, 2, col);
  gfx_fill_rect(c, (int16_t)(x + 12), (int16_t)(y + 7), 5, 2, col);
}

static void icon_check(Canvas *c, int16_t x, int16_t y, GfxColor col)
{
  for (int16_t i = 0; i < 2; i++)
  {
    gfx_line(c, x, (int16_t)(y + 3 + i), (int16_t)(x + 2), (int16_t)(y + 5 + i), col);
    gfx_line(c, (int16_t)(x + 2), (int16_t)(y + 5 + i), (int16_t)(x + 7), (int16_t)(y + i), col);
  }
}

static void icon_cracked_clock(Canvas *c, int16_t cx, int16_t cy, uint8_t r, GfxColor col)
{
  GfxColor o = other(col);
  gfx_circle(c, cx, cy, r, col);
  gfx_circle(c, cx, cy, (uint8_t)(r - 1U), col);
  for (uint8_t i = 0; i < 4U; i++)   /* hour ticks */
  {
    static const int8_t d[4][2] = { { 0, -1 }, { 1, 0 }, { 0, 1 }, { -1, 0 } };
    gfx_pixel(c, (int16_t)(cx + d[i][0] * (r - 4)), (int16_t)(cy + d[i][1] * (r - 4)), col);
  }
  gfx_line(c, cx, cy, (int16_t)(cx - 3), (int16_t)(cy - r + 5), col);   /* hands, stopped */
  gfx_line(c, cx, cy, (int16_t)(cx + r - 4), (int16_t)(cy + 2), col);
  gfx_fill_circle(c, cx, cy, 1, col);
  /* the crack: a black zigzag through the ring with a lifted shard */
  gfx_line(c, (int16_t)(cx + 2), (int16_t)(cy - r - 1), (int16_t)(cx + 4), (int16_t)(cy - r + 4), o);
  gfx_line(c, (int16_t)(cx + 3), (int16_t)(cy - r - 1), (int16_t)(cx + 5), (int16_t)(cy - r + 4), o);
  gfx_line(c, (int16_t)(cx + 4), (int16_t)(cy - r + 4), (int16_t)(cx + 1), (int16_t)(cy - r + 7), col);
  gfx_line(c, (int16_t)(cx + 1), (int16_t)(cy - r + 7), (int16_t)(cx + 4), (int16_t)(cy - 1), col);
  gfx_pixel(c, (int16_t)(cx + r + 2), (int16_t)(cy - r + 1), col);
  gfx_pixel(c, (int16_t)(cx + r + 4), (int16_t)(cy - r - 1), col);
}

/* ------------------------------------------------------------ chrome */

/* Two-colour panel: the yellow band (rows 0..YB-1) holds the battery and the
 * screen's title; everything else sits in the blue part, from row BLUE. */
#define YB    CFG_YELLOW_ROWS
#define BLUE  (CFG_YELLOW_ROWS + 1)

static void draw_status(Canvas *c, const UiEnv *env, const char *title, uint32_t now)
{
  char pct[4];
  const int16_t bx = 104, bw = 22, by = 3;
  bool usb = (env->battery_state == BATT_CHARGING) || (env->battery_state == BATT_FULL);
  bool low = (env->battery_state == BATT_LOW) || (env->battery_state == BATT_EMPTY);

  if (title != NULL) { text_fit(c, 0, 2, &FONT_MEDIUM, title, 92, W); }
  if (!low || (((now / 500U) & 1U) == 0U))   /* the outline blinks below 20 % */
  {
    gfx_round_rect(c, bx, by, bw, 9, 2, W);
    gfx_fill_rect(c, (int16_t)(bx + bw), (int16_t)(by + 3), 2, 3, W);
  }
  (void)fmt_u(pct, env->battery_percent > 100U ? 100U : env->battery_percent);
  (void)gfx_text_center(c, (int16_t)(bx + bw / 2), (int16_t)(by + 1), &FONT_SMALL, pct, W);
  if (usb) { gfx_bitmap(c, (int16_t)(bx - 7), (int16_t)(by + 1), &k_bolt, W, false); }
}

static void draw_hints(Canvas *c, const char *btn1, const char *btn2)
{
  const char *left = CFG_BTN1_IS_LEFT ? btn1 : btn2;
  const char *right = CFG_BTN1_IS_LEFT ? btn2 : btn1;
  if (left != NULL)
  {
    gfx_fill_circle(c, 1, HINT_Y + 3, 1, W);
    (void)gfx_text(c, 5, HINT_Y, &FONT_SMALL, left, W);
  }
  if (right != NULL)
  {
    int16_t w = gfx_text_width(&FONT_SMALL, right);
    gfx_fill_circle(c, 126, HINT_Y + 3, 1, W);
    (void)gfx_text(c, (int16_t)(122 - w), HINT_Y, &FONT_SMALL, right, W);
  }
}

static void draw_frog(const Ui *u, Canvas *c, int16_t x, int16_t y, uint8_t scale, uint32_t now)
{
  Frog f = *u->frog;   /* a copy: drawing never moves the real frog */
  f.x = x;
  f.y = y;
  frog_draw(&f, c, now, scale);
}

/* ------------------------------------------------------------ screens */

static const char *menu_name(uint8_t item)
{
  switch (item)
  {
    case UI_MENU_PARTY:      return "Party again";
    case UI_MENU_MUSIC:      return "Music";
    case UI_MENU_BRIGHTNESS: return "Brightness";
    case UI_MENU_SOUND:      return "Sound";
    default:                 return "Home";
  }
}

static void draw_menu_icon(Canvas *c, uint8_t item, int16_t cx, int16_t cy, GfxColor col, const UiEnv *env, uint32_t now)
{
  switch (item)
  {
    case UI_MENU_PARTY:
      if (env->today == EVENT_NEW_YEAR) { icon_firework(c, cx, cy, col, now); } else { icon_cake(c, cx, (int16_t)(cy + 1), col, now); }
      break;
    case UI_MENU_MUSIC:      icon_notes(c, cx, cy, col); break;
    case UI_MENU_BRIGHTNESS: icon_sun(c, cx, cy, 4, col); break;
    case UI_MENU_SOUND:      icon_speaker(c, cx, cy, 2U, col); break;
    default:                 icon_frog_face(c, cx, (int16_t)(cy + 1), col); break;
  }
}

static void draw_menu(const UiState *s, const UiEnv *env, Canvas *c, uint32_t now)
{
  const int16_t spacing = 50, cy = 36;
  uint16_t e = gfx_ease(now - s->anim_ms, CFG_UI_SLIDE_MS);
  int16_t offset = (int16_t)((spacing * (256 - e)) >> 8);
  for (int16_t k = -2; k <= 2; k++)
  {
    uint8_t idx = (uint8_t)((s->menu_sel + s->menu_count * 2 + k) % s->menu_count);
    int16_t cx = (int16_t)(64 + k * spacing + offset);
    int16_t d = (int16_t)((cx > 64) ? (cx - 64) : (64 - cx));
    int16_t t = (int16_t)((d >= spacing) ? 256 : (d * 256 / spacing));
    int16_t w = (int16_t)(46 - (14 * t >> 8)), h = (int16_t)(34 - (10 * t >> 8));
    bool big = d < spacing / 2;
    if ((cx + w / 2 < 0) || (cx - w / 2 > 127)) { continue; }
    if (big) { gfx_fill_round_rect(c, (int16_t)(cx - w / 2), (int16_t)(cy - h / 2), w, h, 5, W); }
    else     { gfx_round_rect(c, (int16_t)(cx - w / 2), (int16_t)(cy - h / 2), w, h, 4, W); }
    draw_menu_icon(c, s->menu_items[idx], cx, cy, big ? K : W, env, now);
  }
  draw_hints(c, "next", "open");
}

static int16_t list_first(uint8_t sel)
{
  uint8_t rows = list_rows();
  int16_t first = (int16_t)sel - 1;
  if (first > (int16_t)rows - (int16_t)LIST_ROWS) { first = (int16_t)rows - (int16_t)LIST_ROWS; }
  if (first < 0) { first = 0; }
  return first;
}

static void draw_music(const UiState *s, Canvas *c, uint32_t now)
{
  const int16_t top = 20, pitch = 17;
  uint8_t rows = list_rows();
  int16_t first = list_first(s->list_sel);
  int16_t y_new = (int16_t)(top + (s->list_sel - first) * pitch);
  int16_t y_old = (int16_t)(top + ((int16_t)s->list_prev - first) * pitch);
  uint16_t e = gfx_ease(now - s->anim_ms, CFG_UI_SLIDE_MS);
  int16_t y_pill;
  if ((list_first(s->list_prev) != first) || (y_old < top) || (y_old > top + (int16_t)(LIST_ROWS - 1U) * pitch)) { y_old = y_new; }
  y_pill = (int16_t)(y_old + (((y_new - y_old) * (int16_t)e) >> 8));
  gfx_fill_round_rect(c, 2, y_pill, 124, 15, 4, W);
  for (uint8_t i = 0; i < LIST_ROWS; i++)
  {
    uint8_t row = (uint8_t)(first + i);
    int16_t y = (int16_t)(top + i * pitch);
    if (row >= rows) { break; }
    if (row == rows - 1U)
    {
      gfx_bitmap(c, 7, (int16_t)(y + 4), &k_back, GFX_INVERT, false);
      (void)gfx_text(c, 17, (int16_t)(y + 1), &FONT_MEDIUM, "Back", GFX_INVERT);
    }
    else
    {
      gfx_bitmap(c, 7, (int16_t)(y + 4), &k_note, GFX_INVERT, false);
      text_fit(c, 17, (int16_t)(y + 1), &FONT_MEDIUM, song_title(song_menu_at(row)), 104, GFX_INVERT);
    }
  }
  if (rows > LIST_ROWS)   /* scroll marks */
  {
    if (first > 0) { gfx_pixel(c, 126, top - 2, W); }
    if (first + (int16_t)LIST_ROWS < rows) { gfx_pixel(c, 126, (int16_t)(top + LIST_ROWS * pitch), W); }
  }
  draw_hints(c, "next", (s->list_sel == rows - 1U) ? "back" : "play");
}

static void draw_playing(const Ui *u, const UiState *s, Canvas *c, uint32_t now)
{
  const char *title = song_title(song_menu_at(s->song_row));
  int16_t tw = gfx_text_width(&FONT_MEDIUM, title);
  uint32_t total = song_length_ms(song_menu_at(s->song_row));
  uint32_t el = s->bowing ? total : mp_elapsed_ms(u->music, now);
  char a[8], b[8];

  if (tw <= 124) { (void)gfx_text_center(c, 64, 2, &FONT_MEDIUM, title, W); }
  else
  {
    int16_t gap = 32, off = (int16_t)(((now - s->screen_ms) / 40U) % (uint32_t)(tw + gap));
    (void)gfx_text(c, (int16_t)(2 - off), 2, &FONT_MEDIUM, title, W);
    (void)gfx_text(c, (int16_t)(2 - off + tw + gap), 2, &FONT_MEDIUM, title, W);
  }

  draw_frog(u, c, 32, BLUE + 4, 2, now);   /* the dancing frog bobs ~4 rows above its box */

  if (!s->bowing)   /* little notes floating up beside the frog, in the blue part */
  {
    static const int8_t base_x[4] = { 14, 106, 24, 98 };
    for (uint8_t i = 0; i < 4U; i++)
    {
      uint32_t t = (now - s->screen_ms + i * 650U) % 2600U;
      int16_t y = (int16_t)(38 - (int16_t)(t * 20U / 2600U));
      int16_t wob = (int16_t)(((t / 200U) & 2U) ? 1 : -1);
      if (t < 2300U) { gfx_bitmap(c, (int16_t)(base_x[i] + wob), y, &k_note, W, (i & 1U) != 0U); }
    }
  }

  if (el > total) { el = total; }
  fmt_mmss(a, el);
  fmt_mmss(b, total);
  (void)gfx_text(c, 0, 49, &FONT_SMALL, a, W);
  (void)gfx_text(c, (int16_t)(128 - gfx_text_width(&FONT_SMALL, b)), 49, &FONT_SMALL, b, W);
  gfx_round_rect(c, 26, 50, 76, 5, 2, W);
  if (total > 0U) { gfx_fill_rect(c, 27, 51, (int16_t)((el * 74U) / total), 3, W); }
  draw_hints(c, NULL, "stop");
}

static void draw_brightness(const UiState *s, const UiEnv *env, Canvas *c)
{
  static const char *const names[3] = { "Low", "Medium", "High" };
  if (env->brightness_locked)
  {
    icon_lock(c, 64, 30, W);
    (void)gfx_text_center(c, 64, 41, &FONT_SMALL, "Low battery:", W);
    (void)gfx_text_center(c, 64, 49, &FONT_SMALL, "brightness locked", W);
    draw_hints(c, "back", "back");
    return;
  }
  for (uint8_t i = 0; i < 3U; i++)
  {
    int16_t x = (int16_t)(3 + i * 42), cx = (int16_t)(x + 19);
    bool on = (i == s->bright_sel);
    if (on) { gfx_fill_round_rect(c, x, 19, 38, 24, 4, W); }
    else    { gfx_round_rect(c, x, 19, 38, 24, 4, W); }
    icon_sun(c, cx, 31, (uint8_t)(1U + i), on ? K : W);
    (void)gfx_text_center(c, cx, 46, &FONT_SMALL, names[i], W);
  }
  draw_hints(c, "next", "save");
}

static void draw_sound(const UiState *s, Canvas *c, uint32_t now)
{
  static const char *const vol_names[VOL_COUNT] = { "Low", "Medium", "High" };
  const int16_t top = 20, pitch = 17;
  int16_t first = (s->list_sel == 0U) ? 0 : (int16_t)(s->list_sel - 1U);
  int16_t first_prev = (s->list_prev == 0U) ? 0 : (int16_t)(s->list_prev - 1U);
  int16_t y_new = (int16_t)(top + ((int16_t)s->list_sel - first) * pitch);
  int16_t y_old = (int16_t)(top + ((int16_t)s->list_prev - first) * pitch);
  uint16_t e = gfx_ease(now - s->anim_ms, CFG_UI_SLIDE_MS);
  if ((first_prev != first) || (y_old < top) || (y_old > top + pitch)) { y_old = y_new; }
  gfx_fill_round_rect(c, 2, (int16_t)(y_old + (((y_new - y_old) * (int16_t)e) >> 8)), 124, 15, 4, W);
  for (uint8_t i = 0; i < LIST_ROWS; i++)
  {
    uint8_t row = (uint8_t)(first + i);
    int16_t y = (int16_t)(top + i * pitch);
    const char *val = NULL;
    if (row >= SOUND_ROWS) { break; }
    if (row == 0U)
    {
      icon_speaker(c, 12, (int16_t)(y + 7), (uint8_t)(s->snd_volume), GFX_INVERT);
      (void)gfx_text(c, 24, (int16_t)(y + 1), &FONT_MEDIUM, "Volume", GFX_INVERT);
      val = vol_names[s->snd_volume % VOL_COUNT];
    }
    else if (row == 1U)
    {
      gfx_bitmap(c, 7, (int16_t)(y + 4), &k_note, GFX_INVERT, false);
      (void)gfx_text(c, 24, (int16_t)(y + 1), &FONT_MEDIUM, "Clicks", GFX_INVERT);
      val = s->snd_click ? "On" : "Off";
    }
    else
    {
      gfx_bitmap(c, 7, (int16_t)(y + 4), &k_back, GFX_INVERT, false);
      (void)gfx_text(c, 24, (int16_t)(y + 1), &FONT_MEDIUM, "Back", GFX_INVERT);
    }
    if (val != NULL) { (void)gfx_text(c, (int16_t)(122 - gfx_text_width(&FONT_MEDIUM, val)), (int16_t)(y + 1), &FONT_MEDIUM, val, GFX_INVERT); }
  }
  if (first > 0) { gfx_pixel(c, 126, top - 2, W); }
  if (first + (int16_t)LIST_ROWS < (int16_t)SOUND_ROWS) { gfx_pixel(c, 126, (int16_t)(top + LIST_ROWS * pitch), W); }
  draw_hints(c, "next", (s->list_sel == SOUND_ROWS - 1U) ? "back" : "change");
}

static void draw_low_notice(const Ui *u, Canvas *c, uint32_t now)
{
  (void)gfx_text_center(c, 64, 2, &FONT_MEDIUM, "Low battery", W);
  draw_frog(u, c, 14, BLUE, 2, now);
  icon_battery(c, 88, 26, 20, 11, ((now / 400U) & 1U) ? 2 : 0, true, W);
  (void)gfx_text_center(c, 64, 52, &FONT_SMALL, "please charge", W);
}

static void draw_empty_icon(Canvas *c)
{
  icon_plug(c, 24, 30, W);
  icon_battery(c, 54, 26, 44, 22, 0, true, W);
  gfx_round_rect(c, 55, 27, 42, 20, 2, W);   /* bold outline */
  gfx_fill_rect(c, 57, 29, 3, 16, W);        /* a sliver left */
}

static void draw_please_charge(const Ui *u, Canvas *c, uint32_t now)
{
  (void)gfx_text_center(c, 64, 2, &FONT_MEDIUM, "Please charge me", W);
  draw_frog(u, c, 32, BLUE, 2, now);
  icon_battery(c, 55, 50, 16, 8, 0, true, W);
}

static void draw_charging(const Ui *u, const UiState *s, const UiEnv *env, Canvas *c, uint32_t now)
{
  /* burn-in shift: sideways freely, vertically only inside each colour band */
  static const int8_t shift[8][2] = { { 0, 0 }, { 3, 1 }, { 5, 0 }, { 2, 1 }, { -1, 0 }, { -3, 1 }, { -5, 0 }, { -2, 1 } };
  uint8_t k = (uint8_t)((now / CFG_UI_BURNIN_MS) % 8U);
  int16_t ox = shift[k][0], oy = shift[k][1];
  bool full = (env->battery_state == BATT_FULL);
  uint32_t pct = (env->battery_percent > 100U) ? 100U : env->battery_percent;
  const int16_t bx = (int16_t)(10 + ox), by = (int16_t)(46 + oy), bw = 46, bh = 17;
  int16_t inner = bw - 4, fill;
  char num[4];

  if (full) { pct = 100U; }
  {
    uint32_t shown = pct;
    if (!full) { shown = pct + ((100U - pct) * ((now - s->screen_ms) % 2400U)) / 2400U; }   /* slow sweep */
    fill = (int16_t)((shown * (uint32_t)inner) / 100U);
  }
  /* yellow band: what is happening */
  if (full)
  {
    int16_t w = gfx_text_width(&FONT_MEDIUM, "Full");
    (void)gfx_text(c, (int16_t)(54 - w / 2 + ox), (int16_t)(2 + oy), &FONT_MEDIUM, "Full", W);
    icon_check(c, (int16_t)(58 + w / 2 + ox), (int16_t)(4 + oy), W);
  }
  else { (void)gfx_text_center(c, (int16_t)(64 + ox), (int16_t)(2 + oy), &FONT_MEDIUM, "Charging", W); }

  /* blue: the frog asleep on the battery, the percent in big digits */
  icon_battery(c, bx, by, bw, bh, fill, true, W);
  if (full) { icon_check(c, (int16_t)(bx + bw / 2 - 4), (int16_t)(by + bh / 2 - 4), GFX_INVERT); }
  else      { gfx_bitmap(c, (int16_t)(bx + bw / 2 - 2), (int16_t)(by + bh / 2 - 3), &k_bolt, GFX_INVERT, false); }
  draw_frog(u, c, (int16_t)(bx - 9), (int16_t)(BLUE + 3 + oy), 2, now);   /* its "z" rises ~3 rows */

  (void)fmt_u(num, pct);
  {
    int16_t x = (int16_t)(66 + ox + (pct < 100U ? 6 : 0));
    int16_t w = gfx_text(c, x, (int16_t)(27 + oy), &FONT_DIGITS, num, W);
    (void)gfx_text(c, (int16_t)(x + w + 1), (int16_t)(38 + oy), &FONT_MEDIUM, "%", W);
  }
}

static void draw_clock_error(const Ui *u, Canvas *c, uint32_t now)
{
  (void)gfx_text(c, 0, 4, &FONT_SMALL, "My clock is broken.", W);
  draw_frog(u, c, 0, BLUE, 2, now);
  icon_cracked_clock(c, 94, 31, 11, W);
  (void)gfx_text_center(c, 64, 47, &FONT_SMALL, "Please take me to Nika.", W);
  draw_hints(c, "menu", "frog");
}

static void draw_clock_fix(const UiState *s, const UiEnv *env, Canvas *c)
{
  char d[12], t[10], *p;
  const DateTime *n = &env->now;
  if (dt_is_valid(n))
  {
    p = fmt_u(d, n->year); *p++ = '-'; p = fmt_2(p, n->month); *p++ = '-'; (void)fmt_2(p, n->day);
    p = fmt_2(t, n->hour); *p++ = ':'; p = fmt_2(p, n->minute); *p++ = ':'; (void)fmt_2(p, n->second);
  }
  else
  {
    memcpy(d, "----------", 11);
    memcpy(t, "--:--:--", 9);
  }
  (void)gfx_text(c, 0, 2, &FONT_MEDIUM, d, W);
  if (s->fix_total != 0)
  {
    char m[12];
    int16_t v = s->fix_total;
    m[0] = (v > 0) ? '+' : '-';
    p = fmt_u(&m[1], (uint32_t)((v > 0) ? v : -v));
    memcpy(p, " min", 5);
    (void)gfx_text(c, (int16_t)(128 - gfx_text_width(&FONT_SMALL, m)), 5, &FONT_SMALL, m, W);
  }
  (void)gfx_text_center(c, 64, 20, &FONT_DIGITS, t, W);
  (void)gfx_text_center(c, 64, 47, &FONT_SMALL, "hold both to finish", W);
  draw_hints(c, "+1 min", "-1 min");
}

static void draw_screen(const Ui *u, const UiEnv *env, Canvas *c, uint8_t scr, uint32_t now)
{
  const UiState *s = cst(u);
  switch (scr)
  {
    case UI_SCR_HOME:
    case UI_SCR_GOODNIGHT:
      draw_frog(u, c, 0, SB_H, 1, now);
      draw_status(c, env, NULL, now);
      break;
    case UI_SCR_MENU:          draw_status(c, env, menu_name(s->menu_items[s->menu_sel]), now); draw_menu(s, env, c, now); break;
    case UI_SCR_MUSIC:         draw_status(c, env, "Music", now); draw_music(s, c, now); break;
    case UI_SCR_PLAYING:       draw_playing(u, s, c, now); break;
    case UI_SCR_BRIGHTNESS:    draw_status(c, env, "Brightness", now); draw_brightness(s, env, c); break;
    case UI_SCR_SOUND:         draw_status(c, env, "Sound", now); draw_sound(s, c, now); break;
    case UI_SCR_LOW_NOTICE:    draw_low_notice(u, c, now); break;
    case UI_SCR_EMPTY_ICON:    draw_empty_icon(c); break;
    case UI_SCR_PLEASE_CHARGE: draw_please_charge(u, c, now); break;
    case UI_SCR_CHARGING:      draw_charging(u, s, env, c, now); break;
    case UI_SCR_CLOCK_ERROR:   draw_status(c, env, NULL, now); draw_clock_error(u, c, now); break;
    case UI_SCR_CLOCK_FIX:     draw_clock_fix(s, env, c); break;
    case UI_SCR_SHOW:          show_draw(u->show, c, now); break;
    default:                   break;
  }
}

void ui_draw(const Ui *u, const UiEnv *env, Canvas *c, uint32_t now_ms)
{
  const UiState *s = cst(u);
  uint32_t t = now_ms - s->screen_ms;
  const uint32_t half = CFG_UI_TRANSITION_MS / 2U;
  bool fading = (s->from != NO_SCREEN) && (t < CFG_UI_TRANSITION_MS) &&
                !(is_home_layout(s->from) && is_home_layout(s->screen)) && (s->from != s->screen);

  if (fading)
  {
    const int16_t y0 = 0;
    if (t < half)
    {
      draw_screen(u, env, c, s->from, now_ms);
      gfx_fade(c, y0, (int16_t)(GFX_H - y0), (uint8_t)(16U - (16U * t) / half));
    }
    else
    {
      draw_screen(u, env, c, s->screen, now_ms);
      gfx_fade(c, y0, (int16_t)(GFX_H - y0), (uint8_t)((16U * (t - half)) / half));
    }
  }
  else
  {
    draw_screen(u, env, c, s->screen, now_ms);
  }

  if ((uint32_t)(now_ms - s->start_ms) < CFG_UI_WAKE_FADE_MS)
  {
    gfx_fade(c, 0, GFX_H, (uint8_t)((16U * gfx_ease(now_ms - s->start_ms, CFG_UI_WAKE_FADE_MS)) >> 8));
  }
  if (s->sleep_fade)
  {
    uint16_t e = gfx_ease(now_ms - s->phase_ms, CFG_UI_SLEEP_FADE_MS);
    gfx_fade(c, 0, GFX_H, (uint8_t)(16U - ((16U * e) >> 8)));
  }
}
