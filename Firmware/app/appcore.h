/**
 * @file    appcore.h
 * @brief   The main loop's decisions, as pure functions so the host tests
 *          cover them (hw/app_main.c only wires them to the hardware).
 *
 * Owner: integration.
 */
#ifndef APP_APPCORE_H
#define APP_APPCORE_H

#include <stdint.h>
#include <stdbool.h>
#include "clock.h"
#include "battery.h"
#include "ui.h"

/* Same order as HwWake in hw/hw.h. */
typedef enum
{
  APP_WAKE_COLD = 0,   /* power-on, reset pin, debugger */
  APP_WAKE_BTN1,
  APP_WAKE_RTC,
} AppWake;

/* What woke us, really. The board layer reads the MCU wake-up flags, and
 * when Shutdown wiped them it looks at the pins: RTC INT low means RTC,
 * anything else is taken for BTN1. The countdown's INT is only a 7.8 ms
 * pulse, so a countdown wake can look like BTN1. `btn1_down` is the pin
 * now, `rtc_fired` is clock_rtc_fired(). */
AppWake app_wake_resolve(AppWake board_guess, bool btn1_down, bool rtc_fired);

/* An RTC wake that needs no screen: the monthly false alarm, the USB poll
 * without USB, or an event with an empty battery. */
bool    app_wake_is_silent(ClockWake cw, BattState bs);

/* The first screen of a wake. */
UiStart app_choose_start(AppWake wake, ClockWake cw, BattState bs, bool clock_trusted, EventKind today);

/* Estimated battery current while awake, for batt_update_loaded(): MCU,
 * the OLED (scales with panel contrast and lit pixels), the buzzer.
 * The constants are in config.h (CFG_LOAD_*); measure them on the board. */
uint16_t app_load_ma(uint8_t contrast, uint16_t lit_pixels, bool buzzer_on);
uint16_t app_count_lit(const uint8_t *fb, uint16_t bytes);

/* A button held for `held_ms` still counts as a person using the device. */
bool    app_hold_is_activity(uint32_t held_ms);

#endif /* APP_APPCORE_H */
