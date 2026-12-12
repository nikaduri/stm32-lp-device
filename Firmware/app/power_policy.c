/**
 * @file    power_policy.c
 * @brief   See power_policy.h. STUB: power, input and persistence workstream.
 */
#include "power_policy.h"
#include "config.h"

void        pp_init(PowerPolicy *p, uint32_t now_ms)     { p->last_activity_ms = now_ms; p->charge_screen_sent = false; }
void        pp_activity(PowerPolicy *p, uint32_t now_ms) { p->last_activity_ms = now_ms; p->charge_screen_sent = false; }
uint32_t    pp_timeout_ms(BattState s)                   { (void)s; return CFG_IDLE_SLEEP_MS; }
PowerAction pp_update(PowerPolicy *p, uint32_t now_ms, BattState s, bool busy)
{
  (void)p; (void)now_ms; (void)s; (void)busy; return PP_STAY;
}
