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

/* An RTC alarm wake counts as the event only this many seconds after its
 * 00:00:00 start (boot takes well under a second). */
#define CFG_EVENT_WAKE_GRACE_S  120U
/* Going to sleep this close before an event start, the 1 Hz countdown wakes
 * us instead of the date alarm, so arming can never race the alarm minute. */
#define CFG_EVENT_NEAR_S        10U

/* ------------------------------------------------------------ timing */
#define CFG_FRAME_MS            33U     /* ~30 fps */
#define CFG_IDLE_SLEEP_MS       30000U  /* no press -> goodnight -> Shutdown */
#define CFG_IDLE_SLEEP_LOW_MS   10000U  /* same, below CFG_BATT_LOW_PCT */

/* Buzzer loudness per Settings.volume: PWM high time = period >> shift
 * (1 = 50 %, the old fixed level). A magnetic buzzer gets quieter as the
 * pulse gets shorter. */
#define CFG_VOL_SHIFT_LOW       5U      /* ~3 % */
#define CFG_VOL_SHIFT_MEDIUM    3U      /* 12.5 %, the default */
#define CFG_VOL_SHIFT_HIGH      1U      /* 50 % */

/* UART log on CON5 (PA10, 115200 8N1) while awake: boot, buttons, screens,
 * power decisions and the RTC time once a second. Production build:
 * make app LOG=0 (or set this to 0). */
#ifndef CFG_UART_LOG
#define CFG_UART_LOG            1
#endif
#define CFG_CHARGE_SCREEN_MS    30000U  /* on USB: idle -> dim charging screen */
#define CFG_EMPTY_POLL_S        60U     /* at 0%: RTC wakes us to look for USB */

/* ------------------------------------------------------------ buttons */
#define CFG_DEBOUNCE_MS         30U
#define CFG_LONG_PRESS_MS       800U    /* BTN1 long = Back, skips a show */
#define CFG_SECRET_HOLD_MS      10000U  /* both held -> hidden clock fix screen */
/* Buttons sit on top of the case, top left and top right. Set to 0 if BTN1
 * turns out to be the right-hand one: the on-screen hints follow this. */
#define CFG_BTN1_IS_LEFT        1
/* A press held this long is a button squashed in a bag, not a person: it
 * stops counting as activity (the device can sleep). A BTN1 still down
 * CFG_BTN1_RELEASE_WAIT_MS into going to sleep is left out of the wake-up
 * pins, and the RTC countdown wakes us CFG_EMPTY_POLL_S later to look again. */
#define CFG_BTN_STUCK_MS        20000U
#define CFG_BTN1_RELEASE_WAIT_MS 2000U

/* ------------------------------------------------------------ battery */
#define CFG_BATT_FULL_MV        4150U   /* 100 % at rest */
#define CFG_BATT_EMPTY_MV       3300U   /* 0 % at rest: shut down for good */
#define CFG_BATT_LOW_PCT        20U     /* low battery behaviour below this */
/* Gauge model (battery.c). Measure and tune on the real board: */
#define CFG_BATT_RINT_MOHM      300U    /* cell + protection FETs + wiring */
#define CFG_BATT_CAPACITY_MAH   180U    /* LiPo on CON4 (Nika) */
#define CFG_BATT_CHARGE_MA      100U    /* MCP73831: 1000 V / R_PROG 10k (CC phase) */
/* Awake current model for the gauge's sag correction (appcore.c). Rough
 * datasheet figures: measure on the board and tune.
 *   MCU at 16 MHz with Sleep between frames, LDO, RTC          ~1.2 mA
 *   SSD1306 charge pump and driver, display on, nothing lit      ~0.6 mA
 *   every pixel lit at contrast 0xFF                             ~25 mA
 *   buzzer playing (magnetic, 50 % PWM from VDD_SW, with rests)  ~25 mA */
#define CFG_LOAD_MCU_UA         1200U
#define CFG_LOAD_OLED_BASE_UA   600U
#define CFG_LOAD_OLED_FULL_MA   25U
#define CFG_LOAD_BUZZER_MA      25U
/* Gauge behaviour, in tenths of a percent: */
#define CFG_BATT_HYST_DPCT      20U     /* shown % lags the estimate by up to 2 % */
#define CFG_BATT_REJUMP_DPCT    80U     /* rested at wake 8 % above shown: charged while off */
#define CFG_BATT_AWAKE_DPCT     20U     /* awake readings may undercut the rested one by 2 % (+ coulombs) */

/* ------------------------------------------------------------ display */
#define CFG_SCREEN_W            128
#define CFG_SCREEN_H            64
#define CFG_STATUSBAR_H         9
/* Two-colour panel: rows 0..CFG_YELLOW_ROWS-1 glow yellow, the rest blue,
 * with a thin dark gap between them. The status bar and titles live in the
 * yellow band; nothing should straddle the split. */
#define CFG_YELLOW_ROWS         16

/* ------------------------------------------------------------ ui timing */
#define CFG_UI_SLIDE_MS         150U    /* menu card slide, list highlight */
#define CFG_UI_TRANSITION_MS    150U    /* fade between screens */
#define CFG_UI_WAKE_FADE_MS     300U    /* panel fades in at wake-up */
#define CFG_UI_SLEEP_FADE_MS    500U    /* fade to black before Shutdown */
#define CFG_UI_GOODNIGHT_MS     2000U   /* yawn and "z z Z" before the fade */
#define CFG_UI_LOW_NOTICE_MS    1500U   /* low battery card at wake */
#define CFG_UI_EMPTY_ICON_MS    1000U   /* empty battery icon at 0 % */
#define CFG_UI_PLEASE_CHARGE_MS 2000U   /* "Please charge me" before the fade */
#define CFG_UI_BOW_MS           1500U   /* frog bows after a song */
#define CFG_UI_BURNIN_MS        60000U  /* charging screen moves this often */
#define CFG_UI_DIM_CONTRAST     0x01U   /* charging screen panel contrast */
#define CFG_UI_FIX_IDLE_MS      120000U /* hidden clock fix: leaves after 2 min without a press */

/* ------------------------------------------------------------ frog and shows */
#define CFG_FROG_WAKE_MS          600U    /* pop up, blink, wave */
#define CFG_FROG_BOOP_MS          1000U   /* squish, then a random reaction */
#define CFG_FROG_GOODNIGHT_MS     2000U   /* yawn, eyes close, z z Z */
#define CFG_FROG_STARTLED_MS      800U
#define CFG_FROG_BOW_MS           1500U   /* = CFG_UI_BOW_MS */
#define CFG_FROG_BLOW_MS          1600U   /* blowing out the candle */
#define CFG_FROG_DEFAULT_BEAT_MS  500U    /* dancing with no music beat */
/* The frog never draws over the status bar battery (screen pixels): */
#define CFG_FROG_KEEPOUT_X0       97
#define CFG_FROG_KEEPOUT_Y1       12

#endif /* APP_CONFIG_H */
