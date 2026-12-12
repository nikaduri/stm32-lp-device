/**
 * @file    test_appcore.c
 * @brief   The main loop's decisions (app/appcore.c): which wake it really
 *          was, whether a wake goes straight back to sleep, the first
 *          screen, the current estimate for the battery gauge, and when a
 *          held button stops counting as activity.
 */
#include "test.h"
#include "appcore.h"
#include "config.h"

/* ------------------------------------------------------------ wake source */
TEST(appcore_wake_cold_and_rtc_stay)
{
  CHECK_EQ_INT(APP_WAKE_COLD, app_wake_resolve(APP_WAKE_COLD, false, true));
  CHECK_EQ_INT(APP_WAKE_COLD, app_wake_resolve(APP_WAKE_COLD, true, false));
  CHECK_EQ_INT(APP_WAKE_RTC,  app_wake_resolve(APP_WAKE_RTC, false, false));
  CHECK_EQ_INT(APP_WAKE_RTC,  app_wake_resolve(APP_WAKE_RTC, true, true));
}

TEST(appcore_wake_btn1_guess_corrected_by_rtc_flags)
{
  /* The countdown's INT is a 7.8 ms pulse. When the wake-up flags did not
   * survive Shutdown and the pulse is over, the board layer guesses BTN1.
   * A fired AF/TF flag with BTN1 up means it was the RTC. */
  CHECK_EQ_INT(APP_WAKE_RTC,  app_wake_resolve(APP_WAKE_BTN1, false, true));
  CHECK_EQ_INT(APP_WAKE_BTN1, app_wake_resolve(APP_WAKE_BTN1, false, false));
  /* BTN1 really down: it is a press, whatever the RTC did meanwhile. */
  CHECK_EQ_INT(APP_WAKE_BTN1, app_wake_resolve(APP_WAKE_BTN1, true, true));
}

/* ------------------------------------------------------------ silent wakes */
TEST(appcore_silent_wakes)
{
  CHECK(app_wake_is_silent(CLOCK_WAKE_FALSE_ALARM, BATT_NORMAL));
  CHECK(app_wake_is_silent(CLOCK_WAKE_FALSE_ALARM, BATT_CHARGING));
  CHECK(app_wake_is_silent(CLOCK_WAKE_POLL, BATT_EMPTY));
  CHECK(app_wake_is_silent(CLOCK_WAKE_POLL, BATT_NORMAL));
  CHECK(!app_wake_is_silent(CLOCK_WAKE_POLL, BATT_CHARGING));
  CHECK(!app_wake_is_silent(CLOCK_WAKE_POLL, BATT_FULL));
  CHECK(app_wake_is_silent(CLOCK_WAKE_EVENT, BATT_EMPTY));
  CHECK(!app_wake_is_silent(CLOCK_WAKE_EVENT, BATT_LOW));
  CHECK(!app_wake_is_silent(CLOCK_WAKE_EVENT, BATT_NORMAL));
  CHECK(!app_wake_is_silent(CLOCK_WAKE_NONE, BATT_NORMAL));
  CHECK(!app_wake_is_silent(CLOCK_WAKE_NONE, BATT_EMPTY));
}

/* ------------------------------------------------------------ first screen */
TEST(appcore_first_screen)
{
  /* empty battery wins */
  CHECK_EQ_INT(UI_START_PLEASE_CHARGE, app_choose_start(APP_WAKE_COLD, CLOCK_WAKE_NONE, BATT_EMPTY, true, EVENT_NONE));
  CHECK_EQ_INT(UI_START_EMPTY_ICON,    app_choose_start(APP_WAKE_BTN1, CLOCK_WAKE_NONE, BATT_EMPTY, true, EVENT_BIRTHDAY));
  /* USB poll */
  CHECK_EQ_INT(UI_START_CHARGING,      app_choose_start(APP_WAKE_RTC, CLOCK_WAKE_POLL, BATT_CHARGING, true, EVENT_NONE));
  /* broken clock, before any show */
  CHECK_EQ_INT(UI_START_CLOCK_ERROR,   app_choose_start(APP_WAKE_BTN1, CLOCK_WAKE_NONE, BATT_NORMAL, false, EVENT_NONE));
  CHECK_EQ_INT(UI_START_CLOCK_ERROR,   app_choose_start(APP_WAKE_COLD, CLOCK_WAKE_NONE, BATT_NORMAL, false, EVENT_NONE));
  /* midnight alarm, and a BTN1 wake on the day replays the show */
  CHECK_EQ_INT(UI_START_SHOW,          app_choose_start(APP_WAKE_RTC, CLOCK_WAKE_EVENT, BATT_NORMAL, true, EVENT_BIRTHDAY));
  CHECK_EQ_INT(UI_START_SHOW,          app_choose_start(APP_WAKE_RTC, CLOCK_WAKE_EVENT, BATT_LOW, true, EVENT_NEW_YEAR));
  CHECK_EQ_INT(UI_START_SHOW,          app_choose_start(APP_WAKE_BTN1, CLOCK_WAKE_NONE, BATT_NORMAL, true, EVENT_BIRTHDAY));
  CHECK_EQ_INT(UI_START_SHOW,          app_choose_start(APP_WAKE_BTN1, CLOCK_WAKE_NONE, BATT_LOW, true, EVENT_NEW_YEAR));
  CHECK_EQ_INT(UI_START_SHOW,          app_choose_start(APP_WAKE_BTN1, CLOCK_WAKE_NONE, BATT_CHARGING, true, EVENT_NEW_YEAR));
  /* a reset (flashing, make settime) never starts a show by itself */
  CHECK_EQ_INT(UI_START_HOME,          app_choose_start(APP_WAKE_COLD, CLOCK_WAKE_NONE, BATT_NORMAL, true, EVENT_BIRTHDAY));
  /* normal days */
  CHECK_EQ_INT(UI_START_LOW_NOTICE,    app_choose_start(APP_WAKE_BTN1, CLOCK_WAKE_NONE, BATT_LOW, true, EVENT_NONE));
  CHECK_EQ_INT(UI_START_HOME,          app_choose_start(APP_WAKE_BTN1, CLOCK_WAKE_NONE, BATT_NORMAL, true, EVENT_NONE));
  CHECK_EQ_INT(UI_START_HOME,          app_choose_start(APP_WAKE_BTN1, CLOCK_WAKE_NONE, BATT_FULL, true, EVENT_NONE));
}

/* ------------------------------------------------------------ load estimate */
TEST(appcore_lit_pixel_count)
{
  static uint8_t fb[1024];
  memset(fb, 0, sizeof(fb));
  CHECK_EQ_INT(0, app_count_lit(fb, sizeof(fb)));
  fb[0] = 0x01U; fb[1] = 0xFFU; fb[1023] = 0x81U;
  CHECK_EQ_INT(11, app_count_lit(fb, sizeof(fb)));
  memset(fb, 0xFF, sizeof(fb));
  CHECK_EQ_INT(8192, app_count_lit(fb, sizeof(fb)));
}

TEST(appcore_load_estimate)
{
  uint16_t base   = app_load_ma(0x10U, 0U, false);
  uint16_t frog   = app_load_ma(0x60U, 1200U, false);
  uint16_t bright = app_load_ma(0xFFU, 1200U, false);
  uint16_t white  = app_load_ma(0xFFU, 8192U, false);
  uint16_t song   = app_load_ma(0x60U, 1200U, true);

  /* awake with a dark screen: MCU + panel overhead, a few mA */
  CHECK(base >= 1U && base <= 4U);
  /* more light, more current; the buzzer adds the most */
  CHECK(frog > base);
  CHECK(bright > frog);
  CHECK(white > bright);
  CHECK(white <= (uint16_t)(CFG_LOAD_MCU_UA / 1000U + CFG_LOAD_OLED_BASE_UA / 1000U + CFG_LOAD_OLED_FULL_MA + 1U));
  CHECK_EQ_INT(frog + CFG_LOAD_BUZZER_MA, song);
  /* never 0: the gauge always assumes some sag while awake */
  CHECK(app_load_ma(0U, 0U, false) >= 1U);
}

/* ------------------------------------------------------------ held buttons */
TEST(appcore_a_held_button_is_activity_until_it_looks_stuck)
{
  CHECK(app_hold_is_activity(0U));
  CHECK(app_hold_is_activity(CFG_SECRET_HOLD_MS + 2000U));    /* the hidden screen needs 10 s */
  CHECK(app_hold_is_activity(CFG_BTN_STUCK_MS - 1U));
  CHECK(!app_hold_is_activity(CFG_BTN_STUCK_MS));
  CHECK(!app_hold_is_activity(600000U));
  CHECK(CFG_BTN_STUCK_MS > CFG_SECRET_HOLD_MS + 5000U);
}
