/**
 * @file    appcore.c
 * @brief   See appcore.h.
 */
#include "appcore.h"
#include "config.h"

AppWake app_wake_resolve(AppWake board_guess, bool btn1_down, bool rtc_fired)
{
  if ((board_guess == APP_WAKE_BTN1) && !btn1_down && rtc_fired) { return APP_WAKE_RTC; }
  return board_guess;
}

bool app_wake_is_silent(ClockWake cw, BattState bs)
{
  bool usb = (bs == BATT_CHARGING) || (bs == BATT_FULL);
  switch (cw)
  {
    case CLOCK_WAKE_FALSE_ALARM: return true;
    case CLOCK_WAKE_POLL:        return !usb;
    case CLOCK_WAKE_EVENT:       return bs == BATT_EMPTY;
    default:                     return false;
  }
}

UiStart app_choose_start(AppWake wake, ClockWake cw, BattState bs, bool clock_trusted, EventKind today)
{
  if (bs == BATT_EMPTY)              { return (wake == APP_WAKE_COLD) ? UI_START_PLEASE_CHARGE : UI_START_EMPTY_ICON; }
  if (cw == CLOCK_WAKE_POLL)         { return UI_START_CHARGING; }
  if (!clock_trusted)                { return UI_START_CLOCK_ERROR; }
  if (cw == CLOCK_WAKE_EVENT)        { return UI_START_SHOW; }
  if ((wake == APP_WAKE_BTN1) && (today != EVENT_NONE)) { return UI_START_SHOW; }
  if (bs == BATT_LOW)                { return UI_START_LOW_NOTICE; }
  return UI_START_HOME;
}

uint16_t app_load_ma(uint8_t contrast, uint16_t lit_pixels, bool buzzer_on)
{
  /* OLED pixel current ~ lit share x contrast share x full-white current */
  uint32_t pix_ua = ((uint32_t)CFG_LOAD_OLED_FULL_MA * 1000UL * lit_pixels / 8192UL) * contrast / 255UL;
  uint32_t ua = CFG_LOAD_MCU_UA + CFG_LOAD_OLED_BASE_UA + pix_ua;
  uint32_t ma = (ua + 500UL) / 1000UL;
  if (ma == 0UL) { ma = 1UL; }
  if (buzzer_on) { ma += CFG_LOAD_BUZZER_MA; }
  return (uint16_t)ma;
}

uint16_t app_count_lit(const uint8_t *fb, uint16_t bytes)
{
  uint16_t n = 0U;
  for (uint16_t i = 0U; i < bytes; i++)
  {
    uint8_t b = fb[i];
    while (b != 0U) { b &= (uint8_t)(b - 1U); n++; }
  }
  return n;
}

bool app_hold_is_activity(uint32_t held_ms)
{
  return held_ms < CFG_BTN_STUCK_MS;
}
