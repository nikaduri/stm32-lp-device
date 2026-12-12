/**
 * @file    clock.h
 * @brief   Clock "class": the trusted view of the RV-3028 for the app.
 *
 * Owner: RTC and calendar workstream. THE MOST CRITICAL MODULE: a bug here
 * plays the birthday on the wrong day or never. It talks to the chip only
 * through RtcPort, so the host tests drive it with a simulated RV-3028
 * (test/host/fake_rtc.c, which must model the real alarm rules: no month
 * compare, AF/TF flags, PORF after power loss, the countdown timer).
 *
 * Wake-up plan kept by this module:
 *   - normal: the date alarm is armed for the next event (cal_next_event).
 *   - battery empty: additionally a 1 Hz countdown of CFG_EMPTY_POLL_S so
 *     the device can notice USB (USB cannot wake the MCU itself).
 *   - clock not trusted: no alarm at all (never celebrate on a wrong day).
 */
#ifndef APP_CLOCK_H
#define APP_CLOCK_H

#include <stdint.h>
#include <stdbool.h>
#include "datetime.h"
#include "calendar.h"

/* RV-3028 status flags as the port reports them (register 0Eh bits). */
#define RTC_FLAG_PORF  0x01U   /* power-on reset: time lost */
#define RTC_FLAG_EVF   0x02U
#define RTC_FLAG_AF    0x04U   /* alarm fired */
#define RTC_FLAG_TF    0x08U   /* countdown fired */
#define RTC_FLAG_UF    0x10U
#define RTC_FLAG_BSF   0x20U   /* switched to the backup cell at some point */

/* Interface to the RTC chip. Every call returns 0 on success, <0 on a bus
 * error. Target implementation: app/hw/hw_rtc.c (needs VDD_SW on for I2C). */
typedef struct
{
  void *ctx;
  int (*get_time)(void *ctx, DateTime *t);
  int (*set_time)(void *ctx, const DateTime *t);       /* also restarts the 1 Hz prescaler */
  int (*get_flags)(void *ctx, uint8_t *flags);
  int (*clear_flags)(void *ctx, uint8_t flags);
  int (*set_alarm)(void *ctx, const AlarmPlan *plan);  /* date+hour+min, INT enabled */
  int (*disable_alarm)(void *ctx);
  int (*start_countdown)(void *ctx, uint16_t seconds); /* 1 Hz, one shot, INT enabled */
  int (*stop_countdown)(void *ctx);
} RtcPort;

typedef enum
{
  CLOCK_OK = 0,
  CLOCK_ERR_BUS,          /* RTC does not answer */
  CLOCK_ERR_POWER_LOST,   /* PORF set: time is meaningless until set again */
  CLOCK_ERR_INVALID,      /* a field out of range */
  CLOCK_ERR_NOT_SANE,     /* year < CFG_MIN_VALID_YEAR or age < CFG_MIN_AGE */
} ClockStatus;

typedef enum
{
  CLOCK_WAKE_NONE = 0,    /* the RTC did not wake us */
  CLOCK_WAKE_EVENT,       /* a real birthday / New Year midnight */
  CLOCK_WAKE_FALSE_ALARM, /* monthly alarm on the wrong month: go back to sleep */
  CLOCK_WAKE_POLL,        /* the empty-battery countdown */
} ClockWake;

typedef struct
{
  const RtcPort *rtc;
  DateTime       now;     /* last good read */
  ClockStatus    status;
} Clock;

void        clock_init(Clock *c, const RtcPort *rtc);

/* Reads time + flags and validates them. Call once per wake and then about
 * once a second while awake. */
ClockStatus clock_refresh(Clock *c);
ClockStatus clock_status(const Clock *c);
bool        clock_is_trusted(const Clock *c);           /* status == CLOCK_OK */
const DateTime *clock_now(const Clock *c);

/* Why the RTC woke us (reads and clears AF/TF). Call after clock_refresh. */
ClockWake   clock_wake_cause(Clock *c, EventKind *event);

/* Today's event, EVENT_NONE when not trusted. */
EventKind   clock_today_event(const Clock *c);
bool        clock_age(const Clock *c, uint8_t *age);

/* Sets the time (validated, must be sane), clears PORF, re-arms. */
ClockStatus clock_set(Clock *c, const DateTime *t);
/* Hidden clock fix screen: +/- whole minutes, keeps seconds. */
ClockStatus clock_adjust_minutes(Clock *c, int16_t minutes);

/* Call right before Shutdown. Arms the next-event alarm when trusted (or
 * disables it when not), and the poll countdown when `battery_empty`. */
int         clock_arm_for_sleep(Clock *c, bool battery_empty);

#endif /* APP_CLOCK_H */
