/**
 * @file    settime.c
 * @brief   See settime.h. The check is 32-bit FNV-1a over the 12 bytes
 *          magic (LE), year (LE), month, day, hour, minute, second, pad,
 *          the same as tools/settime.py.
 */
#include "settime.h"
#include "calendar.h"
#include <stddef.h>

_Static_assert(sizeof(SetTimeMailbox) == 16U, "settime.py expects 16 bytes");
_Static_assert(offsetof(SetTimeMailbox, year) == 4U, "settime.py layout");
_Static_assert(offsetof(SetTimeMailbox, hour) == 8U, "settime.py layout");
_Static_assert(offsetof(SetTimeMailbox, check) == 12U, "settime.py layout");

static uint32_t fnv_byte(uint32_t h, uint8_t b) { return (h ^ b) * 0x01000193UL; }

uint32_t settime_check(const SetTimeMailbox *m)
{
  uint32_t h = 0x811C9DC5UL;
  h = fnv_byte(h, (uint8_t)(m->magic));
  h = fnv_byte(h, (uint8_t)(m->magic >> 8));
  h = fnv_byte(h, (uint8_t)(m->magic >> 16));
  h = fnv_byte(h, (uint8_t)(m->magic >> 24));
  h = fnv_byte(h, (uint8_t)(m->year));
  h = fnv_byte(h, (uint8_t)(m->year >> 8));
  h = fnv_byte(h, m->month);
  h = fnv_byte(h, m->day);
  h = fnv_byte(h, m->hour);
  h = fnv_byte(h, m->minute);
  h = fnv_byte(h, m->second);
  h = fnv_byte(h, m->pad);
  return h;
}

bool settime_take(SetTimeMailbox *m, DateTime *t)
{
  /* volatile: the debugger writes this RAM behind the compiler's back */
  volatile SetTimeMailbox *v = m;
  SetTimeMailbox c;
  DateTime req;

  if (v->magic != SETTIME_MAGIC)
  {
    if (v->magic != 0U) { v->magic = 0U; }   /* power-up garbage; leave the fields alone */
    return false;
  }
  c.magic = v->magic; c.year = v->year; c.month = v->month; c.day = v->day;
  c.hour = v->hour; c.minute = v->minute; c.second = v->second; c.pad = v->pad; c.check = v->check;
  v->magic = 0U;

  if ((c.pad != 0U) || (c.check != settime_check(&c))) { return false; }
  req.year = c.year; req.month = c.month; req.day = c.day;
  req.hour = c.hour; req.minute = c.minute; req.second = c.second;
  if (!cal_time_is_sane(&req)) { return false; }
  *t = req;
  return true;
}
