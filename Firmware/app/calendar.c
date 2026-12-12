/**
 * @file    calendar.c
 * @brief   See calendar.h. STUB: RTC and calendar workstream.
 */
#include "calendar.h"
#include "config.h"

bool      cal_time_is_sane(const DateTime *now)                        { (void)now; return false; }
EventKind cal_event_today(const DateTime *now)                         { (void)now; return EVENT_NONE; }
bool      cal_age(const DateTime *now, uint8_t *age)                   { (void)now; (void)age; return false; }
bool      cal_next_event(const DateTime *now, DateTime *start, EventKind *kind)
{
  (void)now; (void)start; (void)kind; return false;
}
AlarmPlan cal_alarm_plan(const DateTime *event_start)
{
  AlarmPlan p = { 0U, 0U, 0U }; (void)event_start; return p;
}
bool      cal_alarm_wake_is_real(const DateTime *now, uint16_t grace_s, EventKind *kind)
{
  (void)now; (void)grace_s; (void)kind; return false;
}
