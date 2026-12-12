/**
 * @file    test_clock_sim.c
 * @brief   Multi-year sleep/wake simulations of the device on the simulated
 *          RV-3028: every birthday and New Year from 2026 to 2099 must start
 *          exactly once, at 00:00, and never on a wrong day.
 *
 * The device model follows app/hw/app_main.c: wake (button or RTC INT),
 * boot delay, clock_refresh, clock_wake_cause on an RTC wake, silent sleep
 * for false alarms and polls, otherwise awake for a while refreshing once a
 * second (watching clock_event_began), then clock_arm_for_sleep.
 *
 * "Automatic start" = CLOCK_WAKE_EVENT or clock_event_began. A button wake
 * on an event day also plays the show (that is the BTN1 replay path), and
 * counts as "seen" for a start it lands on, but never as automatic.
 */
#include "test.h"
#include "clock.h"
#include "config.h"
#include "fake_rtc.h"
#include "rng.h"

#define MAX_STARTS 200

typedef struct
{
  uint32_t secs;        /* event start, seconds since 2000 */
  EventKind kind;
  int      automatic;   /* automatic starts reported for it */
  bool     seen_by_btn; /* a button wake landed in its first seconds */
  bool     untrusted;   /* the clock was not trusted around it */
} Start;

typedef struct
{
  FakeRtc  f;
  Clock    c;
  uint32_t rng;
  Start    starts[MAX_STARTS];
  int      n_starts;
  int      wrong;        /* automatic starts that matched no event start */
  int      late;         /* automatic starts more than 3 s after the start */
  int      wakes, rtc_wakes, false_alarms, polls, btn_wakes;
  int      bad_false_alarm;
  /* model knobs */
  uint32_t press_every_s;   /* mean time between button presses, 0 = never */
  uint16_t max_latency_ms;  /* random I2C call time 0..this */
  bool     glitches;        /* random 1..2 failed calls before some wakes */
} Sim;

static Sim s;

static void sim_starts(Sim *m, int y0, int y1)
{
  m->n_starts = 0;
  for (int y = y0; y <= y1; y++)
  {
    DateTime ny = { (uint16_t)y, 1, 1, 0, 0, 0 }, bd = { (uint16_t)y, 12, 24, 0, 0, 0 };
    m->starts[m->n_starts].secs = fake_rtc_secs_of(&ny);
    m->starts[m->n_starts].kind = EVENT_NEW_YEAR;
    m->n_starts++;
    m->starts[m->n_starts].secs = fake_rtc_secs_of(&bd);
    m->starts[m->n_starts].kind = EVENT_BIRTHDAY;
    m->n_starts++;
  }
}

static Start *start_for(Sim *m, uint32_t secs)
{
  for (int i = 0; i < m->n_starts; i++)
  {
    if ((secs >= m->starts[i].secs) && (secs <= m->starts[i].secs + 3U)) { return &m->starts[i]; }
  }
  return NULL;
}

static void record_automatic(Sim *m, EventKind k)
{
  Start *st = start_for(m, m->f.secs);
  if (st == NULL)
  {
    DateTime t; fake_rtc_now(&m->f, &t);
    m->wrong++;
    printf("  automatic start %d at %04u-%02u-%02u %02u:%02u:%02u matches no event\n", (int)k,
           t.year, t.month, t.day, t.hour, t.minute, t.second);
    return;
  }
  if (st->kind != k) { m->wrong++; }
  st->automatic++;
}

static void set_latency(Sim *m)
{
  m->f.ms_per_call = (m->max_latency_ms == 0U) ? 0U : (uint16_t)rng_below(&m->rng, m->max_latency_ms + 1U);
  if (m->glitches && (rng_below(&m->rng, 8U) == 0U)) { m->f.fail_next = 1 + (int)rng_below(&m->rng, 2U); }
}

/* Time until the next button press, sometimes aimed at a few seconds
 * around a midnight to stress the edges. */
static uint64_t next_press_ms(Sim *m)
{
  uint64_t gap;
  if (m->press_every_s == 0U) { return UINT64_MAX / 4U; }
  gap = 1000ULL + (uint64_t)rng_below(&m->rng, 2U * m->press_every_s) * 1000ULL + rng_below(&m->rng, 1000U);
  if (rng_below(&m->rng, 4U) == 0U)
  {
    /* land within +-90 s of the next midnight */
    uint32_t to_midnight = 86400U - (m->f.secs % 86400U);
    int32_t off = (int32_t)rng_below(&m->rng, 181U) - 90;
    int64_t t = ((int64_t)to_midnight + off) * 1000LL - (int64_t)m->f.phase_ms + (int64_t)rng_below(&m->rng, 1000U);
    if (t > 0) { gap = (uint64_t)t; }
  }
  return gap;
}

static void sim_run(Sim *m, uint32_t until_secs)
{
  while (m->f.secs < until_secs)
  {
    uint64_t left_ms = ((uint64_t)(until_secs - m->f.secs) + 1U) * 1000U;
    uint64_t press_ms = next_press_ms(m);
    bool rtc = fake_rtc_sleep_until_int(&m->f, (press_ms < left_ms) ? press_ms : left_ms);
    ClockWake cw = CLOCK_WAKE_NONE;
    EventKind k = EVENT_NONE;
    uint32_t awake_s;

    if (!rtc && (press_ms >= left_ms)) { break; }      /* reached the end asleep */
    m->wakes++;
    fake_rtc_advance_ms(&m->f, 20U + rng_below(&m->rng, 600U));    /* boot */
    set_latency(m);
    clock_init(&m->c, &m->f.port);
    (void)clock_refresh(&m->c);

    if (rtc)
    {
      m->rtc_wakes++;
      cw = clock_wake_cause(&m->c, &k);
      if (cw == CLOCK_WAKE_EVENT) { record_automatic(m, k); }
      else if (cw == CLOCK_WAKE_FALSE_ALARM)
      {
        Start *st = start_for(m, m->f.secs);
        m->false_alarms++;
        if ((st != NULL) && clock_is_trusted(&m->c)) { m->bad_false_alarm++; }
      }
      else if (cw == CLOCK_WAKE_POLL) { m->polls++; }
    }
    else
    {
      m->btn_wakes++;
      if (clock_today_event(&m->c) != EVENT_NONE)
      {
        Start *st = start_for(m, m->f.secs);
        if (st != NULL) { st->seen_by_btn = true; }
      }
    }

    /* silent wakes go straight back to sleep (app_main step 3) */
    if (rtc && (cw != CLOCK_WAKE_EVENT)) { awake_s = 0U; }
    else { awake_s = 1U + rng_below(&m->rng, 240U); }

    for (uint32_t i = 0; i < awake_s; i++)
    {
      fake_rtc_advance_ms(&m->f, 950U + rng_below(&m->rng, 100U));
      set_latency(m);
      (void)clock_refresh(&m->c);
      if (clock_event_began(&m->c, &k)) { record_automatic(m, k); }
    }

    set_latency(m);
    (void)clock_arm_for_sleep(&m->c, false);
    m->f.ms_per_call = 0U;
    m->f.fail_next = 0;
  }
}

static void sim_init(Sim *m, const DateTime *t, uint32_t seed)
{
  memset(m, 0, sizeof(*m));
  m->rng = seed;
  fake_rtc_init(&m->f, t);
  clock_init(&m->c, &m->f.port);
  (void)clock_refresh(&m->c);
  (void)clock_arm_for_sleep(&m->c, false);
}

/* Every start in [from, to) must be reported exactly once, unless a button
 * wake landed on it first (then at most once). */
static void check_starts(Sim *m, uint32_t from, uint32_t to)
{
  int checked = 0;
  for (int i = 0; i < m->n_starts; i++)
  {
    Start *st = &m->starts[i];
    if ((st->secs < from) || (st->secs >= to) || st->untrusted) { continue; }
    checked++;
    if (st->seen_by_btn) { CHECK(st->automatic <= 1); }
    else
    {
      if (st->automatic != 1)
      {
        DateTime t; fake_rtc_date_of(st->secs, &t);
        printf("  start %04u-%02u-%02u reported %d times\n", t.year, t.month, t.day, st->automatic);
      }
      CHECK_EQ_INT(1, st->automatic);
    }
  }
  CHECK(checked > 0);
  CHECK_EQ_INT(0, m->wrong);
  CHECK_EQ_INT(0, m->bad_false_alarm);
}

TEST(clock_sim_alarm_only_2026_to_2099)
{
  DateTime t0 = { 2026, 12, 12, 14, 0, 0 }, end = { 2099, 12, 31, 12, 0, 0 };
  sim_init(&s, &t0, 1U);
  sim_starts(&s, 2026, 2099);
  sim_run(&s, fake_rtc_secs_of(&end));
  check_starts(&s, fake_rtc_secs_of(&t0), fake_rtc_secs_of(&end));
  /* 11 monthly false alarms a year for the birthday, none for New Year */
  CHECK_EQ_INT(73 * 11, s.false_alarms);
  CHECK_EQ_INT(73 * 2 + 1, s.rtc_wakes - s.false_alarms);
  CHECK_EQ_INT(0, s.btn_wakes);
  CHECK_EQ_INT(0, s.polls);
  printf("  alarm only: %d wakes, %d false alarms\n", s.wakes, s.false_alarms);
}

TEST(clock_sim_random_presses_latency_and_glitches_2026_to_2099)
{
  static const uint32_t seeds[] = { 2U, 77U, 31337U };
  for (unsigned i = 0; i < sizeof(seeds) / sizeof(seeds[0]); i++)
  {
    DateTime t0 = { 2026, 12, 12, 14, 0, 0 }, end = { 2099, 12, 31, 12, 0, 0 };
    sim_init(&s, &t0, seeds[i]);
    s.press_every_s = 3U * 86400U;
    s.max_latency_ms = 120U;
    s.glitches = true;
    sim_starts(&s, 2026, 2099);
    sim_run(&s, fake_rtc_secs_of(&end));
    check_starts(&s, fake_rtc_secs_of(&t0), fake_rtc_secs_of(&end));
    printf("  seed %u: %d wakes (%d button, %d rtc, %d false alarms)\n", (unsigned)seeds[i],
           s.wakes, s.btn_wakes, s.rtc_wakes, s.false_alarms);
  }
}

TEST(clock_sim_presses_every_few_minutes_around_events)
{
  /* Very busy weeks around each event in a few years. */
  for (int y = 2026; y <= 2032; y++)
  {
    DateTime t0 = { (uint16_t)y, 12, 20, 0, 0, 0 }, end = { (uint16_t)(y + 1), 1, 4, 0, 0, 0 };
    sim_init(&s, &t0, (uint32_t)y);
    s.press_every_s = 300U;
    s.max_latency_ms = 250U;
    s.glitches = true;
    sim_starts(&s, y, y + 1);
    sim_run(&s, fake_rtc_secs_of(&end));
    check_starts(&s, fake_rtc_secs_of(&t0), fake_rtc_secs_of(&end));
  }
}

TEST(clock_sim_power_loss_and_reset)
{
  /* Power lost mid-2028; the clock is wrong (2000) until someone sets it
   * months later. No start may be reported while it is wrong, and every
   * start after the fix is reported exactly once. */
  DateTime t0 = { 2027, 3, 1, 9, 0, 0 }, loss = { 2028, 6, 1, 12, 0, 0 }, fix = { 2029, 2, 10, 10, 0, 0 };
  DateTime end = { 2034, 1, 2, 0, 0, 0 };
  uint32_t loss_s = fake_rtc_secs_of(&loss), fix_s = fake_rtc_secs_of(&fix);
  sim_init(&s, &t0, 99U);
  s.press_every_s = 5U * 86400U;
  sim_starts(&s, 2027, 2034);
  sim_run(&s, loss_s);
  {
    uint32_t true_now = s.f.secs;
    int before_wrong = s.wrong;
    fake_rtc_power_loss(&s.f);
    /* run the device on the wrong clock until the true time reaches `fix` */
    while (true_now + (uint32_t)(s.f.secs) < fix_s)
    {
      uint32_t from = s.f.secs;
      sim_run(&s, s.f.secs + 7U * 86400U);
      (void)from;
      if (s.f.secs > 4000000000U) { break; }
    }
    CHECK_EQ_INT(before_wrong, s.wrong);
    for (int i = 0; i < s.n_starts; i++)
    {
      if ((s.starts[i].secs >= loss_s) && (s.starts[i].secs < fix_s))
      {
        CHECK_EQ_INT(0, s.starts[i].automatic);
        s.starts[i].untrusted = true;
      }
    }
    /* with PORF set nothing is armed: no RTC wakes on the wrong clock */
    CHECK(!s.f.alarm_on);
    /* someone sets the right time */
    {
      DateTime now;
      Clock c2;
      fake_rtc_date_of(true_now + s.f.secs, &now);
      clock_init(&c2, &s.f.port);
      CHECK_EQ_INT(CLOCK_OK, clock_set(&c2, &now));
      CHECK_EQ_INT(0, s.f.flags & RTC_FLAG_PORF);
      (void)clock_arm_for_sleep(&c2, false);
    }
    sim_run(&s, fake_rtc_secs_of(&end));
    check_starts(&s, fake_rtc_secs_of(&t0), fake_rtc_secs_of(&end));
  }
}

TEST(clock_sim_dead_bus_never_celebrates_on_a_wrong_day)
{
  DateTime t0 = { 2026, 12, 20, 9, 0, 0 }, end = { 2027, 2, 1, 0, 0, 0 };
  sim_init(&s, &t0, 5U);
  s.press_every_s = 3600U;
  sim_starts(&s, 2026, 2027);
  s.f.dead = true;                       /* RTC never answers again */
  sim_run(&s, fake_rtc_secs_of(&end));
  CHECK_EQ_INT(0, s.wrong);
  for (int i = 0; i < s.n_starts; i++)
  {
    /* the alarm armed before the bus died still wakes us for Dec 24, but
     * an unreadable clock is never trusted, so nothing is reported */
    CHECK_EQ_INT(0, s.starts[i].automatic);
  }
}

TEST(clock_sim_empty_battery_polls_every_minute)
{
  DateTime t0 = { 2026, 12, 23, 22, 0, 0 };
  uint32_t last = 0U;
  int polls = 0, events = 0;
  fake_rtc_init(&s.f, &t0);
  clock_init(&s.c, &s.f.port);
  (void)clock_refresh(&s.c);
  (void)clock_arm_for_sleep(&s.c, true);
  for (int i = 0; i < 6 * 60; i++)                       /* 6 hours across midnight */
  {
    EventKind k;
    ClockWake w;
    REQUIRE(fake_rtc_sleep_until_int(&s.f, 3600000U));
    fake_rtc_advance_ms(&s.f, 200U);
    clock_init(&s.c, &s.f.port);
    (void)clock_refresh(&s.c);
    w = clock_wake_cause(&s.c, &k);
    if ((last != 0U) && (w == CLOCK_WAKE_POLL)) { CHECK(s.f.secs - last >= 59U && s.f.secs - last <= 62U); }
    last = s.f.secs;
    if (w == CLOCK_WAKE_POLL) { polls++; }
    else if (w == CLOCK_WAKE_EVENT) { events++; CHECK_EQ_INT(EVENT_BIRTHDAY, k); }
    else { CHECK(w == CLOCK_WAKE_FALSE_ALARM); }
    CHECK(!fake_rtc_int_low(&s.f));
    (void)clock_arm_for_sleep(&s.c, true);              /* still empty, no USB */
  }
  CHECK(polls >= 6 * 60 - 3);
  CHECK(events <= 2);   /* app_main ignores these at 0 %, but they are on the right day */
}

TEST(clock_sim_presses_around_events_with_the_manual_countdown_timing)
{
  /* Same as above with the countdown's first period as the application
   * manual gives it (n s .. n s + 15.6 ms). */
  for (int y = 2026; y <= 2032; y++)
  {
    DateTime t0 = { (uint16_t)y, 12, 20, 0, 0, 0 }, end = { (uint16_t)(y + 1), 1, 4, 0, 0, 0 };
    sim_init(&s, &t0, (uint32_t)y * 7U);
    s.f.timer_first_long = true;
    s.f.timer_tick_offset_ms = (uint16_t)(y % 16);
    s.press_every_s = 300U;
    s.max_latency_ms = 250U;
    s.glitches = true;
    sim_starts(&s, y, y + 1);
    sim_run(&s, fake_rtc_secs_of(&end));
    check_starts(&s, fake_rtc_secs_of(&t0), fake_rtc_secs_of(&end));
  }
}
