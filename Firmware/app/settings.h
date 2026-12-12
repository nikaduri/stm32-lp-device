/**
 * @file    settings.h
 * @brief   Settings "class": what survives Shutdown, stored in the RV-3028.
 *
 * Owner: power, input and persistence workstream.
 *
 * The MCU loses all RAM in Shutdown, so state lives in the RTC, which is
 * always powered (and backed by the coin cell):
 *   - EEPROM (user area 00h..2Ah, limited write endurance): brightness and
 *     other rarely changed settings. Written only when a value changed.
 *   - User RAM (1Fh..20h, 2 bytes, unlimited writes, lost only if the RTC
 *     loses power): the battery percent and the last Christmas song.
 * A version byte + CRC-8 protects the EEPROM block; on mismatch the
 * defaults are used and the block is rewritten.
 */
#ifndef APP_SETTINGS_H
#define APP_SETTINGS_H

#include <stdint.h>
#include <stdbool.h>

typedef enum
{
  BRIGHT_LOW = 0,
  BRIGHT_MEDIUM,
  BRIGHT_HIGH,
  BRIGHT_COUNT,
} Brightness;

typedef struct
{
  Brightness brightness;      /* EEPROM */
  bool       click_sound;     /* EEPROM: 2 ms tick on each press */
  uint8_t    battery_saved;   /* user RAM 0: batt_saved(), 0xFF = unknown */
  uint8_t    last_xmas_song;  /* user RAM 1: index, so New Year never repeats */
} Settings;

/* Interface to the RTC's non-volatile areas (0 = ok, <0 = bus error).
 * Target implementation: app/hw/hw_rtc.c. */
typedef struct
{
  void *ctx;
  int (*eeprom_read)(void *ctx, uint8_t addr, uint8_t *buf, uint8_t len);
  int (*eeprom_write)(void *ctx, uint8_t addr, const uint8_t *buf, uint8_t len);
  int (*ram_read)(void *ctx, uint8_t index, uint8_t *val);    /* index 0..1 */
  int (*ram_write)(void *ctx, uint8_t index, uint8_t val);
} NvPort;

void settings_defaults(Settings *s);
/* Loads, falling back to defaults per area. Returns false if any area was
 * invalid (the caller may log it). */
bool settings_load(Settings *s, const NvPort *nv);
/* Writes what changed since the last load/save only. */
int  settings_save(Settings *s, const NvPort *nv);

#endif /* APP_SETTINGS_H */
