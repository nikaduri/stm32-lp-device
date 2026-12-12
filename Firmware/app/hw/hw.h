/**
 * @file    hw.h
 * @brief   The target-only layer: port instances and board functions the
 *          application uses. Nothing under app/hw/ is built for the host
 *          tests; everything above it talks to hardware only through here.
 *
 * Ownership:
 *   hw_rtc.c      RTC and calendar workstream   (RtcPort, settime mailbox)
 *   hw_nv.c       power/input/persistence       (NvPort on the RV-3028)
 *   hw_board.c    power/input/persistence       (boot, rails, buttons, battery ADC, Shutdown)
 *   hw_tone.c     music workstream              (TonePort on TIM2_CH4)
 *   hw_display.c  graphics and UI workstream    (DisplayPort on the SSD1306)
 *   app_main.c    integration                   (the main loop)
 */
#ifndef APP_HW_H
#define APP_HW_H

#include <stdint.h>
#include <stdbool.h>
#include "../clock.h"
#include "../settime.h"
#include "../settings.h"
#include "../music.h"
#include "../gfx.h"
#include "../battery.h"

typedef enum
{
  HW_WAKE_COLD = 0,   /* power-on, reset pin, debugger */
  HW_WAKE_BTN1,       /* WKUP1 (PA0) */
  HW_WAKE_RTC,        /* WKUP4 (PA2): alarm or countdown, ask the Clock which */
} HwWake;

/* hw_board.c */
HwWake       hw_boot(void);                 /* clock, GPIO, wake reason; call first */
void         hw_rails_on(void);             /* VDD_SW on: OLED, buzzer and I2C usable */
bool         hw_btn1_down(void);
bool         hw_btn2_down(void);
uint16_t     hw_vbat_mv(void);              /* load switch on, ADC, off again */
ChargerState hw_charger(void);
uint32_t     hw_millis(void);
void         hw_sleep_until(uint32_t ms);   /* low-power wait (Sleep mode + SysTick) */
uint32_t     hw_entropy(void);              /* ADC noise etc. for rng seeds */
/* Rails off, wake-up pins WKUP1 (BTN1) and WKUP4 (RTC INT) armed, Shutdown
 * mode. Arm the RTC and save the settings first. Never returns. */
void         hw_shutdown(void) __attribute__((noreturn));

/* hw_rtc.c */
const RtcPort  *hw_rtc_port(void);
SetTimeMailbox *hw_settime_mailbox(void);

/* hw_nv.c */
const NvPort   *hw_nv_port(void);

/* hw_tone.c */
const TonePort *hw_tone_port(void);

/* hw_display.c */
const DisplayPort *hw_display_port(void);

#endif /* APP_HW_H */
