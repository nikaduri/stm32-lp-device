/**
 * @file    settime.c
 * @brief   See settime.h. STUB: RTC and calendar workstream.
 */
#include "settime.h"

uint32_t settime_check(const SetTimeMailbox *m)            { (void)m; return 0U; }
bool     settime_take(SetTimeMailbox *m, DateTime *t)      { (void)m; (void)t; return false; }
