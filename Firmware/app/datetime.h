/**
 * @file    datetime.h
 * @brief   DateTime "class": civil calendar arithmetic, no hardware.
 *
 * Owner: RTC and calendar workstream.
 *
 * All times are Georgian local time (UTC+4, no DST), the same value the
 * RV-3028 holds. The valid range is 2000-01-01 00:00:00 .. 2099-12-31
 * 23:59:59 (the RTC's range). Every function must be total: invalid input
 * gives a defined result (false / 0), never undefined behaviour.
 */
#ifndef APP_DATETIME_H
#define APP_DATETIME_H

#include <stdint.h>
#include <stdbool.h>

typedef struct
{
  uint16_t year;    /* 2000..2099 */
  uint8_t  month;   /* 1..12 */
  uint8_t  day;     /* 1..days in month */
  uint8_t  hour;    /* 0..23 */
  uint8_t  minute;  /* 0..59 */
  uint8_t  second;  /* 0..59 */
} DateTime;

bool     dt_is_leap(uint16_t year);
uint8_t  dt_days_in_month(uint16_t year, uint8_t month);   /* 0 for a bad month */
bool     dt_is_valid(const DateTime *t);                   /* every field in range */

/* 0 = Sunday .. 6 = Saturday. Undefined input -> 0. */
uint8_t  dt_weekday(const DateTime *t);

/* Seconds since 2000-01-01 00:00:00 local. Returns false for invalid t. */
bool     dt_to_seconds(const DateTime *t, uint32_t *out);
/* Inverse of dt_to_seconds. Returns false past 2099-12-31 23:59:59. */
bool     dt_from_seconds(uint32_t s, DateTime *out);

/* <0, 0, >0 like strcmp. Both must be valid. */
int      dt_compare(const DateTime *a, const DateTime *b);

/* Adds a signed number of seconds. Returns false if the result leaves the
 * valid range (t is then unchanged). */
bool     dt_add_seconds(DateTime *t, int32_t delta);

/* BCD helpers for the RV-3028 registers. */
uint8_t  dt_bcd_to_bin(uint8_t bcd);
uint8_t  dt_bin_to_bcd(uint8_t bin);   /* bin 0..99; anything above -> 0 */
bool     dt_bcd_is_valid(uint8_t bcd); /* both nibbles 0..9 */

#endif /* APP_DATETIME_H */
