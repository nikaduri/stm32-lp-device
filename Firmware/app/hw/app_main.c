/**
 * @file    app_main.c
 * @brief   Application entry point: one wake-up = one run of main(), which
 *          always ends in Shutdown (wake-up from Shutdown is a reset).
 *
 * Owner: integration. The decisions live in app/appcore.c (host-tested);
 * this file only wires them to the hardware.
 *
 *  1. Boot, find out why we woke (cold, BTN1, RTC). A countdown wake can
 *     look like BTN1 (its INT is a 7.8 ms pulse): the RTC flags decide.
 *  2. VDD_SW on, load settings, read and validate the clock.
 *  3. An RTC wake that needs no screen (monthly false alarm, the USB poll
 *     without USB, an event on an empty battery): back to Shutdown.
 *  4. Rested battery reading BEFORE the OLED and buzzer turn on.
 *  5. Choose the first screen, then run the 30 fps loop until the Ui asks
 *     to sleep. Midnight of an event day while awake starts the show.
 *  6. Save settings, wait for BTN1 to be let go, arm the RTC, Shutdown.
 *
 * With CFG_UART_LOG (default on; make app LOG=0 turns it off) each step,
 * every button, screen change and power decision, and once a second the RTC
 * time and battery, go out on the UART log (CON5, PA10, 115200 8N1).
 */
#include "hw.h"
#include "../config.h"
#include "../appcore.h"
#include "../buttons.h"
#include "../power_policy.h"
#include "../ui.h"
#include "../rng.h"
#include "app_log.h"

#if CFG_UART_LOG
static const char *const k_wake_name[]  = { "cold", "BTN1", "RTC" };
static const char *const k_cw_name[]    = { "none", "event", "false-alarm", "poll" };
static const char *const k_batt_name[]  = { "normal", "low", "EMPTY", "charging", "full" };
static const char *const k_btn_name[]   = { "-", "NEXT(BTN1)", "BACK(BTN1 long)", "OK(BTN2)", "SECRET", "HOME(BTN2 long)" };
static const char *const k_pp_name[]    = { "stay", "charge-screen", "goodnight", "empty-shutdown" };
static const char *const k_vol_name[]   = { "low", "medium", "high" };
static const char *const k_scr_name[UI_SCR_COUNT] = {
  "home", "menu", "music", "playing", "brightness", "low-notice", "empty-icon",
  "please-charge", "charging", "clock-error", "clock-fix", "goodnight", "show", "sound" };
#define NAME(t, i) (((uint32_t)(i) < (sizeof(t) / sizeof((t)[0]))) ? (t)[(i)] : "?")
#endif

static void log_time(const char *tag, const DateTime *t)
{
  APP_LOG("[%s] %04u-%02u-%02u %02u:%02u:%02u\n", tag, (unsigned)t->year, (unsigned)t->month,
          (unsigned)t->day, (unsigned)t->hour, (unsigned)t->minute, (unsigned)t->second);
  (void)tag; (void)t;
}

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
static uint8_t      s_contrast;     /* what the panel was last told */

static void set_contrast(uint8_t c)
{
  const DisplayPort *d = hw_display_port();
  d->contrast(d->ctx, c);
  s_contrast = c;
}

static void sleep_now(bool display_was_on) __attribute__((noreturn));
static void sleep_now(bool display_was_on)
{
  const DisplayPort *d = hw_display_port();
  bool btn1_free;

  mp_stop(&s_music);
  s_settings.battery_saved = batt_saved(&s_batt);
  (void)settings_save(&s_settings, hw_nv_port());
  if (display_was_on) { d->power(d->ctx, false); }
  APP_LOG("[sleep] battery %u%% saved, Shutdown\n", (unsigned)s_settings.battery_saved);

  /* A held BTN1 keeps WKUP1 low. After a screen, give the finger a moment;
   * a silent RTC wake does not wait (a held BTN1 there is a stuck one). If
   * it is still down, BTN1 is left out of the wake-up pins and the poll
   * countdown wakes us in CFG_EMPTY_POLL_S to look again. */
  btn1_free = hw_wait_btn1_release(display_was_on ? CFG_BTN1_RELEASE_WAIT_MS : 0U);
  if (!btn1_free) { APP_LOG("[sleep] BTN1 still down: RTC poll wake only\n"); }
  (void)clock_arm_for_sleep(&s_clock, (batt_state(&s_batt) == BATT_EMPTY) || !btn1_free);
  hw_shutdown(btn1_free);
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
  e->volume            = s_settings.volume;
  e->click_sound       = s_settings.click_sound;
}

static uint16_t load_ma(void)
{
  return app_load_ma(s_contrast, app_count_lit(s_fb, GFX_BUF_SIZE), mp_is_playing(&s_music));
}

int main(void)
{
  const DisplayPort *disp = hw_display_port();
  HwWake    hw_wake = hw_boot();
  bool      btn1_at_wake = hw_btn1_down();
  AppWake   wake;
  EventKind wake_event = EVENT_NONE;
  ClockWake cw = CLOCK_WAKE_NONE;
  UiEnv     env;
  UiOutput  out = { 0 };
  uint32_t  seed, now, next_second;
  UiScreen  last_screen;

  /* 2. rails, settings, clock */
  APP_LOG("\n[boot] hw wake %s, BTN1 %s\n", NAME(k_wake_name, hw_wake), btn1_at_wake ? "down" : "up");
  hw_rails_on();
  if (!settings_load(&s_settings, hw_nv_port())) { APP_LOG("[boot] settings invalid, defaults\n"); }
  hw_tone_volume(s_settings.volume);
  clock_init(&s_clock, hw_rtc_port());
  (void)clock_refresh(&s_clock);
  log_time(clock_is_trusted(&s_clock) ? "rtc" : "rtc UNTRUSTED", clock_now(&s_clock));
  APP_LOG("[boot] brightness %u, volume %s, clicks %s\n", (unsigned)s_settings.brightness,
          NAME(k_vol_name, s_settings.volume), s_settings.click_sound ? "on" : "off");

  /* 1. what woke us, really */
  wake = (AppWake)hw_wake;
  if ((wake == APP_WAKE_BTN1) && !btn1_at_wake)
  {
    wake = app_wake_resolve(wake, btn1_at_wake, clock_rtc_fired(&s_clock));
  }
  if (wake == APP_WAKE_RTC) { cw = clock_wake_cause(&s_clock, &wake_event); }
  APP_LOG("[boot] wake %s, rtc cause %s\n", NAME(k_wake_name, wake), NAME(k_cw_name, cw));

  /* 4. rested battery, before any load */
  batt_init(&s_batt, s_settings.battery_saved);
  batt_update_rested(&s_batt, hw_vbat_mv(), hw_charger());
  APP_LOG("[batt] rested %u%% %s\n", (unsigned)batt_percent(&s_batt), NAME(k_batt_name, batt_state(&s_batt)));

  /* 3. silent wakes */
  if (app_wake_is_silent(cw, batt_state(&s_batt))) { APP_LOG("[boot] silent wake\n"); sleep_now(false); }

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
  set_contrast(gfx_contrast_for((uint8_t)env.brightness));
  ui_init(&s_ui, &s_frog, &s_music, &s_show,
          app_choose_start(wake, cw, env.battery_state, env.clock_trusted, env.today),
          &env, rng_next(&seed), now);
  next_second = now + 1000U;
  last_screen = ui_screen(&s_ui);
  APP_LOG("[ui] start on %s\n", NAME(k_scr_name, last_screen));

  for (;;)
  {
    uint32_t frame_start = hw_millis();
    ButtonEvent ev;
    PowerAction pa;
    DateTime set_to;
    EventKind began;
    now = frame_start;

    /* make settime: the PC wrote a time into the mailbox over SWD */
    if (settime_take(hw_settime_mailbox(), &set_to))
    {
      bool ok = clock_set(&s_clock, &set_to);
      log_time(ok ? "settime" : "settime FAILED", &set_to);
    }

    if ((int32_t)(now - next_second) >= 0)
    {
      next_second += 1000U;
      if ((int32_t)(now - next_second) >= 0) { next_second = now + 1000U; }   /* fell behind (EEPROM write) */
      (void)clock_refresh(&s_clock);
      batt_update_loaded(&s_batt, hw_vbat_mv(), load_ma(), hw_charger(), now);
      APP_LOG("[%02u:%02u:%02u%s] batt %u%% %s, %s, idle %lus\n",
              (unsigned)clock_now(&s_clock)->hour, (unsigned)clock_now(&s_clock)->minute,
              (unsigned)clock_now(&s_clock)->second, clock_is_trusted(&s_clock) ? "" : "?",
              (unsigned)batt_percent(&s_batt), NAME(k_batt_name, batt_state(&s_batt)),
              NAME(k_scr_name, ui_screen(&s_ui)),
              (unsigned long)((now - s_power.last_activity_ms) / 1000U));
    }
    fill_env(&env);

    /* midnight of an event day passed while awake: the show starts now */
    if (clock_event_began(&s_clock, &began) && (began == env.today))
    {
      APP_LOG("[event] began, show\n");
      ui_event_began(&s_ui, &env, now);
    }

    ev = buttons_update(&s_buttons, hw_btn1_down(), hw_btn2_down(), now);
    if (ev != BTN_NONE)
    {
      APP_LOG("[btn] %s\n", NAME(k_btn_name, ev));
      pp_activity(&s_power, now);
      if (s_settings.click_sound) { mp_click(&s_music, now); }
      ui_button(&s_ui, ev, &env, now);
    }
    /* holding a button keeps us awake, but not a button squashed in a bag */
    if (buttons_any_down(&s_buttons) && app_hold_is_activity(buttons_held_ms(&s_buttons, now)))
    {
      pp_activity(&s_power, now);
    }

    pa = pp_update(&s_power, now, env.battery_state, out.busy);
    if (pa != PP_STAY)
    {
      bool taken = ui_power_action(&s_ui, (uint8_t)pa, now);
      APP_LOG("[power] %s%s\n", NAME(k_pp_name, pa), taken ? "" : " (not now)");
      if (!taken) { pp_refused(&s_power, pa); }
    }

    mp_update(&s_music, now);
    ui_update(&s_ui, &env, &out, now);

    if (out.set_brightness)  { set_contrast(gfx_contrast_for((uint8_t)out.brightness)); }
    if (out.set_contrast)    { set_contrast(out.contrast); }   /* fades, dim charging screen; wins */
    if (out.xmas_song_set)   { s_settings.last_xmas_song = out.xmas_song; }
    if (out.sound_set)
    {
      s_settings.volume = out.volume;
      s_settings.click_sound = out.click_sound;
      hw_tone_volume(out.volume);   /* before the sample giggle starts playing */
      (void)settings_save(&s_settings, hw_nv_port());
      APP_LOG("[sound] volume %s, clicks %s\n", NAME(k_vol_name, out.volume), out.click_sound ? "on" : "off");
    }
    if ((out.sfx == FROG_SFX_GIGGLE) && s_settings.click_sound) { mp_giggle(&s_music, now); }
    if (out.save_settings)   { s_settings.brightness = out.brightness; (void)settings_save(&s_settings, hw_nv_port()); }
    if (out.clock_adjust_min != 0) { (void)clock_adjust_minutes(&s_clock, out.clock_adjust_min); }
    if (ui_screen(&s_ui) != last_screen)
    {
      last_screen = ui_screen(&s_ui);
      APP_LOG("[ui] %s\n", NAME(k_scr_name, last_screen));
    }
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
  hw_shutdown(!hw_btn1_down());   /* a held BTN1 would wake us at once */
}
