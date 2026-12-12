/**
 * @file    clock.c
 * @brief   See clock.h. The trusted view of the RV-3028.
 *
 * Every RTC call is tried up to CLOCK_TRIES times, so one I2C glitch does
 * not flash the clock error screen or drop an alarm.
 */
#include "clock.h"
#include "config.h"

#define CLOCK_TRIES 3

static const DateTime k_epoch = { 2000U, 1U, 1U, 0U, 0U, 0U };

/* ------------------------------------------------------------ port calls with retry */
static int rtc_get_time(const RtcPort *p, DateTime *t)
{
  int st = -1;
  for (int i = 0; (i < CLOCK_TRIES) && (st != 0); i++) { st = p->get_time(p->ctx, t); }
  return st;
}

static int rtc_get_flags(const RtcPort *p, uint8_t *f)
{
  int st = -1;
  for (int i = 0; (i < CLOCK_TRIES) && (st != 0); i++) { st = p->get_flags(p->ctx, f); }
  return st;
}

static int rtc_clear_flags(const RtcPort *p, uint8_t f)
{
  int st = -1;
  for (int i = 0; (i < CLOCK_TRIES) && (st != 0); i++) { st = p->clear_flags(p->ctx, f); }
  return st;
}

static int rtc_set_time(const RtcPort *p, const DateTime *t)
{
  int st = -1;
  for (int i = 0; (i < CLOCK_TRIES) && (st != 0); i++) { st = p->set_time(p->ctx, t); }
  return st;
}

static int rtc_set_alarm(const RtcPort *p, const AlarmPlan *a)
{
  int st = -1;
  for (int i = 0; (i < CLOCK_TRIES) && (st != 0); i++) { st = p->set_alarm(p->ctx, a); }
  return st;
}

static int rtc_disable_alarm(const RtcPort *p)
{
  int st = -1;
  for (int i = 0; (i < CLOCK_TRIES) && (st != 0); i++) { st = p->disable_alarm(p->ctx); }
  return st;
}

static int rtc_start_countdown(const RtcPort *p, uint16_t s)
{
  int st = -1;
  for (int i = 0; (i < CLOCK_TRIES) && (st != 0); i++) { st = p->start_countdown(p->ctx, s); }
  return st;
}

static int rtc_stop_countdown(const RtcPort *p)
{
  int st = -1;
  for (int i = 0; (i < CLOCK_TRIES) && (st != 0); i++) { st = p->stop_countdown(p->ctx); }
  return st;
}

/* ------------------------------------------------------------ read and validate */
void clock_init(Clock *c, const RtcPort *rtc)
{
  c->rtc = rtc;
  c->now = k_epoch;
  c->status = CLOCK_ERR_BUS;
  c->prev = k_epoch;
  c->have_prev = false;
  c->began = EVENT_NONE;
}

ClockStatus clock_refresh(Clock *c)
{
  uint8_t flags = 0U;
  DateTime t;
  ClockStatus st;

  if ((rtc_get_flags(c->rtc, &flags) != 0) || (rtc_get_time(c->rtc, &t) != 0))
  {
    st = CLOCK_ERR_BUS;
  }
  else
  {
    if (dt_is_valid(&t)) { c->now = t; }
    if ((flags & RTC_FLAG_PORF) != 0U)   { st = CLOCK_ERR_POWER_LOST; }
    else if (!dt_is_valid(&t))           { st = CLOCK_ERR_INVALID; }
    else if (!cal_time_is_sane(&t))      { st = CLOCK_ERR_NOT_SANE; }
    else                                 { st = CLOCK_OK; }
  }
  c->status = st;

  if (st != CLOCK_OK)
  {
    c->have_prev = false;     /* no continuity across an untrusted read */
    return st;
  }

  if (c->have_prev)
  {
    DateTime start;
    EventKind k;
    /* An event start in (prev, now], and now still on that event's day. */
    if (cal_next_event(&c->prev, &start, &k) && (dt_compare(&start, &t) <= 0) &&
        (cal_event_today(&t) == k))
    {
      c->began = k;
    }
  }
  c->prev = t;
  c->have_prev = true;
  return st;
}

ClockStatus     clock_status(const Clock *c)     { return c->status; }
bool            clock_is_trusted(const Clock *c) { return c->status == CLOCK_OK; }
const DateTime *clock_now(const Clock *c)        { return &c->now; }

bool clock_event_began(Clock *c, EventKind *kind)
{
  if (c->began == EVENT_NONE) { return false; }
  if (kind != 0) { *kind = c->began; }
  c->began = EVENT_NONE;
  return true;
}

EventKind clock_today_event(const Clock *c)
{
  return clock_is_trusted(c) ? cal_event_today(&c->now) : EVENT_NONE;
}

bool clock_age(const Clock *c, uint8_t *age)
{
  return clock_is_trusted(c) && cal_age(&c->now, age);
}

/* ------------------------------------------------------------ wake cause */
ClockWake clock_wake_cause(Clock *c, EventKind *event)
{
  uint8_t flags = 0U, fired;
  EventKind k = EVENT_NONE;

  *event = EVENT_NONE;
  if (rtc_get_flags(c->rtc, &flags) != 0) { return CLOCK_WAKE_NONE; }
  fired = (uint8_t)(flags & (RTC_FLAG_AF | RTC_FLAG_TF));
  if (fired == 0U) { return CLOCK_WAKE_FALSE_ALARM; }
  (void)rtc_clear_flags(c->rtc, fired);      /* release INT */

  if (clock_is_trusted(c) && cal_alarm_wake_is_real(&c->now, CFG_EVENT_WAKE_GRACE_S, &k))
  {
    *event = k;
    return CLOCK_WAKE_EVENT;
  }
  return ((fired & RTC_FLAG_TF) != 0U) ? CLOCK_WAKE_POLL : CLOCK_WAKE_FALSE_ALARM;
}

bool clock_rtc_fired(Clock *c)
{
  uint8_t flags = 0U;
  if (rtc_get_flags(c->rtc, &flags) != 0) { return false; }
  return (flags & (RTC_FLAG_AF | RTC_FLAG_TF)) != 0U;
}

/* ------------------------------------------------------------ arming */
/* Arms the RTC for the trusted time c->now. `poll` keeps the USB poll
 * countdown going (battery empty); `poll` false stops it unless the near
 * event needs the countdown itself. */
static int arm(Clock *c, bool poll, bool touch_countdown)
{
  const RtcPort *p = c->rtc;
  DateTime start, after;
  EventKind k;
  int rc = 0;
  bool countdown_used = false;

  if (!clock_is_trusted(c) || !cal_next_event(&c->now, &start, &k))
  {
    if (rtc_disable_alarm(p) != 0) { rc = -1; }
  }
  else
  {
    uint32_t s_now = 0U, s_start = 0U, delta;
    (void)dt_to_seconds(&c->now, &s_now);
    (void)dt_to_seconds(&start, &s_start);
    delta = s_start - s_now;                       /* > 0: start is strictly after now */

    if (touch_countdown && !poll && (delta <= CFG_EVENT_NEAR_S))
    {
      /* Countdown N fires no earlier than N-1 s after it starts (the chip:
       * N .. N + 15.6 ms), and the true time is at most `delta` s before the
       * start: N = delta + 1 is never early. */
      if (rtc_start_countdown(p, (uint16_t)(delta + 1U)) != 0) { rc = -1; }
      countdown_used = true;
      if (cal_next_event(&start, &after, &k))
      {
        AlarmPlan a = cal_alarm_plan(&after);
        if (rtc_set_alarm(p, &a) != 0) { rc = -1; }
      }
      else if (rtc_disable_alarm(p) != 0) { rc = -1; }
    }
    else
    {
      AlarmPlan a = cal_alarm_plan(&start);
      if (rtc_set_alarm(p, &a) != 0) { rc = -1; }
    }
  }

  if (touch_countdown && !countdown_used)
  {
    if (poll) { if (rtc_start_countdown(p, (uint16_t)CFG_EMPTY_POLL_S) != 0) { rc = -1; } }
    else      { if (rtc_stop_countdown(p) != 0) { rc = -1; } }
  }
  return rc;
}

int clock_arm_for_sleep(Clock *c, bool battery_empty)
{
  int rc = 0;
  EventKind k;
  (void)clock_refresh(c);
  if (rtc_clear_flags(c->rtc, RTC_FLAG_AF | RTC_FLAG_TF) != 0) { rc = -1; }
  if (arm(c, battery_empty, true) != 0) { rc = -1; }
  /* An event began after the app's last look (midnight passed while we were
   * on our way to sleep): wake again at once, so the RTC wake reports it as
   * CLOCK_WAKE_EVENT. Countdown 1 fires within a second. */
  if (clock_event_began(c, &k) && !battery_empty && clock_is_trusted(c))
  {
    if (rtc_start_countdown(c->rtc, 1U) != 0) { rc = -1; }
  }
  return rc;
}

/* ------------------------------------------------------------ set / adjust */
ClockStatus clock_set(Clock *c, const DateTime *t)
{
  if (!dt_is_valid(t))      { return CLOCK_ERR_INVALID; }
  if (!cal_time_is_sane(t)) { return CLOCK_ERR_NOT_SANE; }

  if (rtc_set_time(c->rtc, t) != 0)
  {
    c->status = CLOCK_ERR_BUS;
    c->have_prev = false;
    return CLOCK_ERR_BUS;
  }
  (void)rtc_clear_flags(c->rtc, RTC_FLAG_PORF | RTC_FLAG_AF);
  c->have_prev = false;                      /* the jump itself is not a "began" */
  c->began = EVENT_NONE;
  (void)clock_refresh(c);
  if (clock_is_trusted(c)) { (void)arm(c, false, false); }
  return c->status;
}

ClockStatus clock_adjust_minutes(Clock *c, int16_t minutes)
{
  ClockStatus st = clock_refresh(c);
  DateTime t;
  if (st != CLOCK_OK) { return st; }
  t = c->now;
  if (!dt_add_seconds(&t, (int32_t)minutes * 60) || !cal_time_is_sane(&t)) { return CLOCK_ERR_NOT_SANE; }
  return clock_set(c, &t);
}
