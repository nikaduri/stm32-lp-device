/**
 * @file    hw_board.c
 * @brief   See hw.h. Power, input and persistence workstream.
 *
 * Sleep is real Shutdown (PWR_CR1.LPMS = 1xx): the MCU draws about 16 nA,
 * RAM and registers are lost, and the only way out is a wake-up pin:
 *   WKUP1 = PA0 = BTN1, WKUP4 = PA2 = RV-3028 INT (both active low, pulled
 *   up through PWR_PUCRA with APC=1 because the board has no pull-ups).
 * BTN2 (PA15) and USB detect (PA9) are not wake-up pins, so they cannot
 * wake the device; see app/hw/LOW_POWER.md for the current budget and how
 * to measure it.
 */
#include "hw.h"
#include "board.h"
#include "sys.h"
#include "power.h"
#include "buzzer.h"
#include "adc.h"

#define BTN1_RELEASE_WAIT_MS 2000U   /* before Shutdown: let go of BTN1 */

static void wait_ms(uint32_t ms)
{
  uint32_t t0 = millis();
  while ((millis() - t0) < ms) { __WFI(); }
}

HwWake hw_boot(void)
{
  wake_t w;
  sys_clock_init();
  w = power_wake_reason(0);
  board_gpio_init();
  buzzer_init();

  /* Sleep mode between frames: stop the flash clock while the core waits
   * (it restarts by itself on the next fetch). SRAM stays clocked for DMA. */
  RCC->AHBSMENR &= ~RCC_AHBSMENR_FLASHSMEN;

  switch (w)
  {
    case WAKE_STANDBY_BTN1:
    case WAKE_SHUTDOWN_BTN1: return HW_WAKE_BTN1;
    case WAKE_STANDBY_RTC:
    case WAKE_SHUTDOWN_RTC:  return HW_WAKE_RTC;
    case WAKE_SHUTDOWN:
    case WAKE_STANDBY_OTHER:
      /* The wake-up flags did not survive: the pins tell. The pull-ups are
       * on now; PA2 has no capacitor and C6 on PA0 stayed charged. The RTC
       * holds INT low until its flag is cleared, so it wins; a BTN1 tap may
       * already be over, which still means BTN1. */
      wait_ms(1U);
      if (rtc_int_active()) { return HW_WAKE_RTC; }
      return HW_WAKE_BTN1;
    default:
      return HW_WAKE_COLD;
  }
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
  /* Sleep mode (not Stop): TIM2 keeps playing music and SysTick keeps
   * millis(). The core wakes on each 1 ms tick, checks, and sleeps again. */
  SCB->SCR &= ~SCB_SCR_SLEEPDEEP_Msk;
  while ((int32_t)(ms - millis()) > 0) { __WFI(); }
}

void hw_shutdown(void)
{
  uint32_t t0;

  buzzer_off();
  power_vdd_sw(false);   /* OLED, I2C pull-ups, buzzer supply off; I2C pins analog */

  /* A held BTN1 keeps WKUP1 low: wait for the release so the next press is
   * a clean falling edge (and the pull-up does not draw 75 uA meanwhile).
   * If it is stuck, sleep anyway: the RTC still works. */
  t0 = millis();
  while (btn1_pressed() && ((millis() - t0) < BTN1_RELEASE_WAIT_MS)) { __WFI(); }

  power_enter_shutdown();
}
