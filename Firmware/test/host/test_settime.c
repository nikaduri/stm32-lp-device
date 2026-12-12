/**
 * @file    test_settime.c
 * @brief   The SWD time-setting mailbox: layout, check value, corruption.
 */
#include "test.h"
#include "settime.h"
#include "rng.h"
#include <stddef.h>

static SetTimeMailbox mbox(int y, int mo, int d, int h, int mi, int s)
{
  SetTimeMailbox m;
  memset(&m, 0, sizeof(m));
  m.magic = SETTIME_MAGIC;
  m.year = (uint16_t)y; m.month = (uint8_t)mo; m.day = (uint8_t)d;
  m.hour = (uint8_t)h; m.minute = (uint8_t)mi; m.second = (uint8_t)s;
  m.check = settime_check(&m);
  return m;
}

TEST(settime_layout_matches_the_tool)
{
  /* tools/settime.py writes these offsets as three 32-bit words, then magic. */
  CHECK_EQ_INT(16, sizeof(SetTimeMailbox));
  CHECK_EQ_INT(0, offsetof(SetTimeMailbox, magic));
  CHECK_EQ_INT(4, offsetof(SetTimeMailbox, year));
  CHECK_EQ_INT(6, offsetof(SetTimeMailbox, month));
  CHECK_EQ_INT(7, offsetof(SetTimeMailbox, day));
  CHECK_EQ_INT(8, offsetof(SetTimeMailbox, hour));
  CHECK_EQ_INT(9, offsetof(SetTimeMailbox, minute));
  CHECK_EQ_INT(10, offsetof(SetTimeMailbox, second));
  CHECK_EQ_INT(11, offsetof(SetTimeMailbox, pad));
  CHECK_EQ_INT(12, offsetof(SetTimeMailbox, check));
}

TEST(settime_check_is_fnv1a_like_the_tool)
{
  SetTimeMailbox m = mbox(2026, 12, 24, 0, 0, 5);
  CHECK_EQ_INT(0xA19CE274UL, settime_check(&m));      /* value from tools/settime.py */
}

TEST(settime_take_valid)
{
  SetTimeMailbox m = mbox(2026, 12, 12, 15, 4, 59);
  DateTime t;
  CHECK(settime_take(&m, &t));
  CHECK_EQ_INT(2026, t.year); CHECK_EQ_INT(12, t.month); CHECK_EQ_INT(12, t.day);
  CHECK_EQ_INT(15, t.hour); CHECK_EQ_INT(4, t.minute); CHECK_EQ_INT(59, t.second);
  CHECK_EQ_INT(0, m.magic);
  CHECK(!settime_take(&m, &t));                       /* taken once only */
}

TEST(settime_rejects_bad_requests)
{
  DateTime t = { 2030, 1, 1, 1, 1, 1 }, keep = t;
  SetTimeMailbox m = mbox(2026, 2, 29, 0, 0, 0);      /* invalid date, good check */
  CHECK(!settime_take(&m, &t)); CHECK_EQ_INT(0, m.magic);
  m = mbox(2025, 6, 1, 0, 0, 0);                      /* not sane */
  CHECK(!settime_take(&m, &t)); CHECK_EQ_INT(0, m.magic);
  m = mbox(2026, 6, 1, 0, 0, 0); m.check ^= 1U;       /* bad check */
  CHECK(!settime_take(&m, &t)); CHECK_EQ_INT(0, m.magic);
  m = mbox(2026, 6, 1, 0, 0, 0); m.minute = 7;        /* field changed after the check */
  CHECK(!settime_take(&m, &t));
  m = mbox(2026, 6, 1, 0, 0, 0); m.pad = 1; m.check = settime_check(&m);
  CHECK(!settime_take(&m, &t));                       /* pad must be 0 */
  CHECK(dt_compare(&t, &keep) == 0);
}

TEST(settime_garbage_after_power_up_is_cleared_and_never_taken)
{
  uint32_t r = 4242U;
  for (int i = 0; i < 200000; i++)
  {
    SetTimeMailbox m;
    DateTime t;
    uint32_t w[4];
    for (int j = 0; j < 4; j++) { w[j] = rng_next(&r); }
    if ((i & 3) == 0) { w[0] = SETTIME_MAGIC; }        /* right magic, random rest */
    memcpy(&m, w, sizeof(m));
    CHECK(!settime_take(&m, &t));
    CHECK_EQ_INT(0, m.magic);
  }
}

TEST(settime_never_touches_fields_without_magic)
{
  /* The tool writes the fields first and the magic last: polling in between
   * must not wipe the half-written request. */
  SetTimeMailbox m = mbox(2027, 1, 1, 0, 0, 0), copy;
  DateTime t;
  m.magic = 0U;
  copy = m;
  CHECK(!settime_take(&m, &t));
  CHECK(memcmp(&m, &copy, sizeof(m)) == 0);
  m.magic = SETTIME_MAGIC;
  CHECK(settime_take(&m, &t));
  CHECK_EQ_INT(2027, t.year);
}
