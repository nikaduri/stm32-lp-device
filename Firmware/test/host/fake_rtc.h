/**
 * @file    fake_rtc.h
 * @brief   A simulated RV-3028 behind an RtcPort, for the Clock tests.
 *
 * It models what matters for the wake-up logic, following the RV-3028
 * application manual:
 *   - time counts in whole seconds; a sub-second phase decides when the
 *     next second tick comes. Writing the time resets the phase (the chip
 *     resets its prescaler on a write to the Seconds register).
 *   - the date alarm compares date, hour and minute, NOT the month. AF is
 *     set on the tick into a matching minute (second 00), so an alarm armed
 *     during its own minute does not fire until the next match.
 *   - the 1 Hz one-shot countdown: its first period is shorter than a
 *     second, so N fires after (N-1, N] s. By default its clock ticks with
 *     the seconds; timer_tick_offset_ms moves its ticks within the second
 *     (the manual does not promise they line up).
 *     timer_first_long switches to the manual's own figure instead.
 *   - INT is low while (AF and AIE) or (TF and TIE). (On the chip the
 *     countdown's INT is only a 7.8 ms pulse; TF stays set. The board layer
 *     and app_wake_resolve() deal with that, not the Clock.)
 *   - a power loss resets the time to 2000-01-01, sets PORF and clears the
 *     alarm and timer setup.
 *   - bus errors (the next N calls fail, or every call), and a delay per
 *     call so tests can race the clock against the firmware.
 *
 * The calendar maths here is its own naive code (not datetime.c), so a bug
 * in DateTime cannot hide itself in the simulation.
 */
#ifndef FAKE_RTC_H
#define FAKE_RTC_H

#include <stdint.h>
#include <stdbool.h>
#include "clock.h"

typedef struct
{
  RtcPort  port;

  uint32_t secs;          /* seconds since 2000-01-01 00:00:00 */
  uint16_t phase_ms;      /* 0..999 into the current second */
  uint64_t elapsed_ms;    /* real time that passed in the simulation */

  bool     raw_on;        /* get_time returns `raw` (garbage registers) */
  DateTime raw;

  uint8_t  flags;         /* RTC_FLAG_* */
  bool     alarm_on;      /* alarm fields enabled (AE bits 0) */
  bool     aie;
  AlarmPlan alarm;
  bool     timer_on;
  bool     tie;
  uint32_t timer_ms_left; /* real time until the countdown fires */
  bool     timer_first_long;     /* the manual's timing (4.8.3): the first period
                                  * is n s .. n s + 15.625 ms, here n s plus
                                  * timer_tick_offset_ms % 16 */
  uint16_t timer_tick_offset_ms; /* where the 1 Hz timer clock ticks within a
                                  * second: 0 = on the seconds tick (default) */

  int      fail_next;     /* the next N port calls fail */
  bool     dead;          /* every port call fails */
  uint16_t ms_per_call;   /* time each port call takes */

  /* counters for the tests */
  uint32_t n_calls, n_set_time, n_set_alarm, n_disable_alarm, n_start_cd, n_stop_cd;
  uint32_t n_af, n_tf;    /* times AF / TF got set */
} FakeRtc;

void fake_rtc_init(FakeRtc *f, const DateTime *start);
uint32_t fake_rtc_secs_of(const DateTime *t);         /* naive, independent */
void fake_rtc_date_of(uint32_t secs, DateTime *out);  /* naive, independent */
void fake_rtc_now(const FakeRtc *f, DateTime *out);
void fake_rtc_set_now(FakeRtc *f, const DateTime *t, uint16_t phase_ms);

void fake_rtc_advance_ms(FakeRtc *f, uint64_t ms);
bool fake_rtc_int_low(const FakeRtc *f);
/* Sleeps (jumping ahead quickly) until INT goes low or max_ms passes.
 * Returns true when INT went low. INT already low returns true at once. */
bool fake_rtc_sleep_until_int(FakeRtc *f, uint64_t max_ms);
void fake_rtc_power_loss(FakeRtc *f);

#endif /* FAKE_RTC_H */
