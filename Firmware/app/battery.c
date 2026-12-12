/**
 * @file    battery.c
 * @brief   See battery.h. STUB: battery workstream.
 */
#include "battery.h"
#include <string.h>

void      batt_init(BatteryGauge *g, uint8_t saved)
{
  memset(g, 0, sizeof(*g));
  g->percent = (saved <= 100U) ? saved : 50U;
  g->state = BATT_NORMAL;
}
void      batt_update_rested(BatteryGauge *g, uint16_t mv, ChargerState chg) { g->last_mv = mv; g->charger = chg; }
void      batt_update_loaded(BatteryGauge *g, uint16_t mv, uint16_t load_ma, ChargerState chg, uint32_t now_ms)
{
  (void)load_ma; (void)now_ms; g->last_mv = mv; g->charger = chg;
}
uint8_t   batt_percent(const BatteryGauge *g)   { return g->percent; }
BattState batt_state(const BatteryGauge *g)     { return g->state; }
bool      batt_usb(const BatteryGauge *g)       { return g->charger != CHARGER_NONE; }
uint8_t   batt_saved(const BatteryGauge *g)     { return g->percent; }
uint8_t   batt_ocv_to_percent(uint16_t mv)      { (void)mv; return 0U; }
