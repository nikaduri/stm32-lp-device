/**
 * @file    datetime.c
 * @brief   See datetime.h. STUB: the RTC and calendar workstream replaces
 *          every function here, tests first (test/host/test_datetime.c).
 */
#include "datetime.h"

bool    dt_is_leap(uint16_t year)                         { (void)year; return false; }
uint8_t dt_days_in_month(uint16_t year, uint8_t month)    { (void)year; (void)month; return 0U; }
bool    dt_is_valid(const DateTime *t)                    { (void)t; return false; }
uint8_t dt_weekday(const DateTime *t)                     { (void)t; return 0U; }
bool    dt_to_seconds(const DateTime *t, uint32_t *out)   { (void)t; (void)out; return false; }
bool    dt_from_seconds(uint32_t s, DateTime *out)        { (void)s; (void)out; return false; }
int     dt_compare(const DateTime *a, const DateTime *b)  { (void)a; (void)b; return 0; }
bool    dt_add_seconds(DateTime *t, int32_t delta)        { (void)t; (void)delta; return false; }
uint8_t dt_bcd_to_bin(uint8_t bcd)                        { (void)bcd; return 0U; }
uint8_t dt_bin_to_bcd(uint8_t bin)                        { (void)bin; return 0U; }
