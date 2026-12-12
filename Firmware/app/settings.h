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

/* EEPROM layout (user EEPROM, from SETTINGS_EE_ADDR):
 *   +0 version (SETTINGS_VERSION)  +1 brightness
 *   +2 flags: bit0 click (interaction sounds), bits 1..2 volume code
 *      (0 = medium, 1 = high, 2 = low, so blocks saved before the volume
 *      existed read as medium; 3 is invalid)
 *   +3 CRC-8 (poly 0x07, init 0xFF) over +0..+2
 * User RAM holds each value bit-inverted, so the 00h the RV-3028 puts there
 * after losing power reads back as 0xFF = unknown. */
#define SETTINGS_EE_ADDR      0x00U
#define SETTINGS_EE_SIZE      4U
#define SETTINGS_VERSION      0x01U
#define SETTINGS_FLAG_CLICK   0x01U
#define SETTINGS_VOL_SHIFT    1U
#define SETTINGS_VOL_MASK     0x06U
#define SETTINGS_KNOWN_EE     0x01U
#define SETTINGS_KNOWN_RAM0   0x02U
#define SETTINGS_KNOWN_RAM1   0x04U

typedef enum
{
  BRIGHT_LOW = 0,
  BRIGHT_MEDIUM,
  BRIGHT_HIGH,
  BRIGHT_COUNT,
} Brightness;

typedef enum
{
  VOL_LOW = 0,
  VOL_MEDIUM,
  VOL_HIGH,
  VOL_COUNT,
} Volume;

typedef struct
{
  Brightness brightness;      /* EEPROM */
  bool       click_sound;     /* EEPROM: interaction sounds (press click, boop giggle) */
  Volume     volume;          /* EEPROM: buzzer loudness for everything */
  uint8_t    battery_saved;   /* user RAM 0: batt_saved(), 0xFF = unknown */
  uint8_t    last_xmas_song;  /* user RAM 1: index, so New Year never repeats */
  struct
  {
    uint8_t ee[SETTINGS_EE_SIZE];  /* EEPROM block as last read/written */
    uint8_t ram[2];                /* user RAM bytes as last read/written */
    uint8_t known;                 /* SETTINGS_KNOWN_* bits: shadow matches the chip */
  } priv;                          /* owned by settings.c */
} Settings;

/* Interface to the RTC's non-volatile areas (0 = ok, <0 = bus error).
 * Target implementation: app/hw/hw_nv.c. */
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
/* Writes what changed since the last load/save only: in the EEPROM just the
 * bytes that differ (each EEPROM byte write takes about 16 ms and wears the
 * cell). Returns 0, or the first port error (the rest is still tried). */
int  settings_save(Settings *s, const NvPort *nv);

uint8_t settings_crc8(const uint8_t *buf, uint8_t len);

#endif /* APP_SETTINGS_H */
