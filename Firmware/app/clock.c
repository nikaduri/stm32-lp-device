/**
 * @file    clock.c
 * @brief   See clock.h. STUB: RTC and calendar workstream.
 */
#include "clock.h"

void        clock_init(Clock *c, const RtcPort *rtc)       { c->rtc = rtc; c->status = CLOCK_ERR_BUS; }
ClockStatus clock_refresh(Clock *c)                        { return c->status; }
ClockStatus clock_status(const Clock *c)                   { return c->status; }
bool        clock_is_trusted(const Clock *c)               { return c->status == CLOCK_OK; }
const DateTime *clock_now(const Clock *c)                  { return &c->now; }
ClockWake   clock_wake_cause(Clock *c, EventKind *event)   { (void)c; *event = EVENT_NONE; return CLOCK_WAKE_NONE; }
EventKind   clock_today_event(const Clock *c)              { (void)c; return EVENT_NONE; }
bool        clock_age(const Clock *c, uint8_t *age)        { (void)c; (void)age; return false; }
ClockStatus clock_set(Clock *c, const DateTime *t)         { (void)t; return c->status; }
ClockStatus clock_adjust_minutes(Clock *c, int16_t m)      { (void)m; return c->status; }
int         clock_arm_for_sleep(Clock *c, bool empty)      { (void)c; (void)empty; return 0; }
