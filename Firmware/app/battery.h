/**
 * @file    battery.h
 * @brief   BatteryGauge "class": voltage -> percent, charging, low/empty.
 *
 * Owner: battery workstream. Pure logic, no hardware: the caller passes in
 * millivolts and the charger state.
 *
 * Agreed behaviour (UI/UX doc, Battery section):
 *   - 100 % = CFG_BATT_FULL_MV and 0 % = CFG_BATT_EMPTY_MV at rest, with a
 *     LiPo open-circuit-voltage curve in between (not linear).
 *   - The most trusted reading is the rested one, taken at wake-up before
 *     the OLED and buzzer turn on. While awake, readings under load are
 *     corrected for the sag of the estimated load current.
 *   - Not charging: the shown percent only goes down (hysteresis, no jitter).
 *   - Charging: estimated percent that only goes up, capped at 99 %; 100 %
 *     only when the charger reports done.
 *   - The percent survives Shutdown through batt_saved() / batt_init().
 */
#ifndef APP_BATTERY_H
#define APP_BATTERY_H

#include <stdint.h>
#include <stdbool.h>

typedef enum
{
  CHARGER_NONE = 0,   /* no USB */
  CHARGER_CHARGING,   /* USB, MCP73831 STAT low */
  CHARGER_DONE,       /* USB, STAT high */
} ChargerState;

typedef enum
{
  BATT_NORMAL = 0,    /* >= CFG_BATT_LOW_PCT */
  BATT_LOW,           /* below CFG_BATT_LOW_PCT: 10 s sleep, brightness locked low */
  BATT_EMPTY,         /* 0 %: shut down, poll for USB */
  BATT_CHARGING,      /* USB connected, charging */
  BATT_FULL,          /* USB connected, charger done */
} BattState;

#define BATT_SAVED_UNKNOWN 0xFFU

typedef struct
{
  uint8_t      percent;     /* shown value 0..100 */
  BattState    state;
  ChargerState charger;
  uint16_t     last_mv;
  /* private, owned by battery.c (levels in 1/1000 %) */
  struct
  {
    uint32_t level_m;     /* gauge level: falls when discharging, rises when charging */
    uint32_t floor_m;     /* awake: lowest level the loaded readings may push to */
    uint32_t last_ms;     /* time of the previous loaded reading */
    uint16_t filt_mv4;    /* filtered open-circuit voltage, mV x 4 */
    uint8_t  flags;
    uint8_t  counts;      /* low nibble: empty streak, high nibble: glitch streak */
  } priv;
} BatteryGauge;

/* saved = the value batt_saved() returned before the last Shutdown, or
 * BATT_SAVED_UNKNOWN after a cold boot. */
void      batt_init(BatteryGauge *g, uint8_t saved);

/* Rested reading at wake-up (OLED and buzzer still off). */
void      batt_update_rested(BatteryGauge *g, uint16_t vbat_mv, ChargerState chg);

/* Reading while awake; load_ma = estimated current at that moment
 * (OLED brightness, buzzer on/off). Call about once a second. */
void      batt_update_loaded(BatteryGauge *g, uint16_t vbat_mv, uint16_t load_ma,
                             ChargerState chg, uint32_t now_ms);

uint8_t   batt_percent(const BatteryGauge *g);
BattState batt_state(const BatteryGauge *g);
bool      batt_usb(const BatteryGauge *g);     /* CHARGING or FULL */
uint8_t   batt_saved(const BatteryGauge *g);   /* store this before Shutdown */

/* The OCV curve alone, exposed for tests: rested mV -> 0..100. */
uint8_t   batt_ocv_to_percent(uint16_t mv);

#endif /* APP_BATTERY_H */
