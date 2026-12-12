/**
 * @file    power_policy.c
 * @brief   See power_policy.h.
 */
#include "power_policy.h"
#include "config.h"

void pp_init(PowerPolicy *p, uint32_t now_ms)
{
  pp_activity(p, now_ms);
}

void pp_activity(PowerPolicy *p, uint32_t now_ms)
{
  p->last_activity_ms   = now_ms;
  p->charge_screen_sent = false;
  p->goodnight_sent     = false;
  p->empty_sent         = false;
}

void pp_refused(PowerPolicy *p, PowerAction a)
{
  if (a == PP_CHARGE_SCREEN) { p->charge_screen_sent = false; }
  if (a == PP_GOODNIGHT)     { p->goodnight_sent = false; }
  if (a == PP_EMPTY_SHUTDOWN) { p->empty_sent = false; }
}

uint32_t pp_timeout_ms(BattState s)
{
  return (s == BATT_LOW) ? CFG_IDLE_SLEEP_LOW_MS : CFG_IDLE_SLEEP_MS;
}

PowerAction pp_update(PowerPolicy *p, uint32_t now_ms, BattState s, bool busy)
{
  uint32_t idle;
  bool usb = (s == BATT_CHARGING) || (s == BATT_FULL);

  if (p->usb_known && (usb != p->usb)) { pp_activity(p, now_ms); }
  p->usb_known = true;
  p->usb = usb;

  if (s == BATT_EMPTY)
  {
    if (p->empty_sent) { return PP_STAY; }
    p->empty_sent = true;
    return PP_EMPTY_SHUTDOWN;
  }

  if (busy)
  {
    /* busy (song, show, clock fix) counts like activity: when it ends, a
     * new idle stretch starts, even if goodnight was sent before it began */
    p->last_activity_ms   = now_ms;
    p->charge_screen_sent = false;
    p->goodnight_sent     = false;
    return PP_STAY;
  }
  idle = (uint32_t)(now_ms - p->last_activity_ms);

  if (usb)
  {
    if (p->charge_screen_sent || (idle < CFG_CHARGE_SCREEN_MS)) { return PP_STAY; }
    p->charge_screen_sent = true;
    return PP_CHARGE_SCREEN;
  }

  if (p->goodnight_sent || (idle < pp_timeout_ms(s))) { return PP_STAY; }
  p->goodnight_sent = true;
  return PP_GOODNIGHT;
}
