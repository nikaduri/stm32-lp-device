/**
 * @file    app_main.c
 * @brief   Application entry point: one wake-up = one run of main(), which
 *          always ends in Shutdown (wake-up from Shutdown is a reset).
 *
 * Owner: integration (the last workstream). This skeleton already wires
 * every module in the agreed order, so each workstream can try its part on
 * the board with `make app` as soon as its module is real.
 *
 *  1. Boot, find out why we woke (cold, BTN1, RTC).
 *  2. VDD_SW on, load settings, read and validate the clock.
 *  3. An RTC wake that is not a real event (monthly false alarm, or the
 *     empty-battery USB poll without USB): back to Shutdown, screen off.
 *  4. Rested battery reading BEFORE the OLED and buzzer turn on.
 *  5. Choose the first screen, then run the 30 fps loop until the Ui asks
 *     to sleep.
 *  6. Save settings, arm the RTC, Shutdown.
 */
#include "hw.h"
#include "../config.h"
#include "../buttons.h"
#include "../power_policy.h"
#include "../ui.h"
#include "../rng.h"

static uint8_t s_fb[GFX_BUF_SIZE];

static Settings     s_settings;
static Clock        s_clock;
static BatteryGauge s_batt;
static Buttons      s_buttons;
static PowerPolicy  s_power;
static MusicPlayer  s_music;
static Frog         s_frog;
static Show         s_show;
static Ui           s_ui;
static Canvas       s_canvas;

static void sleep_now(bool display_was_on) __attribute__((noreturn));
static void sleep_now(bool display_was_on)
{
  const DisplayPort *d = hw_display_port();
  mp_stop(&s_music);
  s_settings.battery_saved = batt_saved(&s_batt);
  (void)settings_save(&s_settings, hw_nv_port());
  (void)clock_arm_for_sleep(&s_clock, batt_state(&s_batt) == BATT_EMPTY);
  if (display_was_on) { d->power(d->ctx, false); }
  hw_shutdown();
}

static UiStart choose_start(HwWake wake, ClockWake cw)
{
  BattState bs = batt_state(&s_batt);
  if (bs == BATT_EMPTY)                  { return (wake == HW_WAKE_COLD) ? UI_START_PLEASE_CHARGE : UI_START_EMPTY_ICON; }
  if (cw == CLOCK_WAKE_POLL)             { return UI_START_CHARGING; }
  if (!clock_is_trusted(&s_clock))       { return UI_START_CLOCK_ERROR; }
  if (cw == CLOCK_WAKE_EVENT)            { return UI_START_SHOW; }
  if ((wake == HW_WAKE_BTN1) && (clock_today_event(&s_clock) != EVENT_NONE)) { return UI_START_SHOW; }
  if (bs == BATT_LOW)                    { return UI_START_LOW_NOTICE; }
  return UI_START_HOME;
}

static void fill_env(UiEnv *e)
{
  uint8_t age = 0U;
  e->battery_percent   = batt_percent(&s_batt);
  e->battery_state     = batt_state(&s_batt);
  e->clock_trusted     = clock_is_trusted(&s_clock);
  e->today             = clock_today_event(&s_clock);
  e->now               = *clock_now(&s_clock);
  e->show_number       = 0U;
  if (e->today == EVENT_BIRTHDAY)      { if (clock_age(&s_clock, &age)) { e->show_number = age; } }
  else if (e->today == EVENT_NEW_YEAR) { e->show_number = e->now.year; }
  e->brightness_locked = (e->battery_state == BATT_LOW);
  e->brightness        = e->brightness_locked ? BRIGHT_LOW : s_settings.brightness;
  e->last_xmas_song    = s_settings.last_xmas_song;
}

int main(void)
{
  const DisplayPort *disp = hw_display_port();
  HwWake    wake = hw_boot();
  bool      btn1_at_wake = hw_btn1_down();
  EventKind wake_event = EVENT_NONE;
  ClockWake cw = CLOCK_WAKE_NONE;
  UiEnv     env;
  UiOutput  out = { 0 };
  uint32_t  seed, now, next_second;

  /* 2. rails, settings, clock */
  hw_rails_on();
  (void)settings_load(&s_settings, hw_nv_port());
  clock_init(&s_clock, hw_rtc_port());
  (void)clock_refresh(&s_clock);
  if (wake == HW_WAKE_RTC) { cw = clock_wake_cause(&s_clock, &wake_event); }

  /* 4. rested battery, before any load */
  batt_init(&s_batt, s_settings.battery_saved);
  batt_update_rested(&s_batt, hw_vbat_mv(), hw_charger());

  /* 3. silent wakes */
  if (cw == CLOCK_WAKE_FALSE_ALARM)                         { sleep_now(false); }
  if ((cw == CLOCK_WAKE_POLL) && !batt_usb(&s_batt))        { sleep_now(false); }
  if ((cw == CLOCK_WAKE_EVENT) && (batt_state(&s_batt) == BATT_EMPTY)) { sleep_now(false); }

  /* 5. screen and modules */
  seed = hw_entropy() ^ (uint32_t)clock_now(&s_clock)->second;
  gfx_init(&s_canvas, s_fb);
  disp->power(disp->ctx, true);
  mp_init(&s_music, hw_tone_port());
  frog_init(&s_frog, rng_next(&seed));
  now = hw_millis();
  buttons_init(&s_buttons, btn1_at_wake, now);
  pp_init(&s_power, now);
  fill_env(&env);
  disp->contrast(disp->ctx, gfx_contrast_for((uint8_t)env.brightness));
  ui_init(&s_ui, &s_frog, &s_music, &s_show, choose_start(wake, cw), &env, rng_next(&seed), now);
  next_second = now + 1000U;

  for (;;)
  {
    uint32_t frame_start = hw_millis();
    ButtonEvent ev;
    PowerAction pa;
    DateTime set_to;
    now = frame_start;

    if (settime_take(hw_settime_mailbox(), &set_to)) { (void)clock_set(&s_clock, &set_to); }

    if ((int32_t)(now - next_second) >= 0)
    {
      next_second += 1000U;
      (void)clock_refresh(&s_clock);
      /* TODO(integration): estimate load_ma from brightness and the buzzer. */
      batt_update_loaded(&s_batt, hw_vbat_mv(), 10U, hw_charger(), now);
    }
    fill_env(&env);

    ev = buttons_update(&s_buttons, hw_btn1_down(), hw_btn2_down(), now);
    if (ev != BTN_NONE)
    {
      pp_activity(&s_power, now);
      if (s_settings.click_sound) { mp_click(&s_music, now); }
      ui_button(&s_ui, ev, &env, now);
    }
    if (buttons_any_down(&s_buttons)) { pp_activity(&s_power, now); }

    pa = pp_update(&s_power, now, env.battery_state, out.busy);
    if (pa != PP_STAY) { ui_power_action(&s_ui, (uint8_t)pa, now); }

    mp_update(&s_music, now);
    ui_update(&s_ui, &env, &out, now);

    if (out.set_brightness)  { disp->contrast(disp->ctx, gfx_contrast_for((uint8_t)out.brightness)); }
    if (out.set_contrast)    { disp->contrast(disp->ctx, out.contrast); }   /* fades, dim charging screen */
    if (out.xmas_song_set)   { s_settings.last_xmas_song = out.xmas_song; }
    /* TODO(integration): play out.sfx (FROG_SFX_GIGGLE on a boop). */
    if (out.save_settings)   { s_settings.brightness = out.brightness; (void)settings_save(&s_settings, hw_nv_port()); }
    if (out.clock_adjust_min != 0) { (void)clock_adjust_minutes(&s_clock, out.clock_adjust_min); }
    if (out.sleep_now)       { sleep_now(true); }

    gfx_clear(&s_canvas);
    ui_draw(&s_ui, &env, &s_canvas, now);
    disp->flush(disp->ctx, s_fb);

    /* Sleep to the next frame, waking for note changes so music keeps exact time. */
    for (;;)
    {
      uint32_t frame_end = frame_start + CFG_FRAME_MS;
      hw_sleep_until(mp_next_event_ms(&s_music, frame_end));
      if ((int32_t)(hw_millis() - frame_end) >= 0) { break; }
      mp_update(&s_music, hw_millis());
    }
  }
}

/* Any fault: rails off and Shutdown, so a bug can't drain the battery. */
void HardFault_Handler(void)
{
  hw_shutdown();
}
