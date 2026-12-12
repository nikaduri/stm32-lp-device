/**
 * @file    hw_board.c
 * @brief   See hw.h. Power, input and persistence workstream.
 *
 * Skeleton: works with the bring-up drivers, but still uses Standby. The
 * workstream switches it to real Shutdown (PWR_CR1.LPMS = 1xx), checks the
 * pull-ups in Shutdown (PWR_PUCRA, APC) and measures the sleep current.
 */
#include "hw.h"
#include "board.h"
#include "sys.h"
#include "power.h"
#include "buzzer.h"
#include "adc.h"

HwWake hw_boot(void)
{
  wake_t w;
  sys_clock_init();
  w = power_wake_reason(0);
  board_gpio_init();
  buzzer_init();
  if (w == WAKE_STANDBY_BTN1) { return HW_WAKE_BTN1; }
  if (w == WAKE_STANDBY_RTC)  { return HW_WAKE_RTC; }
  return HW_WAKE_COLD;
}

void         hw_rails_on(void)      { power_vdd_sw(true); }
bool         hw_btn1_down(void)     { return btn1_pressed(); }
bool         hw_btn2_down(void)     { return btn2_pressed(); }
uint16_t     hw_vbat_mv(void)       { return (uint16_t)power_vbat_mv(); }
uint32_t     hw_millis(void)        { return millis(); }
uint32_t     hw_entropy(void)       { return (uint32_t)adc_read(ADC_CH_VREFINT, 1U) ^ (millis() << 16); }

ChargerState hw_charger(void)
{
  switch (power_chg_state())
  {
    case CHG_CHARGING: return CHARGER_CHARGING;
    case CHG_DONE:     return CHARGER_DONE;
    default:           return CHARGER_NONE;
  }
}

void hw_sleep_until(uint32_t ms)
{
  while ((int32_t)(ms - millis()) > 0) { __WFI(); }   /* SysTick wakes us every 1 ms */
}

void hw_shutdown(void)
{
  buzzer_off();
  power_vdd_sw(false);
  power_enter_standby();   /* TODO(power): Shutdown mode */
}
