/**
 * @file    test_clock.c
 * @brief   Clock tests against the simulated RV-3028 (fake_rtc.c).
 */
#include "test.h"
#include "clock.h"
#include "config.h"
#include "fake_rtc.h"

static DateTime mk(int y, int mo, int d, int h, int mi, int s)
{
  DateTime t;
  t.year = (uint16_t)y; t.month = (uint8_t)mo; t.day = (uint8_t)d;
  t.hour = (uint8_t)h; t.minute = (uint8_t)mi; t.second = (uint8_t)s;
  return t;
}

static bool same(const DateTime *a, const DateTime *b) { return dt_compare(a, b) == 0; }

static FakeRtc f;
static Clock   c;

static void boot(const DateTime *t)
{
  fake_rtc_init(&f, t);
  clock_init(&c, &f.port);
}

/* ------------------------------------------------------------ refresh */
TEST(clock_init_is_untrusted_until_refresh)
{
  DateTime t = mk(2026, 12, 24, 10, 0, 0);
  boot(&t);
  CHECK(!clock_is_trusted(&c));
  CHECK_EQ_INT(EVENT_NONE, clock_today_event(&c));
  CHECK_EQ_INT(CLOCK_OK, clock_refresh(&c));
  CHECK(clock_is_trusted(&c));
  CHECK(same(clock_now(&c), &t));
  CHECK_EQ_INT(EVENT_BIRTHDAY, clock_today_event(&c));
}

TEST(clock_refresh_statuses)
{
  DateTime t = mk(2026, 12, 12, 12, 0, 0);
  uint8_t age = 99U;
  boot(&t);
  CHECK_EQ_INT(CLOCK_OK, clock_refresh(&c));            /* Dec 12 2026: age 21 but a real date */
  CHECK(!clock_age(&c, &age)); CHECK_EQ_INT(99, age);

  t = mk(2025, 12, 24, 0, 0, 0); fake_rtc_set_now(&f, &t, 0U);
  CHECK_EQ_INT(CLOCK_ERR_NOT_SANE, clock_refresh(&c));
  CHECK(!clock_is_trusted(&c));
  CHECK_EQ_INT(EVENT_NONE, clock_today_event(&c));
  CHECK(!clock_age(&c, &age));

  f.raw_on = true; f.raw = mk(2026, 13, 1, 0, 0, 0);
  CHECK_EQ_INT(CLOCK_ERR_INVALID, clock_refresh(&c));
  f.raw = mk(2026, 2, 29, 0, 0, 0);
  CHECK_EQ_INT(CLOCK_ERR_INVALID, clock_refresh(&c));
  f.raw = mk(2026, 1, 1, 0, 0, 60);
  CHECK_EQ_INT(CLOCK_ERR_INVALID, clock_refresh(&c));
  f.raw_on = false;

  t = mk(2026, 12, 24, 0, 0, 5); fake_rtc_set_now(&f, &t, 0U);
  CHECK_EQ_INT(CLOCK_OK, clock_refresh(&c));
  CHECK(clock_age(&c, &age)); CHECK_EQ_INT(22, age);
}

TEST(clock_power_loss_is_never_trusted)
{
  DateTime t = mk(2026, 12, 24, 0, 0, 0);
  boot(&t);
  CHECK_EQ_INT(CLOCK_OK, clock_refresh(&c));
  fake_rtc_power_loss(&f);
  CHECK_EQ_INT(CLOCK_ERR_POWER_LOST, clock_refresh(&c));
  /* Even if the registers somehow still showed a good date, PORF wins. */
  fake_rtc_set_now(&f, &t, 0U);
  CHECK_EQ_INT(CLOCK_ERR_POWER_LOST, clock_refresh(&c));
  CHECK(!clock_is_trusted(&c));
  CHECK_EQ_INT(EVENT_NONE, clock_today_event(&c));
}

TEST(clock_bus_errors_retry_then_fail)
{
  DateTime t = mk(2027, 3, 3, 3, 3, 3);
  boot(&t);
  f.fail_next = 2;                                      /* glitches are retried */
  CHECK_EQ_INT(CLOCK_OK, clock_refresh(&c));
  f.dead = true;
  CHECK_EQ_INT(CLOCK_ERR_BUS, clock_refresh(&c));
  CHECK(!clock_is_trusted(&c));
  {
    EventKind k = EVENT_BIRTHDAY;
    CHECK_EQ_INT(CLOCK_WAKE_NONE, clock_wake_cause(&c, &k));
    CHECK_EQ_INT(EVENT_NONE, k);
  }
  CHECK(clock_arm_for_sleep(&c, false) < 0);
  f.dead = false;
  CHECK_EQ_INT(CLOCK_OK, clock_refresh(&c));
}

/* ------------------------------------------------------------ arming */
TEST(clock_arm_trusted_sets_the_next_event)
{
  DateTime t = mk(2026, 12, 12, 21, 0, 0);
  boot(&t);
  (void)clock_refresh(&c);
  CHECK_EQ_INT(0, clock_arm_for_sleep(&c, false));
  CHECK(f.alarm_on && f.aie);
  CHECK_EQ_INT(24, f.alarm.date); CHECK_EQ_INT(0, f.alarm.hour); CHECK_EQ_INT(0, f.alarm.minute);
  CHECK(!f.timer_on);

  t = mk(2026, 12, 24, 0, 2, 0); fake_rtc_set_now(&f, &t, 0U);
  (void)clock_refresh(&c);
  CHECK_EQ_INT(0, clock_arm_for_sleep(&c, false));
  CHECK_EQ_INT(1, f.alarm.date);                        /* New Year next */
}

TEST(clock_arm_untrusted_disables_the_alarm)
{
  DateTime t = mk(2026, 12, 12, 21, 0, 0);
  boot(&t);
  (void)clock_refresh(&c);
  CHECK_EQ_INT(0, clock_arm_for_sleep(&c, false));
  CHECK(f.alarm_on);
  fake_rtc_power_loss(&f);
  f.alarm_on = true; f.aie = true;                      /* pretend it survived */
  CHECK_EQ_INT(0, clock_arm_for_sleep(&c, false));
  CHECK(!f.alarm_on && !f.aie);
  CHECK(!f.timer_on);
  CHECK_EQ_INT(0, clock_arm_for_sleep(&c, true));       /* the USB poll still works */
  CHECK(!f.alarm_on);
  CHECK(f.timer_on && f.tie);
  CHECK(f.timer_ms_left > (CFG_EMPTY_POLL_S - 1U) * 1000U && f.timer_ms_left <= CFG_EMPTY_POLL_S * 1000U);
}

TEST(clock_arm_releases_int_and_stops_stale_countdown)
{
  DateTime t = mk(2027, 5, 5, 5, 5, 5);
  boot(&t);
  (void)clock_refresh(&c);
  CHECK_EQ_INT(0, clock_arm_for_sleep(&c, true));
  CHECK(f.timer_on);
  f.flags |= RTC_FLAG_AF | RTC_FLAG_TF;
  CHECK_EQ_INT(0, clock_arm_for_sleep(&c, false));
  CHECK(!f.timer_on);
  CHECK(!fake_rtc_int_low(&f));
  CHECK_EQ_INT(0, f.flags & (RTC_FLAG_AF | RTC_FLAG_TF));
}

TEST(clock_arm_at_end_of_range)
{
  DateTime t = mk(2099, 12, 24, 0, 5, 0);
  boot(&t);
  (void)clock_refresh(&c);
  CHECK_EQ_INT(0, clock_arm_for_sleep(&c, false));
  CHECK(!f.alarm_on);                                   /* nothing left before 2100 */
}

/* ------------------------------------------------------------ wake causes */
static ClockWake sleep_and_wake(EventKind *k)
{
  CHECK(fake_rtc_sleep_until_int(&f, 400ULL * 86400ULL * 1000ULL));
  fake_rtc_advance_ms(&f, 300U);                        /* boot */
  clock_init(&c, &f.port);
  (void)clock_refresh(&c);
  return clock_wake_cause(&c, k);
}

TEST(clock_monthly_false_alarm_then_real_birthday)
{
  DateTime t = mk(2027, 1, 2, 10, 0, 0);
  EventKind k;
  int false_alarms = 0;
  boot(&t);
  (void)clock_refresh(&c);
  REQUIRE(clock_arm_for_sleep(&c, false) == 0);
  for (;;)
  {
    ClockWake w = sleep_and_wake(&k);
    DateTime now = *clock_now(&c);
    CHECK_EQ_INT(24, now.day);
    CHECK_EQ_INT(0, now.hour); CHECK_EQ_INT(0, now.minute);
    CHECK(!fake_rtc_int_low(&f));                       /* flags cleared */
    if (w == CLOCK_WAKE_EVENT)
    {
      CHECK_EQ_INT(EVENT_BIRTHDAY, k);
      CHECK_EQ_INT(12, now.month);
      CHECK_EQ_INT(2027, now.year);
      break;
    }
    CHECK_EQ_INT(CLOCK_WAKE_FALSE_ALARM, w);
    CHECK_EQ_INT(EVENT_NONE, k);
    false_alarms++;
    REQUIRE(false_alarms <= 11);
    REQUIRE(clock_arm_for_sleep(&c, false) == 0);
  }
  CHECK_EQ_INT(11, false_alarms);                      /* Jan 24 .. Nov 24 */
  REQUIRE(clock_arm_for_sleep(&c, false) == 0);
  CHECK_EQ_INT(CLOCK_WAKE_EVENT, sleep_and_wake(&k));  /* no false alarm in December */
  CHECK_EQ_INT(EVENT_NEW_YEAR, k);
  CHECK_EQ_INT(2028, clock_now(&c)->year);
  CHECK_EQ_INT(1, clock_now(&c)->month);
}

TEST(clock_poll_countdown_wake)
{
  DateTime t = mk(2027, 6, 1, 10, 0, 0);
  EventKind k;
  boot(&t);
  (void)clock_refresh(&c);
  REQUIRE(clock_arm_for_sleep(&c, true) == 0);
  CHECK(fake_rtc_sleep_until_int(&f, 61000U));
  CHECK(f.elapsed_ms > 59000U && f.elapsed_ms <= 60000U + 100U);
  fake_rtc_advance_ms(&f, 300U);
  clock_init(&c, &f.port);
  (void)clock_refresh(&c);
  CHECK_EQ_INT(CLOCK_WAKE_POLL, clock_wake_cause(&c, &k));
  CHECK_EQ_INT(EVENT_NONE, k);
  CHECK(!fake_rtc_int_low(&f));
}

TEST(clock_wake_without_flags_is_a_false_alarm)
{
  DateTime t = mk(2027, 6, 1, 10, 0, 0);
  EventKind k;
  boot(&t);
  (void)clock_refresh(&c);
  CHECK_EQ_INT(CLOCK_WAKE_FALSE_ALARM, clock_wake_cause(&c, &k));
}

TEST(clock_untrusted_alarm_wake_is_never_an_event)
{
  DateTime t = mk(2025, 12, 24, 0, 0, 1);               /* wrong year */
  EventKind k;
  boot(&t);
  (void)clock_refresh(&c);
  f.flags |= RTC_FLAG_AF;
  CHECK_EQ_INT(CLOCK_WAKE_FALSE_ALARM, clock_wake_cause(&c, &k));
  CHECK_EQ_INT(EVENT_NONE, k);
  t = mk(2026, 12, 24, 0, 0, 1);
  fake_rtc_set_now(&f, &t, 0U);
  f.flags = RTC_FLAG_PORF | RTC_FLAG_AF;
  (void)clock_refresh(&c);
  CHECK_EQ_INT(CLOCK_WAKE_FALSE_ALARM, clock_wake_cause(&c, &k));
  f.flags = RTC_FLAG_PORF | RTC_FLAG_TF;
  CHECK_EQ_INT(CLOCK_WAKE_POLL, clock_wake_cause(&c, &k));
}

TEST(clock_late_alarm_wake_outside_grace_is_not_an_event)
{
  DateTime t = mk(2026, 12, 24, 0, 2, 0);
  EventKind k;
  boot(&t);
  (void)clock_refresh(&c);
  f.flags |= RTC_FLAG_AF;
  CHECK_EQ_INT(CLOCK_WAKE_FALSE_ALARM, clock_wake_cause(&c, &k));
  t = mk(2026, 12, 24, 0, 1, 59);
  fake_rtc_set_now(&f, &t, 0U);
  (void)clock_refresh(&c);
  f.flags |= RTC_FLAG_AF;
  CHECK_EQ_INT(CLOCK_WAKE_EVENT, clock_wake_cause(&c, &k));
}

/* ------------------------------------------------------------ the race */
/* Going to sleep in the last seconds before midnight, with slow I2C and any
 * sub-second phase: the event must still wake us, once, right after 00:00. */
TEST(clock_sleeping_just_before_midnight_never_misses)
{
  static const uint16_t latency[] = { 0U, 1U, 7U, 50U, 180U };
  static const uint16_t tick_offset[] = { 0U, 1U, 500U, 999U };
  int cases = 0;
  for (unsigned ti = 0; ti < sizeof(tick_offset) / sizeof(tick_offset[0]); ti++)
  for (unsigned li = 0; li < sizeof(latency) / sizeof(latency[0]); li++)
  {
    for (int before = 1; before <= 70; before++)
    {
      for (uint16_t phase = 0U; phase < 1000U; phase = (uint16_t)(phase + 125U))
      {
        DateTime t = mk(2030, 12, 24, 0, 0, 0), now;
        EventKind k = EVENT_NONE;
        ClockWake w;
        REQUIRE(dt_add_seconds(&t, -before));
        boot(&t);
        f.phase_ms = phase;
        f.timer_tick_offset_ms = tick_offset[ti];
        f.ms_per_call = latency[li];
        (void)clock_refresh(&c);
        REQUIRE(clock_is_trusted(&c));
        if (clock_today_event(&c) == EVENT_BIRTHDAY) { cases++; continue; }  /* woke after 00:00: BTN1 path */
        REQUIRE(clock_arm_for_sleep(&c, false) == 0);
        f.ms_per_call = 0U;
        REQUIRE(fake_rtc_sleep_until_int(&f, 120000U));
        fake_rtc_now(&f, &now);
        CHECK_EQ_INT(24, now.day); CHECK_EQ_INT(0, now.hour); CHECK_EQ_INT(0, now.minute);
        CHECK(now.second <= 2U);
        fake_rtc_advance_ms(&f, 300U);
        clock_init(&c, &f.port);
        (void)clock_refresh(&c);
        w = clock_wake_cause(&c, &k);
        CHECK_EQ_INT(CLOCK_WAKE_EVENT, w);
        CHECK_EQ_INT(EVENT_BIRTHDAY, k);
        /* and the next sleep goes straight to New Year, no second birthday */
        REQUIRE(clock_arm_for_sleep(&c, false) == 0);
        REQUIRE(fake_rtc_sleep_until_int(&f, 30ULL * 86400ULL * 1000ULL));
        fake_rtc_now(&f, &now);
        CHECK_EQ_INT(2031, now.year); CHECK_EQ_INT(1, now.month); CHECK_EQ_INT(1, now.day);
        CHECK_EQ_INT(0, now.hour); CHECK_EQ_INT(0, now.minute);
        cases++;
      }
    }
  }
  CHECK_EQ_INT(4 * 5 * 70 * 8, cases);
}

/* ------------------------------------------------------------ awake at midnight */
TEST(clock_event_began_once_when_awake_across_midnight)
{
  DateTime t = mk(2026, 12, 31, 23, 59, 50);
  EventKind k = EVENT_NONE;
  int began = 0;
  boot(&t);
  (void)clock_refresh(&c);
  CHECK(!clock_event_began(&c, &k));
  for (int i = 0; i < 40; i++)
  {
    fake_rtc_advance_ms(&f, 1000U);
    (void)clock_refresh(&c);
    if (clock_event_began(&c, &k))
    {
      began++;
      CHECK_EQ_INT(EVENT_NEW_YEAR, k);
      CHECK_EQ_INT(2027, clock_now(&c)->year);
      CHECK_EQ_INT(0, clock_now(&c)->second);
    }
  }
  CHECK_EQ_INT(1, began);
}

TEST(clock_event_began_not_after_an_rtc_event_wake)
{
  DateTime t = mk(2026, 12, 24, 0, 0, 0);
  EventKind k;
  boot(&t);
  (void)clock_refresh(&c);
  f.flags |= RTC_FLAG_AF;
  CHECK_EQ_INT(CLOCK_WAKE_EVENT, clock_wake_cause(&c, &k));
  for (int i = 0; i < 120; i++)
  {
    fake_rtc_advance_ms(&f, 1000U);
    (void)clock_refresh(&c);
    CHECK(!clock_event_began(&c, &k));
  }
}

TEST(clock_event_began_not_across_an_untrusted_gap)
{
  DateTime t = mk(2026, 12, 23, 23, 59, 58);
  EventKind k;
  boot(&t);
  (void)clock_refresh(&c);
  f.dead = true;
  fake_rtc_advance_ms(&f, 1000U); (void)clock_refresh(&c);
  fake_rtc_advance_ms(&f, 1000U); (void)clock_refresh(&c);
  f.dead = false;
  fake_rtc_advance_ms(&f, 1000U);
  CHECK_EQ_INT(CLOCK_OK, clock_refresh(&c));
  /* We cannot tell when the bus came back; a missed start is safer than a
   * start reported for the wrong reason. The BTN1-on-event-day path still
   * plays the show. */
  CHECK(!clock_event_began(&c, &k));
}

/* ------------------------------------------------------------ set / adjust */
TEST(clock_set_validates_and_applies)
{
  DateTime t = mk(2000, 1, 1, 0, 0, 0), bad, good = mk(2026, 12, 12, 15, 30, 7);
  boot(&t);
  fake_rtc_power_loss(&f);
  CHECK_EQ_INT(CLOCK_ERR_POWER_LOST, clock_refresh(&c));

  bad = mk(2026, 2, 29, 0, 0, 0);
  CHECK_EQ_INT(CLOCK_ERR_INVALID, clock_set(&c, &bad));
  bad = mk(2025, 6, 1, 0, 0, 0);
  CHECK_EQ_INT(CLOCK_ERR_NOT_SANE, clock_set(&c, &bad));
  CHECK_EQ_INT(0, f.n_set_time);
  CHECK_EQ_INT(CLOCK_ERR_POWER_LOST, clock_status(&c));

  CHECK_EQ_INT(CLOCK_OK, clock_set(&c, &good));
  CHECK_EQ_INT(1, f.n_set_time);
  CHECK_EQ_INT(0, f.flags & RTC_FLAG_PORF);
  CHECK(clock_is_trusted(&c));
  CHECK(same(clock_now(&c), &good));
  CHECK(f.alarm_on); CHECK_EQ_INT(24, f.alarm.date);

  f.dead = true;
  CHECK_EQ_INT(CLOCK_ERR_BUS, clock_set(&c, &good));
  CHECK(!clock_is_trusted(&c));
}

TEST(clock_set_does_not_report_a_began_for_the_jump)
{
  DateTime t = mk(2026, 12, 23, 10, 0, 0), to = mk(2026, 12, 24, 0, 0, 30);
  EventKind k;
  boot(&t);
  (void)clock_refresh(&c);
  CHECK_EQ_INT(CLOCK_OK, clock_set(&c, &to));
  fake_rtc_advance_ms(&f, 1000U);
  (void)clock_refresh(&c);
  CHECK(!clock_event_began(&c, &k));
  CHECK_EQ_INT(EVENT_BIRTHDAY, clock_today_event(&c));   /* a BTN1 wake would still play it */
}

TEST(clock_set_just_before_midnight_reports_the_start)
{
  DateTime t = mk(2026, 12, 12, 10, 0, 0), to = mk(2026, 12, 23, 23, 59, 57);
  EventKind k;
  int n = 0;
  boot(&t);
  (void)clock_refresh(&c);
  CHECK_EQ_INT(CLOCK_OK, clock_set(&c, &to));
  for (int i = 0; i < 10; i++)
  {
    fake_rtc_advance_ms(&f, 1000U);
    (void)clock_refresh(&c);
    if (clock_event_began(&c, &k)) { n++; CHECK_EQ_INT(EVENT_BIRTHDAY, k); }
  }
  CHECK_EQ_INT(1, n);
}

TEST(clock_adjust_minutes)
{
  DateTime t = mk(2026, 12, 31, 23, 58, 42), want;
  boot(&t);
  (void)clock_refresh(&c);
  CHECK_EQ_INT(CLOCK_OK, clock_adjust_minutes(&c, 5));
  want = mk(2027, 1, 1, 0, 3, 42);
  CHECK(same(clock_now(&c), &want));
  CHECK_EQ_INT(CLOCK_OK, clock_adjust_minutes(&c, -5));
  want = mk(2026, 12, 31, 23, 58, 42);
  CHECK(same(clock_now(&c), &want));
  CHECK_EQ_INT(CLOCK_OK, clock_adjust_minutes(&c, -1440));
  want = mk(2026, 12, 30, 23, 58, 42);
  CHECK(same(clock_now(&c), &want));
  CHECK_EQ_INT(CLOCK_OK, clock_adjust_minutes(&c, 0));
  CHECK(same(clock_now(&c), &want));

  t = mk(2026, 1, 1, 0, 0, 30);
  fake_rtc_set_now(&f, &t, 0U);
  CHECK_EQ_INT(CLOCK_ERR_NOT_SANE, clock_adjust_minutes(&c, -1));   /* would leave 2026 */
  CHECK(same(clock_now(&c), &t));

  fake_rtc_power_loss(&f);
  {
    uint32_t sets = f.n_set_time;
    CHECK_EQ_INT(CLOCK_ERR_POWER_LOST, clock_adjust_minutes(&c, 1));
    CHECK_EQ_INT(sets, f.n_set_time);
  }
  f.dead = true;
  CHECK_EQ_INT(CLOCK_ERR_BUS, clock_adjust_minutes(&c, 1));
}

TEST(clock_arm_with_porf_but_plausible_registers_disables_the_alarm)
{
  DateTime t = mk(2026, 12, 20, 10, 0, 0);
  boot(&t);
  f.flags |= RTC_FLAG_PORF;                 /* time lost, registers look fine */
  f.alarm_on = true; f.aie = true;
  CHECK_EQ_INT(CLOCK_ERR_POWER_LOST, clock_refresh(&c));
  CHECK_EQ_INT(0, clock_arm_for_sleep(&c, false));
  CHECK(!f.alarm_on && !f.aie);
}

TEST(clock_event_began_needs_the_event_day)
{
  DateTime t = mk(2026, 12, 23, 23, 59, 59), later = mk(2026, 12, 25, 0, 0, 5);
  EventKind k;
  boot(&t);
  (void)clock_refresh(&c);
  fake_rtc_set_now(&f, &later, 0U);         /* the time jumped behind our back */
  CHECK_EQ_INT(CLOCK_OK, clock_refresh(&c));
  CHECK(!clock_event_began(&c, &k));
}

/* ------------------------------------------------------------ manual timer timing */
/* The application manual (4.8.3) gives the 1 Hz countdown's first period as
 * n s .. n s + 15.625 ms, not the shorter (n-1, n] the other tests use. The
 * midnight race must hold with that timing too. */
TEST(clock_sleeping_just_before_midnight_with_the_manual_countdown_timing)
{
  int cases = 0;
  for (uint16_t off = 0U; off < 16U; off = (uint16_t)(off + 5U))
  for (int before = 1; before <= 12; before++)
  for (uint16_t phase = 0U; phase < 1000U; phase = (uint16_t)(phase + 250U))
  {
    DateTime t = mk(2031, 1, 1, 0, 0, 0), now;
    EventKind k = EVENT_NONE;
    REQUIRE(dt_add_seconds(&t, -before));
    boot(&t);
    f.timer_first_long = true;
    f.timer_tick_offset_ms = off;
    f.phase_ms = phase;
    f.ms_per_call = 3U;
    (void)clock_refresh(&c);
    REQUIRE(clock_today_event(&c) == EVENT_NONE);
    REQUIRE(clock_arm_for_sleep(&c, false) == 0);
    f.ms_per_call = 0U;
    REQUIRE(fake_rtc_sleep_until_int(&f, 120000U));
    fake_rtc_now(&f, &now);
    CHECK_EQ_INT(1, now.day); CHECK_EQ_INT(0, now.hour); CHECK_EQ_INT(0, now.minute);
    CHECK(now.second <= 3U);
    fake_rtc_advance_ms(&f, 300U);
    clock_init(&c, &f.port);
    (void)clock_refresh(&c);
    CHECK(clock_rtc_fired(&c));
    CHECK_EQ_INT(CLOCK_WAKE_EVENT, clock_wake_cause(&c, &k));
    CHECK_EQ_INT(EVENT_NEW_YEAR, k);
    cases++;
  }
  CHECK_EQ_INT(4 * 12 * 4, cases);
}

TEST(clock_manual_timing_poll_is_never_early)
{
  DateTime t = mk(2027, 6, 1, 10, 0, 0);
  boot(&t);
  f.timer_first_long = true;
  f.timer_tick_offset_ms = 15U;
  (void)clock_refresh(&c);
  REQUIRE(clock_arm_for_sleep(&c, true) == 0);
  CHECK(fake_rtc_sleep_until_int(&f, 61000U));
  CHECK(f.elapsed_ms >= 60000U && f.elapsed_ms <= 60016U);
}

/* ------------------------------------------------------------ peeking at the flags */
TEST(clock_rtc_fired_peeks_without_clearing)
{
  DateTime t = mk(2027, 6, 1, 10, 0, 0);
  EventKind k;
  boot(&t);
  (void)clock_refresh(&c);
  CHECK(!clock_rtc_fired(&c));
  f.flags |= RTC_FLAG_TF;
  CHECK(clock_rtc_fired(&c));
  CHECK(clock_rtc_fired(&c));                         /* still set: only a peek */
  CHECK_EQ_INT(CLOCK_WAKE_POLL, clock_wake_cause(&c, &k));
  CHECK(!clock_rtc_fired(&c));
  f.flags |= RTC_FLAG_AF;
  CHECK(clock_rtc_fired(&c));
  f.flags = RTC_FLAG_BSF | RTC_FLAG_UF;               /* other flags are not a wake */
  CHECK(!clock_rtc_fired(&c));
  f.dead = true;
  CHECK(!clock_rtc_fired(&c));                        /* no answer: not proof of an RTC wake */
}
