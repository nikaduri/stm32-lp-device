/**
 * @file    test_datetime.c
 * @brief   DateTime tests. The reference ("oracle") here is deliberately
 *          naive and independent of datetime.c: it walks the calendar one
 *          day at a time with its own month table, starting from a weekday
 *          and second count checked against Python's datetime.
 */
#include "test.h"
#include "datetime.h"
#include "rng.h"

/* ------------------------------------------------------------ the oracle */
static const uint8_t k_mdays[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };

static int oracle_leap(int y) { return ((y % 4 == 0) && (y % 100 != 0)) || (y % 400 == 0); }

static int oracle_mdays(int y, int m)
{
  return (m == 2 && oracle_leap(y)) ? 29 : k_mdays[m - 1];
}

static DateTime mk(int y, int mo, int d, int h, int mi, int s)
{
  DateTime t;
  t.year = (uint16_t)y; t.month = (uint8_t)mo; t.day = (uint8_t)d;
  t.hour = (uint8_t)h; t.minute = (uint8_t)mi; t.second = (uint8_t)s;
  return t;
}

static bool same(const DateTime *a, const DateTime *b)
{
  return (a->year == b->year) && (a->month == b->month) && (a->day == b->day) &&
         (a->hour == b->hour) && (a->minute == b->minute) && (a->second == b->second);
}

/* ------------------------------------------------------------ leap, months */
TEST(datetime_leap_years)
{
  for (int y = 1900; y <= 2400; y++) { CHECK_EQ_INT(oracle_leap(y), dt_is_leap((uint16_t)y)); }
  CHECK(dt_is_leap(2000));          /* divisible by 400 */
  CHECK(!dt_is_leap(2100));         /* divisible by 100 only */
  CHECK(dt_is_leap(2028));
  CHECK(!dt_is_leap(2026));
  CHECK(!dt_is_leap(2027));
}

TEST(datetime_days_in_month)
{
  for (int y = 2000; y <= 2099; y++)
  {
    for (int m = 1; m <= 12; m++) { CHECK_EQ_INT(oracle_mdays(y, m), dt_days_in_month((uint16_t)y, (uint8_t)m)); }
    CHECK_EQ_INT(0, dt_days_in_month((uint16_t)y, 0));
    CHECK_EQ_INT(0, dt_days_in_month((uint16_t)y, 13));
    CHECK_EQ_INT(0, dt_days_in_month((uint16_t)y, 255));
  }
  CHECK_EQ_INT(29, dt_days_in_month(2028, 2));
  CHECK_EQ_INT(28, dt_days_in_month(2026, 2));
  CHECK_EQ_INT(28, dt_days_in_month(2100, 2));
}

TEST(datetime_is_valid_fields)
{
  DateTime t = mk(2026, 12, 24, 0, 0, 0);
  CHECK(dt_is_valid(&t));
  CHECK(!dt_is_valid(NULL));
  t = mk(1999, 12, 31, 23, 59, 59); CHECK(!dt_is_valid(&t));
  t = mk(2100, 1, 1, 0, 0, 0);      CHECK(!dt_is_valid(&t));
  t = mk(2000, 1, 1, 0, 0, 0);      CHECK(dt_is_valid(&t));
  t = mk(2099, 12, 31, 23, 59, 59); CHECK(dt_is_valid(&t));
  t = mk(2026, 0, 1, 0, 0, 0);      CHECK(!dt_is_valid(&t));
  t = mk(2026, 13, 1, 0, 0, 0);     CHECK(!dt_is_valid(&t));
  t = mk(2026, 1, 0, 0, 0, 0);      CHECK(!dt_is_valid(&t));
  t = mk(2026, 1, 32, 0, 0, 0);     CHECK(!dt_is_valid(&t));
  t = mk(2026, 2, 29, 0, 0, 0);     CHECK(!dt_is_valid(&t));
  t = mk(2028, 2, 29, 0, 0, 0);     CHECK(dt_is_valid(&t));
  t = mk(2028, 2, 30, 0, 0, 0);     CHECK(!dt_is_valid(&t));
  t = mk(2026, 4, 31, 0, 0, 0);     CHECK(!dt_is_valid(&t));
  t = mk(2026, 1, 1, 24, 0, 0);     CHECK(!dt_is_valid(&t));
  t = mk(2026, 1, 1, 0, 60, 0);     CHECK(!dt_is_valid(&t));
  t = mk(2026, 1, 1, 0, 0, 60);     CHECK(!dt_is_valid(&t));   /* no leap seconds */
  t = mk(2026, 1, 1, 255, 255, 255); CHECK(!dt_is_valid(&t));
}

TEST(datetime_validity_of_every_day_of_the_century)
{
  for (int y = 2000; y <= 2099; y++)
  {
    for (int m = 1; m <= 12; m++)
    {
      for (int d = 0; d <= 32; d++)
      {
        DateTime t = mk(y, m, d, 12, 30, 30);
        CHECK_EQ_INT((d >= 1) && (d <= oracle_mdays(y, m)), dt_is_valid(&t));
      }
    }
  }
}

/* ------------------------------------------------------------ known points */
TEST(datetime_known_reference_points)
{
  /* Second counts and weekdays from Python's datetime. */
  struct { DateTime t; uint32_t s; uint8_t wd; } k[] = {
    { { 2000, 1, 1, 0, 0, 0 },     0UL,          6 },   /* Saturday */
    { { 2026, 12, 12, 0, 0, 0 },   850348800UL,  6 },   /* Saturday */
    { { 2026, 12, 24, 0, 0, 0 },   851385600UL,  4 },   /* Thursday */
    { { 2099, 12, 31, 0, 0, 0 },   3155673600UL, 4 },   /* Thursday */
  };
  for (unsigned i = 0; i < sizeof(k) / sizeof(k[0]); i++)
  {
    uint32_t s = 1U;
    DateTime back;
    CHECK(dt_to_seconds(&k[i].t, &s));
    CHECK_EQ_INT(k[i].s, s);
    CHECK_EQ_INT(k[i].wd, dt_weekday(&k[i].t));
    CHECK(dt_from_seconds(k[i].s, &back));
    CHECK(same(&back, &k[i].t));
  }
  {
    DateTime last = mk(2099, 12, 31, 23, 59, 59);
    uint32_t s = 0U;
    CHECK(dt_to_seconds(&last, &s));
    CHECK_EQ_INT(3155760000UL - 1UL, s);
  }
}

/* ------------------------------------------------------------ every day */
TEST(datetime_every_day_2000_to_2099_matches_the_oracle)
{
  uint32_t secs = 0U;
  int wd = 6;                 /* 2000-01-01 was a Saturday */
  int days = 0;

  for (int y = 2000; y <= 2099; y++)
  {
    for (int m = 1; m <= 12; m++)
    {
      for (int d = 1; d <= oracle_mdays(y, m); d++)
      {
        DateTime t = mk(y, m, d, 0, 0, 0), back;
        uint32_t s = 0xFFFFFFFFUL;
        REQUIRE(dt_to_seconds(&t, &s));
        CHECK_EQ_INT(secs, s);
        CHECK_EQ_INT(wd, dt_weekday(&t));
        REQUIRE(dt_from_seconds(secs, &back));
        CHECK(same(&back, &t));

        /* the last second of the day */
        t = mk(y, m, d, 23, 59, 59);
        REQUIRE(dt_to_seconds(&t, &s));
        CHECK_EQ_INT(secs + 86399UL, s);
        REQUIRE(dt_from_seconds(secs + 86399UL, &back));
        CHECK(same(&back, &t));
        CHECK_EQ_INT(wd, dt_weekday(&t));

        secs += 86400UL;
        wd = (wd + 1) % 7;
        days++;
      }
    }
  }
  CHECK_EQ_INT(36525, days);
  {
    DateTime t;
    CHECK(!dt_from_seconds(secs, &t));          /* 2100-01-01: out of range */
    CHECK(!dt_from_seconds(0xFFFFFFFFUL, &t));
  }
}

TEST(datetime_every_second_of_rollover_days)
{
  /* Every second of a few days around month, year and leap rollovers. */
  static const int days[][3] = {
    { 2026, 12, 23 }, { 2026, 12, 24 }, { 2026, 12, 31 }, { 2027, 1, 1 },
    { 2028, 2, 28 },  { 2028, 2, 29 },  { 2028, 3, 1 },   { 2027, 2, 28 },
    { 2099, 12, 31 }, { 2000, 1, 1 },
  };
  for (unsigned i = 0; i < sizeof(days) / sizeof(days[0]); i++)
  {
    DateTime t0 = mk(days[i][0], days[i][1], days[i][2], 0, 0, 0);
    uint32_t base;
    REQUIRE(dt_to_seconds(&t0, &base));
    for (uint32_t s = 0; s < 86400UL; s++)
    {
      DateTime t, back;
      uint32_t got;
      REQUIRE(dt_from_seconds(base + s, &t));
      CHECK_EQ_INT(days[i][2], t.day);
      CHECK_EQ_INT(s / 3600U, t.hour);
      CHECK_EQ_INT((s / 60U) % 60U, t.minute);
      CHECK_EQ_INT(s % 60U, t.second);
      REQUIRE(dt_to_seconds(&t, &got));
      CHECK_EQ_INT(base + s, got);
      back = t0;
      REQUIRE(dt_add_seconds(&back, (int32_t)s));
      CHECK(same(&back, &t));
    }
  }
}

TEST(datetime_to_seconds_rejects_invalid)
{
  uint32_t s = 1234U;
  DateTime t = mk(2026, 2, 29, 0, 0, 0);
  CHECK(!dt_to_seconds(&t, &s));
  CHECK_EQ_INT(1234, s);
  CHECK(!dt_to_seconds(NULL, &s));
  t = mk(2026, 1, 1, 0, 0, 0);
  CHECK(!dt_to_seconds(&t, NULL));
  CHECK(!dt_from_seconds(0U, NULL));
}

/* ------------------------------------------------------------ compare */
TEST(datetime_compare)
{
  DateTime a = mk(2026, 12, 24, 0, 0, 0), b = a;
  CHECK_EQ_INT(0, dt_compare(&a, &b));
  b.second = 1;  CHECK(dt_compare(&a, &b) < 0); CHECK(dt_compare(&b, &a) > 0);
  b = a; b.minute = 1; CHECK(dt_compare(&a, &b) < 0);
  b = a; b.hour = 1;   CHECK(dt_compare(&a, &b) < 0);
  b = mk(2026, 12, 23, 23, 59, 59); CHECK(dt_compare(&a, &b) > 0);
  b = mk(2026, 11, 30, 23, 59, 59); CHECK(dt_compare(&a, &b) > 0);
  b = mk(2027, 1, 1, 0, 0, 0);      CHECK(dt_compare(&a, &b) < 0);
  b = mk(2025, 12, 31, 23, 59, 59); CHECK(dt_compare(&a, &b) > 0);
}

TEST(datetime_compare_agrees_with_seconds)
{
  uint32_t r = 7U;
  for (int i = 0; i < 200000; i++)
  {
    uint32_t sa = rng_next(&r) % 3155760000UL, sb = rng_next(&r) % 3155760000UL;
    DateTime a, b;
    int c;
    if ((i & 7) == 0) { sb = sa + (rng_next(&r) % 3U) - 1U; if (sb >= 3155760000UL) { sb = sa; } }
    REQUIRE(dt_from_seconds(sa, &a));
    REQUIRE(dt_from_seconds(sb, &b));
    c = dt_compare(&a, &b);
    CHECK_EQ_INT((sa < sb) ? -1 : (sa > sb) ? 1 : 0, (c < 0) ? -1 : (c > 0) ? 1 : 0);
  }
}

/* ------------------------------------------------------------ add seconds */
TEST(datetime_add_seconds_rollovers)
{
  DateTime t = mk(2026, 12, 31, 23, 59, 59), want = mk(2027, 1, 1, 0, 0, 0);
  CHECK(dt_add_seconds(&t, 1)); CHECK(same(&t, &want));
  CHECK(dt_add_seconds(&t, -1)); want = mk(2026, 12, 31, 23, 59, 59); CHECK(same(&t, &want));

  t = mk(2028, 2, 28, 23, 59, 59); want = mk(2028, 2, 29, 0, 0, 0);
  CHECK(dt_add_seconds(&t, 1)); CHECK(same(&t, &want));
  t = mk(2027, 2, 28, 23, 59, 59); want = mk(2027, 3, 1, 0, 0, 0);
  CHECK(dt_add_seconds(&t, 1)); CHECK(same(&t, &want));
  t = mk(2028, 3, 1, 0, 0, 0); want = mk(2028, 2, 29, 23, 59, 0);
  CHECK(dt_add_seconds(&t, -60)); CHECK(same(&t, &want));

  t = mk(2026, 12, 23, 0, 0, 0); want = mk(2026, 12, 24, 0, 0, 0);
  CHECK(dt_add_seconds(&t, 86400)); CHECK(same(&t, &want));
  t = mk(2026, 1, 1, 0, 0, 0); want = mk(2027, 1, 1, 0, 0, 0);
  CHECK(dt_add_seconds(&t, 365 * 86400)); CHECK(same(&t, &want));
  t = mk(2028, 1, 1, 0, 0, 0); want = mk(2028, 12, 31, 0, 0, 0);
  CHECK(dt_add_seconds(&t, 365 * 86400)); CHECK(same(&t, &want));
  t = mk(2026, 6, 15, 12, 0, 0); want = t;
  CHECK(dt_add_seconds(&t, 0)); CHECK(same(&t, &want));
}

TEST(datetime_add_seconds_range_limits)
{
  DateTime t = mk(2099, 12, 31, 23, 59, 59), keep = t;
  CHECK(!dt_add_seconds(&t, 1)); CHECK(same(&t, &keep));
  t = mk(2000, 1, 1, 0, 0, 0); keep = t;
  CHECK(!dt_add_seconds(&t, -1)); CHECK(same(&t, &keep));
  t = mk(2000, 1, 1, 0, 0, 0);
  CHECK(dt_add_seconds(&t, INT32_MAX));
  {
    uint32_t s; CHECK(dt_to_seconds(&t, &s)); CHECK_EQ_INT(INT32_MAX, s);
  }
  t = mk(2099, 12, 31, 23, 59, 59); keep = t;
  CHECK(!dt_add_seconds(&t, INT32_MAX)); CHECK(same(&t, &keep));
  t = mk(2050, 1, 1, 0, 0, 0); keep = t;
  CHECK(!dt_add_seconds(&t, INT32_MIN)); CHECK(same(&t, &keep));
  t = mk(2026, 2, 30, 0, 0, 0); keep = t;                  /* invalid input */
  CHECK(!dt_add_seconds(&t, 1)); CHECK(same(&t, &keep));
  CHECK(!dt_add_seconds(NULL, 1));
}

TEST(datetime_add_seconds_random_against_seconds)
{
  uint32_t r = 12345U;
  for (int i = 0; i < 300000; i++)
  {
    uint32_t s = rng_next(&r) % 3155760000UL;
    int32_t d = (int32_t)rng_next(&r);
    DateTime t, want;
    int64_t target;
    bool ok;
    if (i & 1) { d /= (int32_t)(1 + (rng_next(&r) % 100000U)); }    /* many small deltas too */
    REQUIRE(dt_from_seconds(s, &t));
    target = (int64_t)s + d;
    ok = dt_add_seconds(&t, d);
    CHECK_EQ_INT((target >= 0) && (target < 3155760000LL), ok);
    if (ok)
    {
      uint32_t got;
      REQUIRE(dt_from_seconds((uint32_t)target, &want));
      CHECK(same(&t, &want));
      CHECK(dt_to_seconds(&t, &got));
      CHECK_EQ_INT(target, got);
    }
  }
}

/* ------------------------------------------------------------ BCD */
TEST(datetime_bcd)
{
  for (int v = 0; v <= 99; v++)
  {
    uint8_t b = dt_bin_to_bcd((uint8_t)v);
    CHECK_EQ_INT(((v / 10) << 4) | (v % 10), b);
    CHECK_EQ_INT(v, dt_bcd_to_bin(b));
    CHECK(dt_bcd_is_valid(b));
  }
  CHECK_EQ_INT(0x59, dt_bin_to_bcd(59));
  CHECK_EQ_INT(24, dt_bcd_to_bin(0x24));
  for (int v = 100; v <= 255; v++) { CHECK_EQ_INT(0, dt_bin_to_bcd((uint8_t)v)); }
  for (int b = 0; b <= 255; b++)
  {
    bool valid = ((b & 0x0F) <= 9) && ((b >> 4) <= 9);
    CHECK_EQ_INT(valid, dt_bcd_is_valid((uint8_t)b));
  }
  /* total for garbage: defined value, no UB */
  CHECK_EQ_INT(165, dt_bcd_to_bin(0xFF));
}

TEST(datetime_weekday_of_invalid_is_zero)
{
  DateTime t = mk(2026, 2, 30, 0, 0, 0);
  CHECK_EQ_INT(0, dt_weekday(&t));
  CHECK_EQ_INT(0, dt_weekday(NULL));
}
