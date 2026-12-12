/**
 * @file    power_policy.h
 * @brief   PowerPolicy "class": when to sleep, dim, or shut down for good.
 *
 * Owner: power, input and persistence workstream. Pure logic.
 *
 * Rules (UI/UX doc, Going to sleep + Battery):
 *   - Idle = no button activity. Timeout CFG_IDLE_SLEEP_MS, or
 *     CFG_IDLE_SLEEP_LOW_MS when the battery is BATT_LOW.
 *   - Never times out while `busy` (song, show, clock fix screen); the idle
 *     time starts again when busy ends, so a show is followed by a full
 *     timeout, not an instant goodnight.
 *   - On USB (CHARGING/FULL) never sleeps; after CFG_CHARGE_SCREEN_MS idle
 *     it asks for the dim charging screen instead.
 *   - BATT_EMPTY and no USB: shut down at once (after the "please charge"
 *     animation the UI plays), busy or not.
 * pp_update() returns each non-PP_STAY action ONCE per idle stretch (an
 * edge, not a level); pp_activity() starts a new stretch. Plugging or
 * unplugging USB starts one too (someone is handling the frog, and an
 * unplug off the charging screen must still be followed by a goodnight).
 * If the UI could not take an action, pp_refused() lets it come again.
 */
#ifndef APP_POWER_POLICY_H
#define APP_POWER_POLICY_H

#include <stdint.h>
#include <stdbool.h>
#include "battery.h"

typedef enum
{
  PP_STAY = 0,
  PP_CHARGE_SCREEN,   /* switch to the dim charging screen */
  PP_GOODNIGHT,       /* play the yawn, then Shutdown (a press cancels) */
  PP_EMPTY_SHUTDOWN,  /* battery empty: "please charge", then Shutdown */
} PowerAction;

typedef struct
{
  uint32_t last_activity_ms;
  bool     charge_screen_sent;
  bool     goodnight_sent;
  bool     empty_sent;
  bool     usb_known;          /* usb holds the last state seen */
  bool     usb;
} PowerPolicy;

void        pp_init(PowerPolicy *p, uint32_t now_ms);
void        pp_activity(PowerPolicy *p, uint32_t now_ms);   /* any press */
uint32_t    pp_timeout_ms(BattState s);
PowerAction pp_update(PowerPolicy *p, uint32_t now_ms, BattState s, bool busy);
void        pp_refused(PowerPolicy *p, PowerAction a);       /* UI did not act on it */

#endif /* APP_POWER_POLICY_H */
