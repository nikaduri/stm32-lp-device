/**
 * @file    test_ui.c
 * @brief   Ui navigation for every screen and button, the timed screens,
 *          power actions, outputs to the app, and PBM frame dumps of every
 *          screen in build/test/ui_*.pbm.
 *
 * Written to hold for the stub and the real Frog, Show and MusicPlayer.
 */
#include "test.h"
#include "ui.h"
#include "power_policy.h"

/* ------------------------------------------------------------ rig */

static void tone(void *ctx, uint16_t f) { (void)ctx; (void)f; }
static void silence(void *ctx)          { (void)ctx; }
static const TonePort k_tone = { NULL, tone, silence, NULL };

typedef struct
{
  Ui          ui;
  Frog        frog;
  MusicPlayer mp;
  Show        show;
  UiEnv       env;
  UiOutput    out;
  uint32_t    now;
  /* accumulated over steps */
  bool        slept;
  bool        saved;
  Brightness  saved_brightness;
  int         set_brightness_count;
  Brightness  last_set_brightness;
  int         clock_adjust;
  bool        xmas_set;
  int         contrast;       /* last contrast sent, -1 = none */
  int         min_contrast;
  int         sound_sets;
  Volume      volume;
  bool        click_sound;
} Rig;

static Rig s_r;
static uint8_t s_fb[GFX_BUF_SIZE];

static void env_normal(UiEnv *e)
{
  memset(e, 0, sizeof(*e));
  e->battery_percent = 78U;
  e->battery_state   = BATT_NORMAL;
  e->today           = EVENT_NONE;
  e->clock_trusted   = true;
  e->now             = (DateTime){ 2026, 12, 12, 14, 37, 5 };
  e->brightness      = BRIGHT_MEDIUM;
  e->last_xmas_song  = 0U;
  e->volume          = VOL_MEDIUM;
  e->click_sound     = true;
}

static Rig *rig_start(UiStart start, const UiEnv *env)
{
  Rig *r = &s_r;
  memset(r, 0, sizeof(*r));
  r->env = *env;
  r->now = 1000U;
  r->contrast = -1;
  r->min_contrast = 999;
  mp_init(&r->mp, &k_tone);
  frog_init(&r->frog, 1234U);
  ui_init(&r->ui, &r->frog, &r->mp, &r->show, start, &r->env, 99U, r->now);
  return r;
}

static void frame(Rig *r)
{
  mp_update(&r->mp, r->now);
  ui_update(&r->ui, &r->env, &r->out, r->now);
  if (r->out.sleep_now)      { r->slept = true; }
  if (r->out.save_settings)  { r->saved = true; r->saved_brightness = r->out.brightness; }
  if (r->out.set_brightness) { r->set_brightness_count++; r->last_set_brightness = r->out.brightness; }
  if (r->out.xmas_song_set)  { r->xmas_set = true; }
  if (r->out.set_contrast)
  {
    r->contrast = r->out.contrast;
    if (r->out.contrast < r->min_contrast) { r->min_contrast = r->out.contrast; }
  }
  r->clock_adjust += r->out.clock_adjust_min;
  if (r->out.sound_set)
  {
    r->sound_sets++;
    r->volume = r->out.volume;
    r->click_sound = r->out.click_sound;
    r->env.volume = r->out.volume;               /* the app stores it, next frame's env has it */
    r->env.click_sound = r->out.click_sound;
  }
}

/* Runs frames for `ms`, stopping early once the Ui asks to sleep. */
static void step(Rig *r, uint32_t ms)
{
  uint32_t end = r->now + ms;
  while ((int32_t)(end - r->now) > 0 && !r->slept)
  {
    r->now += CFG_FRAME_MS;
    frame(r);
  }
}

static void press(Rig *r, ButtonEvent ev)
{
  ui_button(&r->ui, ev, &r->env, r->now);
  step(r, CFG_FRAME_MS);
}

static int render(Rig *r, const char *name)
{
  Canvas c;
  char path[96];
  int n = 0;
  gfx_init(&c, s_fb);
  gfx_clear(&c);
  ui_draw(&r->ui, &r->env, &c, r->now);
  if (name != NULL)
  {
    snprintf(path, sizeof(path), "build/test/ui_%s.pbm", name);
    test_dump_pbm(path, s_fb);
  }
  for (int i = 0; i < GFX_BUF_SIZE; i++) { for (int b = 0; b < 8; b++) { n += (s_fb[i] >> b) & 1; } }
  return n;
}

static int lit(int x0, int y0, int w, int h)
{
  int n = 0;
  for (int y = y0; y < y0 + h; y++)
  {
    for (int x = x0; x < x0 + w; x++) { n += (s_fb[x + (y / 8) * 128] >> (y & 7)) & 1; }
  }
  return n;
}

/* Columns where something crosses the yellow/blue split (rows 15 and 16 both lit). */
static int straddles(void)
{
  int n = 0;
  for (int x = 0; x < 128; x++) { n += (lit(x, CFG_YELLOW_ROWS - 1, 1, 1) && lit(x, CFG_YELLOW_ROWS, 1, 1)) ? 1 : 0; }
  return n;
}

static Rig *home(void)
{
  UiEnv e;
  env_normal(&e);
  Rig *r = rig_start(UI_START_HOME, &e);
  step(r, 1000U);
  return r;
}

/* ------------------------------------------------------------ home */

TEST(ui_home_start_wakes_the_frog)
{
  UiEnv e;
  env_normal(&e);
  Rig *r = rig_start(UI_START_HOME, &e);
  CHECK_EQ_INT(UI_SCR_HOME, ui_screen(&r->ui));
  CHECK_EQ_INT(FROG_ACT_WAKE, r->frog.action);
  CHECK_EQ_INT(0, r->frog.outfit & FROG_HAT);
  step(r, 2000U);
  CHECK_EQ_INT(UI_SCR_HOME, ui_screen(&r->ui));
  CHECK(!r->slept);
  CHECK(!r->out.busy);
}

TEST(ui_wake_fades_the_panel_in)
{
  UiEnv e;
  env_normal(&e);
  Rig *r = rig_start(UI_START_HOME, &e);
  step(r, CFG_FRAME_MS);
  CHECK(r->contrast >= 0);
  CHECK(r->contrast < gfx_contrast_for(BRIGHT_MEDIUM));
  step(r, 1000U);
  CHECK_EQ_INT(gfx_contrast_for(BRIGHT_MEDIUM), r->contrast);
}

TEST(ui_home_btn2_boops_and_btn1_opens_menu)
{
  Rig *r = home();
  ui_button(&r->ui, BTN_OK, &r->env, r->now);
  CHECK_EQ_INT(FROG_ACT_BOOP, r->frog.action);
  step(r, 100U);
  CHECK_EQ_INT(UI_SCR_HOME, ui_screen(&r->ui));
  press(r, BTN_BACK);
  CHECK_EQ_INT(UI_SCR_HOME, ui_screen(&r->ui));    /* long press does nothing on home */
  press(r, BTN_NEXT);
  CHECK_EQ_INT(UI_SCR_MENU, ui_screen(&r->ui));
  CHECK_EQ_INT(UI_MENU_MUSIC, ui_menu_selected(&r->ui));
}

TEST(ui_home_wears_the_hat_on_event_days)
{
  UiEnv e;
  env_normal(&e);
  e.today = EVENT_BIRTHDAY;
  e.show_number = 22U;
  Rig *r = rig_start(UI_START_HOME, &e);
  step(r, 500U);
  CHECK(r->frog.outfit & FROG_HAT);
}

/* ------------------------------------------------------------ menu */

TEST(ui_menu_cycles_and_wraps)
{
  Rig *r = home();
  press(r, BTN_NEXT);
  CHECK_EQ_INT(UI_MENU_MUSIC, ui_menu_selected(&r->ui));
  press(r, BTN_NEXT);
  CHECK_EQ_INT(UI_MENU_BRIGHTNESS, ui_menu_selected(&r->ui));
  press(r, BTN_NEXT);
  CHECK_EQ_INT(UI_MENU_SOUND, ui_menu_selected(&r->ui));
  press(r, BTN_NEXT);
  CHECK_EQ_INT(UI_MENU_HOME, ui_menu_selected(&r->ui));
  press(r, BTN_NEXT);
  CHECK_EQ_INT(UI_MENU_MUSIC, ui_menu_selected(&r->ui));
  CHECK_EQ_INT(UI_SCR_MENU, ui_screen(&r->ui));
}

TEST(ui_menu_home_card_and_back_return_home)
{
  Rig *r = home();
  press(r, BTN_NEXT);
  press(r, BTN_NEXT);
  press(r, BTN_NEXT);
  press(r, BTN_NEXT);
  CHECK_EQ_INT(UI_MENU_HOME, ui_menu_selected(&r->ui));
  press(r, BTN_OK);
  CHECK_EQ_INT(UI_SCR_HOME, ui_screen(&r->ui));
  press(r, BTN_NEXT);
  CHECK_EQ_INT(UI_SCR_MENU, ui_screen(&r->ui));
  CHECK_EQ_INT(UI_MENU_MUSIC, ui_menu_selected(&r->ui));   /* opens on the first card again */
  press(r, BTN_BACK);
  CHECK_EQ_INT(UI_SCR_HOME, ui_screen(&r->ui));
}

TEST(ui_menu_party_card_only_on_event_days_and_replays_the_show)
{
  UiEnv e;
  env_normal(&e);
  e.today = EVENT_NEW_YEAR;
  e.show_number = 2027U;
  e.last_xmas_song = 3U;
  Rig *r = rig_start(UI_START_HOME, &e);
  step(r, 1000U);
  press(r, BTN_NEXT);
  CHECK_EQ_INT(UI_MENU_PARTY, ui_menu_selected(&r->ui));
  press(r, BTN_NEXT);
  press(r, BTN_NEXT);
  press(r, BTN_NEXT);
  press(r, BTN_NEXT);
  press(r, BTN_NEXT);
  CHECK_EQ_INT(UI_MENU_PARTY, ui_menu_selected(&r->ui));  /* five cards, wraps to Party */
  ui_button(&r->ui, BTN_OK, &r->env, r->now);
  CHECK_EQ_INT(UI_SCR_SHOW, ui_screen(&r->ui));
  CHECK_EQ_INT(EVENT_NEW_YEAR, r->show.kind);
  CHECK_EQ_INT(2027, r->show.number);
  step(r, CFG_FRAME_MS);
  CHECK(r->xmas_set);
}

TEST(ui_menu_has_no_party_card_on_normal_days)
{
  Rig *r = home();
  press(r, BTN_NEXT);
  for (int i = 0; i < 6; i++)
  {
    CHECK(ui_menu_selected(&r->ui) != UI_MENU_PARTY);
    press(r, BTN_NEXT);
  }
}

/* ------------------------------------------------------------ music */

static Rig *music_list(void)
{
  Rig *r = home();
  press(r, BTN_NEXT);
  press(r, BTN_OK);
  return r;
}

TEST(ui_music_list_moves_wraps_and_back_row_returns)
{
  Rig *r = music_list();
  uint8_t rows = (uint8_t)(song_menu_count() + 1U);
  CHECK_EQ_INT(UI_SCR_MUSIC, ui_screen(&r->ui));
  CHECK_EQ_INT(0, ui_list_selected(&r->ui));
  for (uint8_t i = 1; i < rows; i++) { press(r, BTN_NEXT); CHECK_EQ_INT(i, ui_list_selected(&r->ui)); }
  press(r, BTN_NEXT);
  CHECK_EQ_INT(0, ui_list_selected(&r->ui));
  for (uint8_t i = 1; i < rows; i++) { press(r, BTN_NEXT); }
  press(r, BTN_OK);                                  /* the Back row */
  CHECK_EQ_INT(UI_SCR_MENU, ui_screen(&r->ui));
  CHECK_EQ_INT(UI_MENU_MUSIC, ui_menu_selected(&r->ui));
  press(r, BTN_OK);
  press(r, BTN_BACK);                                /* long press goes up too */
  CHECK_EQ_INT(UI_SCR_MENU, ui_screen(&r->ui));
}

TEST(ui_now_playing_plays_ignores_btn1_and_btn2_stops)
{
  Rig *r = music_list();
  ui_button(&r->ui, BTN_OK, &r->env, r->now);
  CHECK_EQ_INT(UI_SCR_PLAYING, ui_screen(&r->ui));
  CHECK_EQ_INT(song_menu_at(0), r->mp.song);
  CHECK(r->frog.outfit & FROG_HEADPHONES);
  frame(r);
  CHECK(r->out.busy);
  if (mp_is_playing(&r->mp))
  {
    press(r, BTN_NEXT);
    press(r, BTN_BACK);
    CHECK_EQ_INT(UI_SCR_PLAYING, ui_screen(&r->ui));
    press(r, BTN_OK);
    CHECK_EQ_INT(UI_SCR_MUSIC, ui_screen(&r->ui));
    CHECK(!mp_is_playing(&r->mp));
    CHECK_EQ_INT(0, r->frog.outfit & FROG_HEADPHONES);
  }
}

TEST(ui_song_end_bows_and_returns_to_the_list)
{
  Rig *r = music_list();
  press(r, BTN_OK);
  step(r, song_length_ms(song_menu_at(0)) + 6000U);
  CHECK_EQ_INT(UI_SCR_MUSIC, ui_screen(&r->ui));
  CHECK(!r->out.busy);
  CHECK_EQ_INT(0, r->frog.outfit & FROG_HEADPHONES);
}

/* ------------------------------------------------------------ brightness */

/* ------------------------------------------------------------ sound */

static Rig *sound_screen(void)
{
  Rig *r = home();
  press(r, BTN_NEXT);                                  /* Music */
  press(r, BTN_NEXT);                                  /* Brightness */
  press(r, BTN_NEXT);                                  /* Sound */
  press(r, BTN_OK);
  return r;
}

TEST(ui_sound_card_opens_the_sound_screen)
{
  Rig *r = home();
  press(r, BTN_NEXT);
  press(r, BTN_NEXT);
  press(r, BTN_NEXT);
  CHECK_EQ_INT(UI_MENU_SOUND, ui_menu_selected(&r->ui));
  press(r, BTN_OK);
  CHECK_EQ_INT(UI_SCR_SOUND, ui_screen(&r->ui));
  CHECK_EQ_INT(0, ui_list_selected(&r->ui));         /* Volume row first */
}

TEST(ui_sound_volume_cycles_saves_and_plays_a_sample)
{
  Rig *r = sound_screen();
  REQUIRE(ui_screen(&r->ui) == UI_SCR_SOUND);
  press(r, BTN_OK);
  CHECK_EQ_INT(1, r->sound_sets);
  CHECK_EQ_INT(VOL_HIGH, r->volume);
  CHECK(r->click_sound);                               /* the other setting is kept */
  CHECK(mp_is_playing(&r->mp));                        /* a giggle to hear the new level */
  press(r, BTN_OK);
  CHECK_EQ_INT(VOL_LOW, r->volume);
  press(r, BTN_OK);
  CHECK_EQ_INT(VOL_MEDIUM, r->volume);
  CHECK_EQ_INT(3, r->sound_sets);
  CHECK_EQ_INT(UI_SCR_SOUND, ui_screen(&r->ui));
}

TEST(ui_sound_clicks_toggle_and_back)
{
  Rig *r = sound_screen();
  press(r, BTN_NEXT);
  CHECK_EQ_INT(1, ui_list_selected(&r->ui));
  press(r, BTN_OK);
  CHECK_EQ_INT(1, r->sound_sets);
  CHECK(!r->click_sound);
  CHECK_EQ_INT(VOL_MEDIUM, r->volume);
  CHECK(!mp_is_playing(&r->mp));                       /* muting is silent */
  press(r, BTN_OK);
  CHECK(r->click_sound);
  press(r, BTN_NEXT);                                  /* Back row */
  CHECK_EQ_INT(2, ui_list_selected(&r->ui));
  press(r, BTN_OK);
  CHECK_EQ_INT(UI_SCR_MENU, ui_screen(&r->ui));
  CHECK_EQ_INT(UI_MENU_SOUND, ui_menu_selected(&r->ui));
  r = sound_screen();
  press(r, BTN_BACK);                                  /* long BTN1 also leaves */
  CHECK_EQ_INT(UI_SCR_MENU, ui_screen(&r->ui));
  CHECK_EQ_INT(0, r->sound_sets);
  press(r, BTN_OK);
  press(r, BTN_NEXT); press(r, BTN_NEXT); press(r, BTN_NEXT);
  CHECK_EQ_INT(0, ui_list_selected(&r->ui));           /* wraps */
}

static Rig *brightness(UiEnv *e)
{
  Rig *r = rig_start(UI_START_HOME, e);
  step(r, 1000U);
  press(r, BTN_NEXT);
  press(r, BTN_NEXT);
  press(r, BTN_OK);
  return r;
}

TEST(ui_brightness_previews_live_and_saves_on_ok)
{
  UiEnv e;
  env_normal(&e);
  Rig *r = brightness(&e);
  CHECK_EQ_INT(UI_SCR_BRIGHTNESS, ui_screen(&r->ui));
  CHECK_EQ_INT(BRIGHT_MEDIUM, ui_brightness_selected(&r->ui));
  press(r, BTN_NEXT);
  CHECK_EQ_INT(BRIGHT_HIGH, ui_brightness_selected(&r->ui));
  CHECK(r->set_brightness_count > 0);
  CHECK_EQ_INT(BRIGHT_HIGH, r->last_set_brightness);
  CHECK_EQ_INT(gfx_contrast_for(BRIGHT_HIGH), r->contrast);
  press(r, BTN_NEXT);
  CHECK_EQ_INT(BRIGHT_LOW, ui_brightness_selected(&r->ui));   /* wraps */
  CHECK(!r->saved);
  press(r, BTN_OK);
  CHECK(r->saved);
  CHECK_EQ_INT(BRIGHT_LOW, r->saved_brightness);
  CHECK_EQ_INT(UI_SCR_MENU, ui_screen(&r->ui));
}

TEST(ui_brightness_back_reverts_without_saving)
{
  UiEnv e;
  env_normal(&e);
  Rig *r = brightness(&e);
  press(r, BTN_NEXT);
  press(r, BTN_BACK);
  CHECK_EQ_INT(UI_SCR_MENU, ui_screen(&r->ui));
  CHECK(!r->saved);
  CHECK_EQ_INT(BRIGHT_MEDIUM, r->last_set_brightness);
  step(r, 300U);
  CHECK_EQ_INT(gfx_contrast_for(BRIGHT_MEDIUM), r->contrast);
}

TEST(ui_brightness_locked_below_20_percent)
{
  UiEnv e;
  env_normal(&e);
  e.battery_percent = 15U;
  e.battery_state = BATT_LOW;
  e.brightness_locked = true;
  e.brightness = BRIGHT_LOW;
  Rig *r = brightness(&e);
  CHECK_EQ_INT(UI_SCR_BRIGHTNESS, ui_screen(&r->ui));
  press(r, BTN_NEXT);
  CHECK_EQ_INT(UI_SCR_MENU, ui_screen(&r->ui));
  press(r, BTN_OK);
  press(r, BTN_OK);
  CHECK_EQ_INT(UI_SCR_MENU, ui_screen(&r->ui));
  CHECK(!r->saved);
  CHECK_EQ_INT(0, r->set_brightness_count);
}

/* ------------------------------------------------------------ battery screens */

TEST(ui_low_notice_shows_then_goes_home)
{
  UiEnv e;
  env_normal(&e);
  e.battery_percent = 12U;
  e.battery_state = BATT_LOW;
  Rig *r = rig_start(UI_START_LOW_NOTICE, &e);
  step(r, 1200U);
  CHECK_EQ_INT(UI_SCR_LOW_NOTICE, ui_screen(&r->ui));
  step(r, 600U);
  CHECK_EQ_INT(UI_SCR_HOME, ui_screen(&r->ui));
  r = rig_start(UI_START_LOW_NOTICE, &e);
  step(r, 200U);
  press(r, BTN_OK);                                   /* a press skips it */
  CHECK_EQ_INT(UI_SCR_HOME, ui_screen(&r->ui));
}

TEST(ui_empty_icon_for_one_second_then_sleep)
{
  UiEnv e;
  env_normal(&e);
  e.battery_percent = 0U;
  e.battery_state = BATT_EMPTY;
  Rig *r = rig_start(UI_START_EMPTY_ICON, &e);
  CHECK_EQ_INT(UI_SCR_EMPTY_ICON, ui_screen(&r->ui));
  press(r, BTN_NEXT);                                 /* buttons do nothing */
  step(r, 850U);
  CHECK(!r->slept);
  step(r, 400U);
  CHECK(r->slept);
}

TEST(ui_please_charge_then_sleep)
{
  UiEnv e;
  env_normal(&e);
  e.battery_percent = 0U;
  e.battery_state = BATT_EMPTY;
  Rig *r = rig_start(UI_START_PLEASE_CHARGE, &e);
  CHECK_EQ_INT(UI_SCR_PLEASE_CHARGE, ui_screen(&r->ui));
  CHECK_EQ_INT(FROG_ACT_TIRED, r->frog.action);
  step(r, 1900U);
  CHECK(!r->slept);
  step(r, 1500U);
  CHECK(r->slept);
  CHECK_EQ_INT(0, r->min_contrast);                   /* faded out first */
}

TEST(ui_empty_shutdown_action_from_any_screen)
{
  Rig *r = music_list();
  press(r, BTN_OK);
  r->env.battery_state = BATT_EMPTY;
  r->env.battery_percent = 0U;
  ui_power_action(&r->ui, PP_EMPTY_SHUTDOWN, r->now);
  CHECK_EQ_INT(UI_SCR_PLEASE_CHARGE, ui_screen(&r->ui));
  CHECK(!mp_is_playing(&r->mp));
  step(r, 4000U);
  CHECK(r->slept);
}

TEST(ui_charging_screen_is_dim_and_any_press_leaves)
{
  UiEnv e;
  env_normal(&e);
  e.battery_percent = 3U;
  e.battery_state = BATT_CHARGING;
  Rig *r = rig_start(UI_START_CHARGING, &e);
  step(r, 500U);
  CHECK_EQ_INT(UI_SCR_CHARGING, ui_screen(&r->ui));
  CHECK(r->out.dim);
  CHECK(r->contrast < gfx_contrast_for(BRIGHT_LOW));
  CHECK(!r->slept);
  press(r, BTN_NEXT);
  CHECK_EQ_INT(UI_SCR_HOME, ui_screen(&r->ui));
  step(r, 500U);
  CHECK(!r->out.dim);
  CHECK_EQ_INT(gfx_contrast_for(BRIGHT_MEDIUM), r->contrast);
}

TEST(ui_charge_screen_action_and_unplug)
{
  Rig *r = home();
  r->env.battery_state = BATT_CHARGING;
  ui_power_action(&r->ui, PP_CHARGE_SCREEN, r->now);
  step(r, 300U);
  CHECK_EQ_INT(UI_SCR_CHARGING, ui_screen(&r->ui));
  r->env.battery_state = BATT_FULL;
  r->env.battery_percent = 100U;
  step(r, 300U);
  CHECK_EQ_INT(UI_SCR_CHARGING, ui_screen(&r->ui));
  r->env.battery_state = BATT_NORMAL;                 /* unplugged */
  step(r, 300U);
  CHECK_EQ_INT(UI_SCR_HOME, ui_screen(&r->ui));
}

TEST(ui_says_when_it_cannot_take_a_power_action)
{
  Rig *r = home();
  r->env.battery_state = BATT_CHARGING;
  CHECK(ui_power_action(&r->ui, PP_CHARGE_SCREEN, r->now));
  step(r, 300U);
  /* the unplug frame: still on the charging screen, so the goodnight must be
   * offered again (pp_refused), not lost */
  r->env.battery_state = BATT_NORMAL;
  CHECK(!ui_power_action(&r->ui, PP_GOODNIGHT, r->now));
  step(r, 300U);
  CHECK_EQ_INT(UI_SCR_HOME, ui_screen(&r->ui));
  CHECK(ui_power_action(&r->ui, PP_GOODNIGHT, r->now));
  CHECK_EQ_INT(UI_SCR_GOODNIGHT, ui_screen(&r->ui));
  CHECK(ui_power_action(&r->ui, PP_GOODNIGHT, r->now));   /* already there */
}

/* ------------------------------------------------------------ clock */

TEST(ui_clock_error_screen_still_reaches_menu_and_frog)
{
  UiEnv e;
  env_normal(&e);
  e.clock_trusted = false;
  e.now = (DateTime){ 2000, 1, 1, 0, 0, 12 };
  Rig *r = rig_start(UI_START_CLOCK_ERROR, &e);
  step(r, 500U);
  CHECK_EQ_INT(UI_SCR_CLOCK_ERROR, ui_screen(&r->ui));
  CHECK_EQ_INT(FROG_ACT_SAD, r->frog.action);
  press(r, BTN_NEXT);
  CHECK_EQ_INT(UI_SCR_MENU, ui_screen(&r->ui));
  r = rig_start(UI_START_CLOCK_ERROR, &e);
  step(r, 500U);
  press(r, BTN_OK);
  CHECK_EQ_INT(UI_SCR_HOME, ui_screen(&r->ui));
}

TEST(ui_hidden_clock_fix_adjusts_minutes_and_leaves)
{
  Rig *r = home();
  press(r, BTN_SECRET);
  CHECK_EQ_INT(UI_SCR_CLOCK_FIX, ui_screen(&r->ui));
  CHECK(r->out.busy);
  press(r, BTN_NEXT);
  press(r, BTN_NEXT);
  CHECK_EQ_INT(2, r->clock_adjust);
  press(r, BTN_OK);
  CHECK_EQ_INT(1, r->clock_adjust);
  press(r, BTN_BACK);                                  /* BTN1 held is still +1 */
  CHECK_EQ_INT(2, r->clock_adjust);
  press(r, BTN_SECRET);
  CHECK_EQ_INT(UI_SCR_HOME, ui_screen(&r->ui));
  CHECK(!r->out.busy);
}

TEST(ui_clock_fix_from_the_menu_and_back_to_clock_error)
{
  UiEnv e;
  env_normal(&e);
  e.clock_trusted = false;
  Rig *r = rig_start(UI_START_CLOCK_ERROR, &e);
  step(r, 300U);
  press(r, BTN_SECRET);
  CHECK_EQ_INT(UI_SCR_CLOCK_FIX, ui_screen(&r->ui));
  press(r, BTN_SECRET);
  CHECK_EQ_INT(UI_SCR_CLOCK_ERROR, ui_screen(&r->ui));
  r = home();
  press(r, BTN_NEXT);
  press(r, BTN_SECRET);
  CHECK_EQ_INT(UI_SCR_CLOCK_FIX, ui_screen(&r->ui));
}

/* ------------------------------------------------------------ goodnight */

TEST(ui_goodnight_yawns_fades_and_sleeps)
{
  Rig *r = home();
  r->min_contrast = 999;
  ui_power_action(&r->ui, PP_GOODNIGHT, r->now);
  CHECK_EQ_INT(UI_SCR_GOODNIGHT, ui_screen(&r->ui));
  CHECK_EQ_INT(FROG_ACT_GOODNIGHT, r->frog.action);
  step(r, 1900U);
  CHECK(!r->slept);
  step(r, 2500U);
  CHECK(r->slept);
  CHECK_EQ_INT(0, r->min_contrast);
}

TEST(ui_goodnight_press_cancels_with_a_startled_frog)
{
  Rig *r = home();
  press(r, BTN_NEXT);
  ui_power_action(&r->ui, PP_GOODNIGHT, r->now);
  step(r, 1000U);
  ui_button(&r->ui, BTN_NEXT, &r->env, r->now);
  CHECK_EQ_INT(UI_SCR_HOME, ui_screen(&r->ui));
  CHECK_EQ_INT(FROG_ACT_STARTLED, r->frog.action);
  step(r, 3000U);
  CHECK(!r->slept);
  step(r, 300U);
  CHECK_EQ_INT(gfx_contrast_for(BRIGHT_MEDIUM), r->contrast);
}

TEST(ui_goodnight_from_the_clock_error_screen)
{
  UiEnv e;
  env_normal(&e);
  e.clock_trusted = false;
  Rig *r = rig_start(UI_START_CLOCK_ERROR, &e);
  ui_power_action(&r->ui, PP_GOODNIGHT, r->now);
  step(r, 5000U);
  CHECK(r->slept);
}

/* ------------------------------------------------------------ shows */

TEST(ui_show_start_plays_the_days_show_then_home)
{
  UiEnv e;
  env_normal(&e);
  e.today = EVENT_BIRTHDAY;
  e.show_number = 22U;
  Rig *r = rig_start(UI_START_SHOW, &e);
  CHECK_EQ_INT(UI_SCR_SHOW, ui_screen(&r->ui));
  CHECK_EQ_INT(EVENT_BIRTHDAY, r->show.kind);
  CHECK_EQ_INT(22, r->show.number);
  frame(r);
  if (show_running(&r->show))
  {
    CHECK(r->out.busy);
    press(r, BTN_NEXT);                                /* a tap can't end it */
    press(r, BTN_OK);
    CHECK_EQ_INT(UI_SCR_SHOW, ui_screen(&r->ui));
    press(r, BTN_BACK);                                /* long BTN1 skips */
  }
  step(r, 500U);
  CHECK_EQ_INT(UI_SCR_HOME, ui_screen(&r->ui));
  CHECK(r->frog.outfit & FROG_HAT);
  CHECK(!r->xmas_set);                                 /* birthday: no Christmas song */
}

TEST(ui_show_start_without_an_event_falls_back_home)
{
  UiEnv e;
  env_normal(&e);
  Rig *r = rig_start(UI_START_SHOW, &e);
  step(r, 100U);
  CHECK_EQ_INT(UI_SCR_HOME, ui_screen(&r->ui));
}

/* ------------------------------------------------------------ frames */

TEST(ui_frames_status_bar_battery_top_right)
{
  Rig *r = home();
  render(r, "home");
  CHECK(lit(100, 0, 28, CFG_STATUSBAR_H) > 15);        /* battery box and % */
  CHECK_EQ_INT(0, lit(0, 0, 90, CFG_STATUSBAR_H));     /* nothing else up there */
  r->env.battery_state = BATT_CHARGING;
  render(r, "home_charging");
  r->env.battery_state = BATT_LOW;
  r->env.battery_percent = 9U;
  int a = render(r, "home_low");
  r->now += 500U;
  int b = render(r, NULL);
  CHECK(a != b);                                       /* the outline blinks */
}

TEST(ui_frames_hints_follow_btn1_side)
{
  Rig *r = home();
  press(r, BTN_NEXT);
  step(r, 400U);
  render(r, "menu_music");
  /* hint row: both corners carry a label */
  CHECK(lit(0, 57, 40, 7) > 5);
  CHECK(lit(88, 57, 40, 7) > 5);
  press(r, BTN_NEXT);
  step(r, 60U);
  render(r, "menu_sliding");
  step(r, 400U);
  render(r, "menu_brightness");
  press(r, BTN_NEXT);
  step(r, 400U);
  render(r, "menu_sound");
  press(r, BTN_NEXT);
  step(r, 400U);
  render(r, "menu_home");
}

TEST(ui_frames_every_screen)
{
  UiEnv e;
  Rig *r;

  /* menu with the party card */
  env_normal(&e);
  e.today = EVENT_BIRTHDAY;
  e.show_number = 22U;
  r = rig_start(UI_START_HOME, &e);
  step(r, 1000U);
  press(r, BTN_NEXT);
  step(r, 400U);
  CHECK(render(r, "menu_party") > 100);
  r->env.today = EVENT_NEW_YEAR;
  render(r, "menu_party_newyear");

  /* music list and now playing */
  r = music_list();
  step(r, 400U);
  CHECK(render(r, "music_list") > 100);
  press(r, BTN_NEXT);
  step(r, 400U);
  render(r, "music_list_back");
  press(r, BTN_NEXT);
  step(r, 400U);
  press(r, BTN_OK);
  step(r, 400U);
  if (ui_screen(&r->ui) == UI_SCR_PLAYING) { CHECK(render(r, "now_playing") > 50); }

  /* brightness */
  env_normal(&e);
  r = brightness(&e);
  step(r, 400U);
  CHECK(render(r, "brightness") > 100);
  e.battery_percent = 15U;
  e.battery_state = BATT_LOW;
  e.brightness_locked = true;
  e.brightness = BRIGHT_LOW;
  r = brightness(&e);
  step(r, 400U);
  CHECK(render(r, "brightness_locked") > 100);

  /* sound */
  r = sound_screen();
  step(r, 400U);
  CHECK(render(r, "sound") > 100);
  press(r, BTN_NEXT);
  step(r, 400U);
  render(r, "sound_clicks");

  /* battery screens */
  env_normal(&e);
  e.battery_percent = 12U;
  e.battery_state = BATT_LOW;
  r = rig_start(UI_START_LOW_NOTICE, &e);
  step(r, 500U);
  CHECK(render(r, "low_notice") > 50);
  e.battery_percent = 0U;
  e.battery_state = BATT_EMPTY;
  r = rig_start(UI_START_EMPTY_ICON, &e);
  step(r, 300U);
  CHECK(render(r, "empty_icon") > 50);
  r = rig_start(UI_START_PLEASE_CHARGE, &e);
  step(r, 800U);
  CHECK(render(r, "please_charge") > 50);
  e.battery_percent = 47U;
  e.battery_state = BATT_CHARGING;
  r = rig_start(UI_START_CHARGING, &e);
  step(r, 800U);
  CHECK(render(r, "charging") > 100);
  r->env.battery_state = BATT_FULL;
  r->env.battery_percent = 100U;
  step(r, 100U);
  CHECK(render(r, "charging_full") > 100);
  r->now += 5U * 60000U;                                /* burn-in shift */
  int a = render(r, NULL);
  (void)a;

  /* clock screens */
  env_normal(&e);
  e.clock_trusted = false;
  r = rig_start(UI_START_CLOCK_ERROR, &e);
  step(r, 500U);
  CHECK(render(r, "clock_error") > 100);
  env_normal(&e);
  r = rig_start(UI_START_HOME, &e);
  step(r, 500U);
  press(r, BTN_SECRET);
  press(r, BTN_NEXT);
  step(r, 400U);
  CHECK(render(r, "clock_fix") > 100);

  /* goodnight */
  r = home();
  ui_power_action(&r->ui, PP_GOODNIGHT, r->now);
  step(r, 1000U);
  render(r, "goodnight");
  step(r, 1250U);
  render(r, "goodnight_fading");
}

TEST(ui_frames_respect_the_colour_split)
{
  UiEnv e;
  Rig *r;
  env_normal(&e);
  e.today = EVENT_BIRTHDAY;
  e.show_number = 22U;
  r = rig_start(UI_START_HOME, &e);
  step(r, 1000U);
  press(r, BTN_NEXT);
  for (int i = 0; i < 4; i++)
  {
    step(r, 400U);
    render(r, NULL);
    CHECK_EQ_INT(0, straddles());
    press(r, BTN_NEXT);
  }
  r = music_list();
  step(r, 400U);
  render(r, NULL);
  CHECK_EQ_INT(0, straddles());
  press(r, BTN_OK);
  step(r, 400U);
  render(r, NULL);
  CHECK_EQ_INT(0, straddles());   /* now playing */
  env_normal(&e);
  r = brightness(&e);
  step(r, 400U);
  render(r, NULL);
  CHECK_EQ_INT(0, straddles());
  e.brightness_locked = true;
  e.battery_state = BATT_LOW;
  r = brightness(&e);
  step(r, 400U);
  render(r, NULL);
  CHECK_EQ_INT(0, straddles());
  static const UiStart starts[] = { UI_START_LOW_NOTICE, UI_START_EMPTY_ICON, UI_START_PLEASE_CHARGE,
                                    UI_START_CHARGING, UI_START_CLOCK_ERROR };
  for (unsigned i = 0; i < sizeof(starts) / sizeof(starts[0]); i++)
  {
    env_normal(&e);
    e.battery_state = (starts[i] == UI_START_CHARGING) ? BATT_CHARGING : BATT_LOW;
    e.clock_trusted = (starts[i] != UI_START_CLOCK_ERROR);
    r = rig_start(starts[i], &e);
    for (int k = 0; k < 8; k++)   /* across the burn-in shifts too */
    {
      step(r, 400U);
      r->now += (starts[i] == UI_START_CHARGING) ? CFG_UI_BURNIN_MS : 0U;
      if (r->slept || ui_screen(&r->ui) == UI_SCR_HOME) { break; }   /* home is the frog's layout */
      render(r, NULL);
      CHECK_EQ_INT(0, straddles());
    }
  }
  r = home();
  press(r, BTN_SECRET);
  press(r, BTN_NEXT);
  step(r, 400U);
  render(r, NULL);
  CHECK_EQ_INT(0, straddles());   /* clock fix */
}

/* ------------------------------------------------------------ midnight while awake */
/* Sets today's event as the app does after clock_event_began, and tells the Ui. */
static void midnight(Rig *r, EventKind k, uint16_t number)
{
  r->env.today = k;
  r->env.show_number = number;
  ui_event_began(&r->ui, &r->env, r->now);
  step(r, CFG_FRAME_MS);
}

TEST(ui_event_began_starts_the_show_from_home)
{
  Rig *r = home();
  midnight(r, EVENT_BIRTHDAY, 22U);
  CHECK_EQ_INT(UI_SCR_SHOW, ui_screen(&r->ui));
  CHECK_EQ_INT(EVENT_BIRTHDAY, r->show.kind);
  CHECK_EQ_INT(22, r->show.number);
  CHECK(r->out.busy);
}

TEST(ui_event_began_interrupts_a_song_menu_and_goodnight)
{
  Rig *r = home();
  press(r, BTN_NEXT);                                   /* menu: Music */
  press(r, BTN_OK);                                     /* music list */
  press(r, BTN_OK);                                     /* Lonely Day */
  REQUIRE(ui_screen(&r->ui) == UI_SCR_PLAYING);
  midnight(r, EVENT_NEW_YEAR, 2027U);
  CHECK_EQ_INT(UI_SCR_SHOW, ui_screen(&r->ui));
  CHECK_EQ_INT(EVENT_NEW_YEAR, r->show.kind);
  CHECK(r->xmas_set);

  r = home();
  press(r, BTN_NEXT);
  REQUIRE(ui_screen(&r->ui) == UI_SCR_MENU);
  midnight(r, EVENT_BIRTHDAY, 23U);
  CHECK_EQ_INT(UI_SCR_SHOW, ui_screen(&r->ui));

  r = home();
  ui_power_action(&r->ui, PP_GOODNIGHT, r->now);
  step(r, 1000U);
  REQUIRE(ui_screen(&r->ui) == UI_SCR_GOODNIGHT);
  midnight(r, EVENT_BIRTHDAY, 23U);
  CHECK_EQ_INT(UI_SCR_SHOW, ui_screen(&r->ui));
  step(r, 3000U);
  CHECK(!r->slept);                                     /* the fade to sleep was cancelled */
}

TEST(ui_event_began_never_on_an_empty_battery)
{
  UiEnv e;
  env_normal(&e);
  e.battery_state = BATT_EMPTY;
  e.battery_percent = 0U;
  Rig *r = rig_start(UI_START_PLEASE_CHARGE, &e);
  step(r, 200U);
  midnight(r, EVENT_BIRTHDAY, 22U);
  CHECK_EQ_INT(UI_SCR_PLEASE_CHARGE, ui_screen(&r->ui));
  r = rig_start(UI_START_EMPTY_ICON, &e);
  step(r, 200U);
  midnight(r, EVENT_BIRTHDAY, 22U);
  CHECK_EQ_INT(UI_SCR_EMPTY_ICON, ui_screen(&r->ui));
}

TEST(ui_event_began_without_an_event_changes_nothing)
{
  Rig *r = home();
  midnight(r, EVENT_NONE, 0U);
  CHECK_EQ_INT(UI_SCR_HOME, ui_screen(&r->ui));
}

/* ------------------------------------------------------------ clock fix idle */
TEST(ui_clock_fix_gives_up_after_a_long_idle)
{
  /* Both buttons pressed in a bag must not keep the device awake for ever:
   * the hidden screen leaves by itself after CFG_UI_FIX_IDLE_MS without a press. */
  Rig *r = home();
  press(r, BTN_SECRET);
  REQUIRE(ui_screen(&r->ui) == UI_SCR_CLOCK_FIX);
  step(r, CFG_UI_FIX_IDLE_MS / 2U);
  press(r, BTN_NEXT);                                   /* a press restarts the wait */
  step(r, CFG_UI_FIX_IDLE_MS - 1000U);
  CHECK_EQ_INT(UI_SCR_CLOCK_FIX, ui_screen(&r->ui));
  CHECK(r->out.busy);
  step(r, 2000U);
  CHECK_EQ_INT(UI_SCR_HOME, ui_screen(&r->ui));
  CHECK(!r->out.busy);
  CHECK_EQ_INT(1, r->clock_adjust);
}

TEST(ui_clock_fix_idle_returns_to_clock_error_when_untrusted)
{
  UiEnv e;
  env_normal(&e);
  e.clock_trusted = false;
  Rig *r = rig_start(UI_START_CLOCK_ERROR, &e);
  step(r, 500U);
  press(r, BTN_SECRET);
  REQUIRE(ui_screen(&r->ui) == UI_SCR_CLOCK_FIX);
  step(r, CFG_UI_FIX_IDLE_MS + 1000U);
  CHECK_EQ_INT(UI_SCR_CLOCK_ERROR, ui_screen(&r->ui));
}

/* ------------------------------------------------------------ BTN2 long = HOME */

TEST(ui_home_long_btn2_leaves_every_menu_screen)
{
  UiEnv e;
  Rig *r = home();
  press(r, BTN_NEXT);
  CHECK_EQ_INT(UI_SCR_MENU, ui_screen(&r->ui));
  press(r, BTN_HOME);
  CHECK_EQ_INT(UI_SCR_HOME, ui_screen(&r->ui));

  r = music_list();
  press(r, BTN_HOME);
  CHECK_EQ_INT(UI_SCR_HOME, ui_screen(&r->ui));

  r = sound_screen();
  CHECK_EQ_INT(UI_SCR_SOUND, ui_screen(&r->ui));
  press(r, BTN_HOME);
  CHECK_EQ_INT(UI_SCR_HOME, ui_screen(&r->ui));
  CHECK(!r->slept);

  env_normal(&e);
  r = brightness(&e);
  press(r, BTN_NEXT);                                  /* preview High, not saved */
  press(r, BTN_HOME);
  CHECK_EQ_INT(UI_SCR_HOME, ui_screen(&r->ui));
  CHECK(!r->saved);
  CHECK_EQ_INT(BRIGHT_MEDIUM, r->last_set_brightness);  /* preview undone */
}

TEST(ui_home_long_btn2_stops_a_song)
{
  Rig *r = music_list();
  press(r, BTN_OK);
  CHECK_EQ_INT(UI_SCR_PLAYING, ui_screen(&r->ui));
  press(r, BTN_HOME);
  CHECK_EQ_INT(UI_SCR_HOME, ui_screen(&r->ui));
  CHECK(!mp_is_playing(&r->mp));
  CHECK(!(r->frog.outfit & FROG_HEADPHONES));
}

TEST(ui_long_btn2_on_home_says_goodnight_and_sleeps)
{
  Rig *r = home();
  press(r, BTN_HOME);
  CHECK_EQ_INT(UI_SCR_GOODNIGHT, ui_screen(&r->ui));
  CHECK_EQ_INT(FROG_ACT_GOODNIGHT, r->frog.action);
  press(r, BTN_HOME);                                  /* a second one does not cancel */
  CHECK_EQ_INT(UI_SCR_GOODNIGHT, ui_screen(&r->ui));
  step(r, 6000U);
  CHECK(r->slept);
}

TEST(ui_long_btn2_is_not_a_minute_on_the_clock_fix_screen)
{
  Rig *r = home();
  press(r, BTN_SECRET);
  CHECK_EQ_INT(UI_SCR_CLOCK_FIX, ui_screen(&r->ui));
  press(r, BTN_HOME);
  CHECK_EQ_INT(UI_SCR_CLOCK_FIX, ui_screen(&r->ui));
  CHECK_EQ_INT(0, r->clock_adjust);
}
