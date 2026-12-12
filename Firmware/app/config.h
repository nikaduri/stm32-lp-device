/**
 * @file    config.h
 * @brief   Product constants for the application firmware (the frog device).
 *
 * Every module reads its tunable numbers from here, so the behaviour the
 * UI/UX doc describes can be changed in one place. Pure C, no hardware
 * headers: this file is compiled into the host unit tests too.
 */
#ifndef APP_CONFIG_H
#define APP_CONFIG_H

/* ------------------------------------------------------------ people/dates */
#define CFG_BIRTH_YEAR          2004U   /* Tato */
#define CFG_BIRTHDAY_MONTH      12U
#define CFG_BIRTHDAY_DAY        24U
#define CFG_NEWYEAR_MONTH       1U
#define CFG_NEWYEAR_DAY         1U

/* The RTC keeps Georgian local time (UTC+4, no daylight saving since 2005).
 * Any RTC year below this, or an age below CFG_MIN_AGE, means the clock is
 * wrong: the clock error screen shows and no show is ever played. */
#define CFG_MIN_VALID_YEAR      2026U
#define CFG_MAX_VALID_YEAR      2099U   /* RV-3028 year register is 00..99 */
#define CFG_MIN_AGE             22U
#define CFG_UTC_OFFSET_MIN      240     /* used only by the settime tool */

/* ------------------------------------------------------------ timing */
#define CFG_FRAME_MS            33U     /* ~30 fps */
#define CFG_IDLE_SLEEP_MS       30000U  /* no press -> goodnight -> Shutdown */
#define CFG_IDLE_SLEEP_LOW_MS   10000U  /* same, below CFG_BATT_LOW_PCT */
#define CFG_CHARGE_SCREEN_MS    30000U  /* on USB: idle -> dim charging screen */
#define CFG_EMPTY_POLL_S        60U     /* at 0%: RTC wakes us to look for USB */

/* ------------------------------------------------------------ buttons */
#define CFG_DEBOUNCE_MS         30U
#define CFG_LONG_PRESS_MS       800U    /* BTN1 long = Back, skips a show */
#define CFG_SECRET_HOLD_MS      10000U  /* both held -> hidden clock fix screen */
/* Buttons sit on top of the case, top left and top right. Set to 0 if BTN1
 * turns out to be the right-hand one: the on-screen hints follow this. */
#define CFG_BTN1_IS_LEFT        1

/* ------------------------------------------------------------ battery */
#define CFG_BATT_FULL_MV        4150U   /* 100 % at rest */
#define CFG_BATT_EMPTY_MV       3300U   /* 0 % at rest: shut down for good */
#define CFG_BATT_LOW_PCT        20U     /* low battery behaviour below this */
/* Gauge model (battery.c). Measure and tune on the real board: */
#define CFG_BATT_RINT_MOHM      300U    /* cell + protection FETs + wiring */
#define CFG_BATT_CAPACITY_MAH   300U    /* LiPo on CON4 */
#define CFG_BATT_CHARGE_MA      100U    /* MCP73831 PROG current (CC phase) */
/* Gauge behaviour, in tenths of a percent: */
#define CFG_BATT_HYST_DPCT      20U     /* shown % lags the estimate by up to 2 % */
#define CFG_BATT_REJUMP_DPCT    80U     /* rested at wake 8 % above shown: charged while off */
#define CFG_BATT_AWAKE_DPCT     20U     /* awake readings may undercut the rested one by 2 % (+ coulombs) */

/* ------------------------------------------------------------ display */
#define CFG_SCREEN_W            128
#define CFG_SCREEN_H            64
#define CFG_STATUSBAR_H         9

#endif /* APP_CONFIG_H */
