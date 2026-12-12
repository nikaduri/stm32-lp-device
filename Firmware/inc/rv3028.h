/**
 * @file    rv3028.h
 * @brief   Minimal driver for the Micro Crystal RV-3028-C7 RTC (U2) on I2C1.
 *
 * Board wiring (Sheet1): SCL=PB6, SDA=PB7, INT=PA2 (open drain, active low,
 * no external pull-up, so the MCU pull-up is used). VDD=+3 V (always on).
 * VBACKUP=RTC_1.5V coin cell (BT1, top board).
 * Functions return 0 on success, <0 on I2C error.
 * NOTE: the I2C pull-ups R4/R5 go to VDD_SW, so VDD_SW (PA4) must be ON
 * before any I2C access.

 */
#ifndef RV3028_H
#define RV3028_H

#include <stdint.h>
#include <stdbool.h>

#define RV3028_I2C_ADDR      0x52U          /* 7-bit */

/* Registers */
#define RV3028_REG_SECONDS   0x00U
#define RV3028_REG_MINUTES   0x01U
#define RV3028_REG_HOURS     0x02U
#define RV3028_REG_WEEKDAY   0x03U
#define RV3028_REG_DATE      0x04U
#define RV3028_REG_MONTH     0x05U
#define RV3028_REG_YEAR      0x06U
#define RV3028_REG_ALM_MIN   0x07U
#define RV3028_REG_ALM_HOUR  0x08U
#define RV3028_REG_ALM_WDAY  0x09U
#define RV3028_REG_TIMER0    0x0AU
#define RV3028_REG_TIMER1    0x0BU
#define RV3028_REG_STATUS    0x0EU
#define RV3028_REG_CTRL1     0x0FU
#define RV3028_REG_CTRL2     0x10U
#define RV3028_REG_EEADDR    0x25U
#define RV3028_REG_EEDATA    0x26U
#define RV3028_REG_EECMD     0x27U
#define RV3028_REG_ID        0x28U
#define RV3028_REG_EE_CLKOUT 0x35U
#define RV3028_REG_EE_BACKUP 0x37U

/* Status (0Eh) */
#define RV3028_STATUS_EEBUSY 0x80U
#define RV3028_STATUS_CLKF   0x40U
#define RV3028_STATUS_BSF    0x20U
#define RV3028_STATUS_UF     0x10U
#define RV3028_STATUS_TF     0x08U
#define RV3028_STATUS_AF     0x04U
#define RV3028_STATUS_EVF    0x02U
#define RV3028_STATUS_PORF   0x01U

/* Control 1 (0Fh) */
#define RV3028_CTRL1_TRPT    0x80U
#define RV3028_CTRL1_WADA    0x20U
#define RV3028_CTRL1_USEL    0x10U
#define RV3028_CTRL1_EERD    0x08U
#define RV3028_CTRL1_TE      0x04U
#define RV3028_CTRL1_TD_MASK 0x03U
#define RV3028_CTRL1_TD_1HZ  0x02U

/* Control 2 (10h) */
#define RV3028_CTRL2_TIE     0x10U
#define RV3028_CTRL2_AIE     0x08U
#define RV3028_CTRL2_12_24   0x02U

/* EEPROM Clkout (35h) */
#define RV3028_CLK_CLKOE     0x80U
#define RV3028_CLK_FD_MASK   0x07U
#define RV3028_CLK_FD_OFF    0x07U   /* FD = 111: CLKOUT static LOW */
/* EEPROM Backup (37h) */
#define RV3028_BKP_BSIE      0x40U
#define RV3028_BKP_TCE       0x20U
#define RV3028_BKP_FEDE      0x10U
#define RV3028_BKP_BSM_MASK  0x0CU
#define RV3028_BKP_BSM_DSM   0x04U   /* Direct switching: VBACKUP used when VDD < VBACKUP */

typedef struct
{
  uint8_t  sec;     /* 0..59 */
  uint8_t  min;     /* 0..59 */
  uint8_t  hour;    /* 0..23 */
  uint8_t  weekday; /* 0..6  */
  uint8_t  date;    /* 1..31 */
  uint8_t  month;   /* 1..12 */
  uint16_t year;    /* 2000..2099 */
} RV3028_Time;

int               RV3028_Read(uint8_t reg, uint8_t *buf, uint16_t len);
int               RV3028_Write(uint8_t reg, const uint8_t *buf, uint16_t len);
int               RV3028_ReadReg(uint8_t reg, uint8_t *val);
int               RV3028_WriteReg(uint8_t reg, uint8_t val);
int               RV3028_UpdateBits(uint8_t reg, uint8_t mask, uint8_t val);

bool              RV3028_IsPresent(void);
int               RV3028_GetTime(RV3028_Time *t);
int               RV3028_SetTime(const RV3028_Time *t);
int               RV3028_ClearStatus(uint8_t flags);

/* Sets 24 h mode, the backup switchover for the 1.5 V cell (DSM, trickle
 * charge OFF) and turns CLKOUT off (it is unused and costs ~1 uA). Writes
 * the EEPROM only when a stored value differs.
 * *eeprom_written is set to true when the EEPROM was updated. */
int               RV3028_ConfigureBackup(bool *eeprom_written);

/* One-shot countdown timer on 1 Hz clock: INT goes low after `seconds`. */
int               RV3028_StartCountdown(uint16_t seconds);
int               RV3028_StopCountdown(void);

/* Date alarm (fires when date, hour and minute match). The RV-3028 has no
 * month field in its alarm, so for a yearly event the firmware wakes once a
 * month on that date and checks the month itself. */
int               RV3028_SetDateAlarm(uint8_t date, uint8_t hour, uint8_t min);
int               RV3028_DisableAlarm(void);

/* Parses __DATE__ / __TIME__ into t (used to seed the clock on first power-up). */
void RV3028_TimeFromBuild(RV3028_Time *t);

#endif /* RV3028_H */
