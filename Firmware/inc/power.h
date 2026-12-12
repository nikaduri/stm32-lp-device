/**
 * @file    power.h
 * @brief   Board GPIO setup, power rails, battery/charger sensing, buttons,
 *          wake-up source, Standby and Shutdown entry.
 *
 * Power tree (Sheet1/Sheet2):
 *   USB-C J1 -> VBUS_5V -> MCP73831 charger U7 -> VBAT (Li-ion on CON4,
 *   protected by BQ29700 U6 + FDC6305N).
 *   VBAT -> TPS7A0230 LDO U5 -> +3 V (MCU, RV-3028). Always on.
 *   +3 V -> TPS22860 U4 (ON = PA4) -> VDD_SW: OLED, I2C pull-ups R4/R5, buzzer.
 *   VBAT -> TPS22860 U3 (ON = PA5) -> R2/R3 100k/100k -> PA6 (ADC1_IN10).
 *   VBUS_5V -> R18/R19 100k/100k -> PA9 (about 2.5 V when USB is plugged).
 *   U7 STAT -> R17 100k -> PB0, R16 100k to GND. LD1 lights while charging.
 *   Both load switches have 1M pull-downs (R6, R7): OFF during Standby.
 */
#ifndef POWER_H
#define POWER_H

#include <stdint.h>
#include <stdbool.h>

typedef enum
{
  CHG_NO_USB = 0,     /* VBUS absent */
  CHG_CHARGING,       /* VBUS present, STAT low (LD1 on) */
  CHG_DONE,           /* VBUS present, STAT high */
  CHG_INCONSISTENT,   /* STAT high without VBUS: check R16..R19 / U7 */
} chg_state_t;

typedef enum
{
  WAKE_POWER_ON = 0,  /* cold boot, reset pin or other reset */
  WAKE_STANDBY_BTN1,  /* left Standby through WKUP1 (PA0, BTN1) */
  WAKE_STANDBY_RTC,   /* left Standby through WKUP4 (PA2, RTC INT) */
  WAKE_STANDBY_OTHER, /* left Standby, no wake-up flag set */
  WAKE_SHUTDOWN_BTN1, /* left Shutdown, WUF1 survived */
  WAKE_SHUTDOWN_RTC,  /* left Shutdown, WUF4 survived */
  WAKE_SHUTDOWN,      /* left Shutdown, source unknown: look at PA0 / PA2 */
} wake_t;

void        board_gpio_init(void);       /* all board pins to their run-mode state */

wake_t      power_wake_reason(uint32_t *rcc_csr);  /* call first; clears the flags */
const char *power_wake_str(wake_t w);

void        power_vdd_sw(bool on);       /* PA4; re-inits I2C1 after switching on */
bool        power_vdd_sw_is_on(void);
uint32_t    power_vbat_mv(void);         /* PA5 on, measure PA6 x2, PA5 off */

bool        power_usb_present(void);
bool        power_chg_stat_high(void);
chg_state_t power_chg_state(void);
const char *power_chg_str(chg_state_t s);

bool        btn1_pressed(void);          /* PA0, active low */
bool        btn2_pressed(void);          /* PA15, active low */
bool        rtc_int_active(void);        /* PA2, active low */

/* Standby, wake on BTN1 (WKUP1 low) or RTC INT (WKUP4 low). PA0/PA2 pull-ups
 * are kept through PWR_PUCRA. Turn VDD_SW off and arm the RTC first.
 * Wake-up is a reset, so this never returns. */
void        power_enter_standby(void) __attribute__((noreturn));

/* Shutdown (LPMS = 1xx, the lowest mode: no BOR, no SRAM, about 16 nA for
 * the MCU), same wake-up pins and held pull-ups as Standby. Exit is a reset
 * that clears PWR_SR1, so a marker in TAMP_BKP0R (kept in Shutdown) tells
 * power_wake_reason() that the reset was a Shutdown exit. Never returns. */
void        power_enter_shutdown(void) __attribute__((noreturn));
/* Same, but with btn1_wake false only the RTC INT can wake (BTN1 is held
 * down, so WKUP1 would wake us at once). The marker then makes
 * power_wake_reason() report WAKE_SHUTDOWN_RTC. */
void        power_enter_shutdown_ex(bool btn1_wake) __attribute__((noreturn));

#endif /* POWER_H */
