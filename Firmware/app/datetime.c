/**
 * @file    datetime.c
 * @brief   See datetime.h. Civil calendar for 2000..2099 local time.
 *
 * Seconds are counted from 2000-01-01 00:00:00. The whole range fits in a
 * uint32_t (3 155 760 000 s < 2^32). Day numbers come from a cumulative
 * month table, so there is no division by month lengths to get wrong.
 */
#include "datetime.h"

#define DT_YEAR_MIN      2000U
#define DT_YEAR_MAX      2099U
#define DT_SECS_PER_DAY  86400UL
#define DT_DAYS_TOTAL    36525UL                       /* 2000..2099 */
#define DT_SECS_TOTAL    (DT_DAYS_TOTAL * DT_SECS_PER_DAY)

/* Days before the first of each month in a common year. */
static const uint16_t k_days_before[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };

bool dt_is_leap(uint16_t year)
{
  return (((year % 4U) == 0U) && ((year % 100U) != 0U)) || ((year % 400U) == 0U);
}

uint8_t dt_days_in_month(uint16_t year, uint8_t month)
{
  static const uint8_t k_len[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
  if ((month < 1U) || (month > 12U)) { return 0U; }
  if ((month == 2U) && dt_is_leap(year)) { return 29U; }
  return k_len[month - 1U];
}

bool dt_is_valid(const DateTime *t)
{
  if (t == 0) { return false; }
  if ((t->year < DT_YEAR_MIN) || (t->year > DT_YEAR_MAX)) { return false; }
  if ((t->month < 1U) || (t->month > 12U)) { return false; }
  if ((t->day < 1U) || (t->day > dt_days_in_month(t->year, t->month))) { return false; }
  return (t->hour <= 23U) && (t->minute <= 59U) && (t->second <= 59U);
}

/* Days from 2000-01-01 to the date in t (t must be valid). */
static uint32_t days_since_2000(const DateTime *t)
{
  uint32_t y = (uint32_t)t->year - DT_YEAR_MIN;
  /* Leap years in 2000..year-1: 2000 is leap, and no year in 2001..2099 is
   * a century, so it is ceil(y / 4). */
  uint32_t days = (y * 365UL) + ((y + 3UL) / 4UL);
  days += k_days_before[t->month - 1U];
  if ((t->month > 2U) && dt_is_leap(t->year)) { days += 1UL; }
  return days + (uint32_t)t->day - 1UL;
}

uint8_t dt_weekday(const DateTime *t)
{
  if (!dt_is_valid(t)) { return 0U; }
  return (uint8_t)((days_since_2000(t) + 6UL) % 7UL);   /* 2000-01-01 = Saturday */
}

bool dt_to_seconds(const DateTime *t, uint32_t *out)
{
  if ((out == 0) || !dt_is_valid(t)) { return false; }
  *out = (days_since_2000(t) * DT_SECS_PER_DAY) + ((uint32_t)t->hour * 3600UL) +
         ((uint32_t)t->minute * 60UL) + (uint32_t)t->second;
  return true;
}

bool dt_from_seconds(uint32_t s, DateTime *out)
{
  uint32_t days, rem;
  uint16_t year = DT_YEAR_MIN;
  uint8_t month = 1U;

  if ((out == 0) || (s >= DT_SECS_TOTAL)) { return false; }
  days = s / DT_SECS_PER_DAY;
  rem  = s % DT_SECS_PER_DAY;

  for (;;)
  {
    uint32_t ylen = dt_is_leap(year) ? 366UL : 365UL;
    if (days < ylen) { break; }
    days -= ylen;
    year++;
  }
  for (;;)
  {
    uint32_t mlen = dt_days_in_month(year, month);
    if (days < mlen) { break; }
    days -= mlen;
    month++;
  }
  out->year   = year;
  out->month  = month;
  out->day    = (uint8_t)(days + 1UL);
  out->hour   = (uint8_t)(rem / 3600UL);
  out->minute = (uint8_t)((rem / 60UL) % 60UL);
  out->second = (uint8_t)(rem % 60UL);
  return true;
}

int dt_compare(const DateTime *a, const DateTime *b)
{
  if (a->year   != b->year)   { return (a->year   < b->year)   ? -1 : 1; }
  if (a->month  != b->month)  { return (a->month  < b->month)  ? -1 : 1; }
  if (a->day    != b->day)    { return (a->day    < b->day)    ? -1 : 1; }
  if (a->hour   != b->hour)   { return (a->hour   < b->hour)   ? -1 : 1; }
  if (a->minute != b->minute) { return (a->minute < b->minute) ? -1 : 1; }
  if (a->second != b->second) { return (a->second < b->second) ? -1 : 1; }
  return 0;
}

bool dt_add_seconds(DateTime *t, int32_t delta)
{
  uint32_t s;
  int64_t r;
  if (!dt_to_seconds(t, &s)) { return false; }
  r = (int64_t)s + (int64_t)delta;
  if ((r < 0) || (r >= (int64_t)DT_SECS_TOTAL)) { return false; }
  return dt_from_seconds((uint32_t)r, t);
}

uint8_t dt_bcd_to_bin(uint8_t bcd)
{
  return (uint8_t)(((bcd >> 4) * 10U) + (bcd & 0x0FU));
}

uint8_t dt_bin_to_bcd(uint8_t bin)
{
  if (bin > 99U) { return 0U; }
  return (uint8_t)(((bin / 10U) << 4) | (bin % 10U));
}

bool dt_bcd_is_valid(uint8_t bcd)
{
  return ((bcd & 0x0FU) <= 9U) && ((bcd >> 4) <= 9U);
}
