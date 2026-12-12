/**
 * @file    settime.h
 * @brief   Setting the clock over SWD (the board has no UART input).
 *
 * Owner: RTC and calendar workstream.
 *
 * `make settime` (tools/settime.py) gets the time from an NTP server,
 * converts it to Georgian time (UTC+4), and at an exact second boundary
 * writes a SetTimeMailbox into the running MCU's RAM over SWD
 * (STM32_Programmer_CLI in hot-plug mode). The awake firmware polls the
 * mailbox every frame and applies it with clock_set(). The mailbox lives in
 * a .noinit RAM section at a fixed address the tool reads from the .map.
 */
#ifndef APP_SETTIME_H
#define APP_SETTIME_H

#include <stdint.h>
#include <stdbool.h>
#include "datetime.h"

#define SETTIME_MAGIC 0x54494D45UL   /* "TIME" */

typedef struct
{
  uint32_t magic;      /* SETTIME_MAGIC while a request is pending */
  uint16_t year;
  uint8_t  month, day, hour, minute, second;
  uint8_t  pad;
  uint32_t check;      /* settime_check() of the fields above */
} SetTimeMailbox;

uint32_t settime_check(const SetTimeMailbox *m);

/* If the mailbox holds a valid, sane request: copies it to *t, clears the
 * mailbox (magic = 0) and returns true. Otherwise returns false and clears a
 * corrupt mailbox. */
bool     settime_take(SetTimeMailbox *m, DateTime *t);

#endif /* APP_SETTIME_H */
