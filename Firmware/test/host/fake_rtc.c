/**
 * @file    fake_rtc.c
 * @brief   Simulated RV-3028. See fake_rtc.h.
 */
#include "fake_rtc.h"
#include <string.h>

#define DAY_S 86400UL

/* ------------------------------------------------------------ naive calendar */
static int f_leap(uint32_t y) { return ((y % 4U == 0U) && (y % 100U != 0U)) || (y % 400U == 0U); }

static uint32_t f_mdays(uint32_t y, uint32_t m)
{
  static const uint8_t k[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
  return (m == 2U && f_leap(y)) ? 29U : k[m - 1U];
}

static bool f_valid(const DateTime *t)
{
  return (t->year >= 2000U) && (t->year <= 2099U) && (t->month >= 1U) && (t->month <= 12U) &&
         (t->day >= 1U) && (t->day <= f_mdays(t->year, t->month)) &&
         (t->hour < 24U) && (t->minute < 60U) && (t->second < 60U);
}

uint32_t fake_rtc_secs_of(const DateTime *t)
{
  uint32_t days = 0U;
  for (uint32_t y = 2000U; y < t->year; y++) { days += f_leap(y) ? 366U : 365U; }
  for (uint32_t m = 1U; m < t->month; m++)   { days += f_mdays(t->year, m); }
  days += (uint32_t)t->day - 1U;
  return days * DAY_S + t->hour * 3600U + t->minute * 60U + t->second;
}

void fake_rtc_date_of(uint32_t secs, DateTime *out)
{
  uint32_t days = secs / DAY_S, rem = secs % DAY_S, y = 2000U, m = 1U;
  while (days >= (f_leap(y) ? 366U : 365U)) { days -= f_leap(y) ? 366U : 365U; y++; }
  while (days >= f_mdays(y, m)) { days -= f_mdays(y, m); m++; }
  out->year = (uint16_t)y; out->month = (uint8_t)m; out->day = (uint8_t)(days + 1U);
  out->hour = (uint8_t)(rem / 3600U); out->minute = (uint8_t)((rem / 60U) % 60U);
  out->second = (uint8_t)(rem % 60U);
}

/* ------------------------------------------------------------ time flow */
/* Seconds of the next alarm match strictly after f->secs, or UINT32_MAX. */
static uint32_t next_alarm_match(const FakeRtc *f)
{
  uint32_t day0 = f->secs / DAY_S;
  if (!f->alarm_on) { return UINT32_MAX; }
  for (uint32_t d = 0U; d <= 62U; d++)
  {
    DateTime dd;
    uint32_t ds = (day0 + d) * DAY_S;
    fake_rtc_date_of(ds, &dd);
    if (dd.day == f->alarm.date)
    {
      uint32_t cand = ds + f->alarm.hour * 3600U + f->alarm.minute * 60U;
      if (cand > f->secs) { return cand; }
    }
  }
  return UINT32_MAX;
}

static void tick(FakeRtc *f)
{
  f->secs++;
  if (f->alarm_on && ((f->secs % 60U) == 0U))
  {
    DateTime t;
    fake_rtc_date_of(f->secs, &t);
    if ((t.day == f->alarm.date) && (t.hour == f->alarm.hour) && (t.minute == f->alarm.minute))
    {
      f->flags |= RTC_FLAG_AF;
      f->n_af++;
    }
  }
}

void fake_rtc_advance_ms(FakeRtc *f, uint64_t ms)
{
  f->elapsed_ms += ms;
  while (ms > 0U)
  {
    uint64_t step = 1000U - f->phase_ms;
    if (ms < step) { step = ms; }
    if (f->timer_on && (f->timer_ms_left < step)) { step = f->timer_ms_left; }
    f->phase_ms = (uint16_t)(f->phase_ms + step);
    ms -= step;
    if (f->timer_on)
    {
      f->timer_ms_left -= (uint32_t)step;
      if (f->timer_ms_left == 0U) { f->flags |= RTC_FLAG_TF; f->n_tf++; f->timer_on = false; }
    }
    if (f->phase_ms == 1000U) { f->phase_ms = 0U; tick(f); }

    if ((f->phase_ms == 0U) && (ms >= 2000U))
    {
      /* Jump over whole seconds in which nothing can happen. */
      uint64_t k = ms / 1000U - 1U;
      uint32_t a = next_alarm_match(f);
      if (f->timer_on && (k > (uint64_t)(f->timer_ms_left - 1U) / 1000U)) { k = (f->timer_ms_left - 1U) / 1000U; }
      if ((a != UINT32_MAX) && (k > (uint64_t)(a - f->secs - 1U))) { k = a - f->secs - 1U; }
      f->secs += (uint32_t)k;
      if (f->timer_on) { f->timer_ms_left -= (uint32_t)(k * 1000U); }
      ms -= k * 1000U;
    }
  }
}

bool fake_rtc_int_low(const FakeRtc *f)
{
  return (((f->flags & RTC_FLAG_AF) != 0U) && f->aie) || (((f->flags & RTC_FLAG_TF) != 0U) && f->tie);
}

bool fake_rtc_sleep_until_int(FakeRtc *f, uint64_t max_ms)
{
  while (!fake_rtc_int_low(f))
  {
    uint64_t step = max_ms, to_tick = 1000U - f->phase_ms;
    uint32_t a = (f->aie) ? next_alarm_match(f) : UINT32_MAX;
    if (max_ms == 0U) { return false; }
    if (f->timer_on && f->tie && (f->timer_ms_left < step)) { step = f->timer_ms_left; }
    if (a != UINT32_MAX)
    {
      uint64_t t = to_tick + (uint64_t)(a - f->secs - 1U) * 1000U;
      if (t < step) { step = t; }
    }
    fake_rtc_advance_ms(f, step);
    max_ms -= step;
  }
  return true;
}

void fake_rtc_power_loss(FakeRtc *f)
{
  f->secs = 0U; f->phase_ms = 0U; f->raw_on = false;
  f->flags = RTC_FLAG_PORF;
  f->alarm_on = false; f->aie = false; f->timer_on = false; f->tie = false; f->timer_ms_left = 0U;
}

void fake_rtc_now(const FakeRtc *f, DateTime *out) { fake_rtc_date_of(f->secs, out); }

void fake_rtc_set_now(FakeRtc *f, const DateTime *t, uint16_t phase_ms)
{
  f->secs = fake_rtc_secs_of(t);
  f->phase_ms = phase_ms;
  f->raw_on = false;
}

/* ------------------------------------------------------------ the port */
static int begin(FakeRtc *f)
{
  f->n_calls++;
  if (f->ms_per_call != 0U) { fake_rtc_advance_ms(f, f->ms_per_call); }
  if (f->dead) { return -1; }
  if (f->fail_next > 0) { f->fail_next--; return -1; }
  return 0;
}

static int p_get_time(void *ctx, DateTime *t)
{
  FakeRtc *f = ctx;
  if (begin(f) != 0) { return -1; }
  if (f->raw_on) { *t = f->raw; } else { fake_rtc_date_of(f->secs, t); }
  return 0;
}

static int p_set_time(void *ctx, const DateTime *t)
{
  FakeRtc *f = ctx;
  if (begin(f) != 0) { return -1; }
  f->n_set_time++;
  f->phase_ms = 0U;
  if (f_valid(t)) { f->secs = fake_rtc_secs_of(t); f->raw_on = false; }
  else            { f->raw = *t; f->raw_on = true; }
  return 0;
}

static int p_get_flags(void *ctx, uint8_t *flags)
{
  FakeRtc *f = ctx;
  if (begin(f) != 0) { return -1; }
  *flags = f->flags;
  return 0;
}

static int p_clear_flags(void *ctx, uint8_t flags)
{
  FakeRtc *f = ctx;
  if (begin(f) != 0) { return -1; }
  f->flags = (uint8_t)(f->flags & ~flags);
  return 0;
}

static int p_set_alarm(void *ctx, const AlarmPlan *p)
{
  FakeRtc *f = ctx;
  if (begin(f) != 0) { return -1; }
  if ((p->date < 1U) || (p->date > 31U) || (p->hour > 23U) || (p->minute > 59U)) { return -4; }
  f->n_set_alarm++;
  f->flags = (uint8_t)(f->flags & ~RTC_FLAG_AF);   /* hw_rtc / the driver clear AF first */
  f->alarm = *p; f->alarm_on = true; f->aie = true;
  return 0;
}

static int p_disable_alarm(void *ctx)
{
  FakeRtc *f = ctx;
  if (begin(f) != 0) { return -1; }
  f->n_disable_alarm++;
  f->alarm_on = false; f->aie = false;
  f->flags = (uint8_t)(f->flags & ~RTC_FLAG_AF);
  return 0;
}

static int p_start_countdown(void *ctx, uint16_t seconds)
{
  FakeRtc *f = ctx;
  if (begin(f) != 0) { return -1; }
  if ((seconds == 0U) || (seconds > 4095U)) { return -4; }
  f->n_start_cd++;
  f->flags = (uint8_t)(f->flags & ~RTC_FLAG_TF);
  {
    uint32_t first = (uint32_t)((f->timer_tick_offset_ms + 1000U - f->phase_ms) % 1000U);
    if (first == 0U) { first = 1000U; }
    f->timer_ms_left = first + ((uint32_t)seconds - 1U) * 1000U;
    if (f->timer_first_long) { f->timer_ms_left = (uint32_t)seconds * 1000U + (f->timer_tick_offset_ms % 16U); }
  }
  f->timer_on = true; f->tie = true;
  return 0;
}

static int p_stop_countdown(void *ctx)
{
  FakeRtc *f = ctx;
  if (begin(f) != 0) { return -1; }
  f->n_stop_cd++;
  f->timer_on = false; f->tie = false;
  f->flags = (uint8_t)(f->flags & ~RTC_FLAG_TF);
  return 0;
}

void fake_rtc_init(FakeRtc *f, const DateTime *start)
{
  memset(f, 0, sizeof(*f));
  f->port.ctx = f;
  f->port.get_time = p_get_time;
  f->port.set_time = p_set_time;
  f->port.get_flags = p_get_flags;
  f->port.clear_flags = p_clear_flags;
  f->port.set_alarm = p_set_alarm;
  f->port.disable_alarm = p_disable_alarm;
  f->port.start_countdown = p_start_countdown;
  f->port.stop_countdown = p_stop_countdown;
  if (start != NULL) { fake_rtc_set_now(f, start, 0U); }
}
