/**
 * @file    calendar.h
 * @brief   Which day is special, Tato's age, and when to wake up next.
 *
 * Owner: RTC and calendar workstream. Pure logic, no hardware.
 *
 * Events start at 00:00:00 local time on their day and last the whole day:
 *   EVENT_BIRTHDAY  Dec 24   (CFG_BIRTHDAY_MONTH / CFG_BIRTHDAY_DAY)
 *   EVENT_NEW_YEAR  Jan 1    (CFG_NEWYEAR_MONTH / CFG_NEWYEAR_DAY)
 *
 * The RV-3028 alarm compares date, hour and minute but NOT the month, so an
 * alarm for "the 24th at 00:00" fires every month. cal_alarm_wake_is_real()
 * tells a real event from those monthly false wakes.
 */
#ifndef APP_CALENDAR_H
#define APP_CALENDAR_H

#include <stdint.h>
#include <stdbool.h>
#include "datetime.h"

typedef enum
{
  EVENT_NONE = 0,
  EVENT_BIRTHDAY,
  EVENT_NEW_YEAR,
} EventKind;

/* What the RV-3028 alarm registers must hold for the next event. */
typedef struct
{
  uint8_t date;     /* 1..31 */
  uint8_t hour;     /* 0..23 */
  uint8_t minute;   /* 0..59 */
} AlarmPlan;

/* Valid, and year within CFG_MIN_VALID_YEAR..CFG_MAX_VALID_YEAR. */
bool      cal_time_is_sane(const DateTime *now);

/* The event whose day `now` falls on, or EVENT_NONE. EVENT_NONE when the
 * time is not sane. */
EventKind cal_event_today(const DateTime *now);

/* Tato's age on `now` (birthday counted from Dec 24 00:00). Returns false,
 * and leaves *age alone, when the time is not sane or the age would be
 * below CFG_MIN_AGE: the caller must treat that as a broken clock. */
bool      cal_age(const DateTime *now, uint8_t *age);

/* The next event start strictly after `now` (an event starting exactly at
 * `now` is NOT next: it is happening). Returns false when not sane or when
 * the next event would be past CFG_MAX_VALID_YEAR. */
bool      cal_next_event(const DateTime *now, DateTime *start, EventKind *kind);

/* Alarm registers for an event start returned by cal_next_event. */
AlarmPlan cal_alarm_plan(const DateTime *event_start);

/* After an RTC alarm wake: true only if `now` is within the first
 * `grace_s` seconds of an event day (boot takes time). A monthly false
 * wake (right day of month, wrong month) returns false. */
bool      cal_alarm_wake_is_real(const DateTime *now, uint16_t grace_s, EventKind *kind);

#endif /* APP_CALENDAR_H */
