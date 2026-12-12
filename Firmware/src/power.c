/**
 * @file    power.c
 * @brief   See power.h.
 */
#include "power.h"
#include "board.h"
#include "gpio.h"
#include "sys.h"
#include "adc.h"
#include "i2c.h"
#include "log.h"

#define VBAT_DIVIDER   2UL     /* R2 = R3 = 100k */
#define VBAT_SETTLE_MS 10U     /* U3 turn-on + C2 10 nF through 50k */
#define SHUTDOWN_MAGIC 0x53485554UL   /* "SHUT" in TAMP_BKP0R */
#define SHUTDOWN_RTC_ONLY_MAGIC 0x53485452UL   /* "SHTR": BTN1 was not a wake-up pin */

/* Waits in Sleep mode (SysTick wakes the core every 1 ms) instead of
 * spinning: same timing as delay_ms() at a fraction of the current. */
static void sleep_ms(uint32_t ms)
{
  uint32_t t0 = millis();
  while ((millis() - t0) < ms) { __WFI(); }
}

static void backup_write(uint32_t v)
{
  RCC->APBENR1 |= RCC_APBENR1_PWREN | RCC_APBENR1_RTCAPBEN;
  PWR->CR1 |= PWR_CR1_DBP;
  TAMP->BKP0R = v;
  PWR->CR1 &= ~PWR_CR1_DBP;
}

void board_gpio_init(void)
{
  RCC->IOPENR  |= RCC_IOPENR_GPIOAEN | RCC_IOPENR_GPIOBEN;
  RCC->APBENR1 |= RCC_APBENR1_PWREN;

  /* Outputs, off/idle first, then mode. */
  gpio_clr(VDD_SW_EN_PORT, VDD_SW_EN_PIN);
  gpio_mode(VDD_SW_EN_PORT, VDD_SW_EN_PIN, GPIO_OUT);
  gpio_clr(VBAT_MEAS_EN_PORT, VBAT_MEAS_EN_PIN);
  gpio_mode(VBAT_MEAS_EN_PORT, VBAT_MEAS_EN_PIN, GPIO_OUT);
  gpio_set(OLED_CS_PORT, OLED_CS_PIN);
  gpio_mode(OLED_CS_PORT, OLED_CS_PIN, GPIO_OUT);
  gpio_clr(OLED_DC_PORT, OLED_DC_PIN);
  gpio_mode(OLED_DC_PORT, OLED_DC_PIN, GPIO_OUT);

  /* Inputs with internal pull-ups (no external ones on the board). */
  gpio_pull(BTN1_PORT, BTN1_PIN, GPIO_PU);
  gpio_mode(BTN1_PORT, BTN1_PIN, GPIO_IN);
  gpio_pull(BTN2_PORT, BTN2_PIN, GPIO_PU);
  gpio_mode(BTN2_PORT, BTN2_PIN, GPIO_IN);
  gpio_pull(RTC_INT_PORT, RTC_INT_PIN, GPIO_PU);
  gpio_mode(RTC_INT_PORT, RTC_INT_PIN, GPIO_IN);

  /* Inputs driven by dividers. */
  gpio_pull(USB_5V_DET_PORT, USB_5V_DET_PIN, GPIO_NOPULL);
  gpio_mode(USB_5V_DET_PORT, USB_5V_DET_PIN, GPIO_IN);
  gpio_pull(CHG_STAT_PORT, CHG_STAT_PIN, GPIO_NOPULL);
  gpio_mode(CHG_STAT_PORT, CHG_STAT_PIN, GPIO_IN);

  gpio_mode(VBAT_ADC_PORT, VBAT_ADC_PIN, GPIO_ANALOG);
}

/* ---------------------------------------------------------------- wake */

wake_t power_wake_reason(uint32_t *rcc_csr)
{
  wake_t w = WAKE_POWER_ON;

  RCC->APBENR1 |= RCC_APBENR1_PWREN | RCC_APBENR1_RTCAPBEN;
  if (rcc_csr != 0) { *rcc_csr = RCC->CSR; }

  if ((PWR->SR1 & PWR_SR1_SBF) != 0U)
  {
    if ((PWR->SR1 & PWR_SR1_WUF1) != 0U)      { w = WAKE_STANDBY_BTN1; }
    else if ((PWR->SR1 & PWR_SR1_WUF4) != 0U) { w = WAKE_STANDBY_RTC; }
    else                                      { w = WAKE_STANDBY_OTHER; }
  }
  else if (TAMP->BKP0R == SHUTDOWN_RTC_ONLY_MAGIC)
  {
    /* Only WKUP4 was armed: whatever the flags say, it was the RTC (or a
     * refused entry, which the caller handles like any RTC wake). */
    w = WAKE_SHUTDOWN_RTC;
  }
  else if (TAMP->BKP0R == SHUTDOWN_MAGIC)
  {
    /* Shutdown exit resets PWR_SR1 on most parts; use the flags if they
     * survived, otherwise the caller looks at the pins. */
    if ((PWR->SR1 & PWR_SR1_WUF1) != 0U)      { w = WAKE_SHUTDOWN_BTN1; }
    else if ((PWR->SR1 & PWR_SR1_WUF4) != 0U) { w = WAKE_SHUTDOWN_RTC; }
    else                                      { w = WAKE_SHUTDOWN; }
  }
  if (TAMP->BKP0R != 0U) { backup_write(0U); }   /* a reset pin press is a cold boot again */
  PWR->SCR = PWR_SCR_CSBF | PWR_SCR_CWUF1 | PWR_SCR_CWUF2 | PWR_SCR_CWUF3 | PWR_SCR_CWUF4
           | PWR_SCR_CWUF5 | PWR_SCR_CWUF7;
  RCC->CSR |= RCC_CSR_RMVF;

  /* Standby-only settings are not wanted in Run mode. */
  PWR->CR3 &= ~(PWR_CR3_APC | PWR_CR3_EWUP1 | PWR_CR3_EWUP4);
  return w;
}

const char *power_wake_str(wake_t w)
{
  switch (w)
  {
    case WAKE_STANDBY_BTN1:  return "STANDBY->BTN1";
    case WAKE_STANDBY_RTC:   return "STANDBY->RTC";
    case WAKE_STANDBY_OTHER: return "STANDBY->?";
    case WAKE_SHUTDOWN_BTN1: return "SHUTDOWN->BTN1";
    case WAKE_SHUTDOWN_RTC:  return "SHUTDOWN->RTC";
    case WAKE_SHUTDOWN:      return "SHUTDOWN->?";
    default:                 return "POWER-ON/RESET";
  }
}

/* ---------------------------------------------------------------- rails */

void power_vdd_sw(bool on)
{
  if (!on) { i2c_deinit(); }   /* don't drive the bus into an unpowered RTC pull-up net */
  gpio_write(VDD_SW_EN_PORT, VDD_SW_EN_PIN, on);
  sleep_ms(on ? 20U : 5U);     /* TPS22860 rise is about 1 ms; OLED RC reset is slower */
  if (on) { i2c_init(); }      /* PE toggle: clean state after the bus was low */
}

bool power_vdd_sw_is_on(void) { return gpio_out_state(VDD_SW_EN_PORT, VDD_SW_EN_PIN); }

uint32_t power_vbat_mv(void)
{
  uint32_t vdda = adc_vdda_mv();
  uint32_t raw;
  if (vdda == 0U) { return 0U; }
  gpio_set(VBAT_MEAS_EN_PORT, VBAT_MEAS_EN_PIN);
  sleep_ms(VBAT_SETTLE_MS);
  raw = adc_read(VBAT_ADC_CH, 8U);
  gpio_clr(VBAT_MEAS_EN_PORT, VBAT_MEAS_EN_PIN);
  return adc_raw_to_mv(raw, vdda) * VBAT_DIVIDER;
}

/* ---------------------------------------------------------------- charger */

bool power_usb_present(void) { return gpio_read(USB_5V_DET_PORT, USB_5V_DET_PIN); }

bool power_chg_stat_high(void)
{
  /* STAT high = VBAT through 100k/100k, about 2.1 V at 4.2 V: right at
   * VIH(min) for VDD = 3.0 V. If it reads wrong on hardware, sample PB0 with
   * the ADC (ADC1_IN17) instead. */
  return gpio_read(CHG_STAT_PORT, CHG_STAT_PIN);
}

chg_state_t power_chg_state(void)
{
  bool usb = power_usb_present(), stat = power_chg_stat_high();
  if (!usb) { return stat ? CHG_INCONSISTENT : CHG_NO_USB; }
  return stat ? CHG_DONE : CHG_CHARGING;
}

const char *power_chg_str(chg_state_t s)
{
  switch (s)
  {
    case CHG_NO_USB:   return "no USB";
    case CHG_CHARGING: return "charging";
    case CHG_DONE:     return "charged";
    default:           return "STAT?";
  }
}

/* ---------------------------------------------------------------- inputs */

bool btn1_pressed(void)   { return !gpio_read(BTN1_PORT, BTN1_PIN); }
bool btn2_pressed(void)   { return !gpio_read(BTN2_PORT, BTN2_PIN); }
bool rtc_int_active(void) { return !gpio_read(RTC_INT_PORT, RTC_INT_PIN); }

/* ---------------------------------------------------------------- standby */

void power_enter_standby(void)
{
  log_flush();
  adc_deinit();

  RCC->APBENR1 |= RCC_APBENR1_PWREN;

  /* Keep BTN1 and RTC INT pulled up while the I/Os are off. */
  PWR->PUCRA = PWR_PUCRA_PU0 | PWR_PUCRA_PU2;
  PWR->PDCRA = 0U;
  PWR->CR3  |= PWR_CR3_APC;

  /* Wake-up pins 1 and 4, low level / falling edge. */
  PWR->CR3 &= ~(PWR_CR3_EWUP1 | PWR_CR3_EWUP4);
  PWR->CR4 |= PWR_CR4_WP1 | PWR_CR4_WP4;
  PWR->CR3 |= PWR_CR3_EWUP1 | PWR_CR3_EWUP4;
  PWR->SCR  = PWR_SCR_CWUF1 | PWR_SCR_CWUF4 | PWR_SCR_CSBF;

  /* LPMS = 011: Standby */
  PWR->CR1 = (PWR->CR1 & ~PWR_CR1_LPMS) | PWR_CR1_LPMS_1 | PWR_CR1_LPMS_0;
  SCB->SCR |= SCB_SCR_SLEEPDEEP_Msk;
  __DSB();
  __WFI();

  for (;;) { }   /* only reached if Standby entry failed */
}

/* ---------------------------------------------------------------- shutdown */

void power_enter_shutdown(void) { power_enter_shutdown_ex(true); }

void power_enter_shutdown_ex(bool btn1_wake)
{
  log_flush();
  adc_deinit();
  __disable_irq();

  RCC->APBENR1 |= RCC_APBENR1_PWREN | RCC_APBENR1_RTCAPBEN;
  backup_write(btn1_wake ? SHUTDOWN_MAGIC : SHUTDOWN_RTC_ONLY_MAGIC);

  /* Pulls held in Shutdown (the GPIO registers are off):
   *   PA0 BTN1 and PA2 RTC INT up: the wake-up pins idle high, and there is
   *     no external pull-up on either. 0 A while nothing pulls them low.
   *   PA3 buzzer gate, PA4 VDD_SW_EN, PA5 VBAT_MEAS_EN down: they already
   *     have 1M pull-downs, this just makes "off" certain. Nothing drives
   *     them, so no current.
   * Everything else stays floating (Hi-Z, input buffers off in Shutdown).
   * A held BTN1 that is not a wake-up pin gets no pull-up: it would draw
   * about 75 uA into the button for the whole sleep. */
  PWR->PUCRA = (btn1_wake ? PWR_PUCRA_PU0 : 0U) | PWR_PUCRA_PU2;
  PWR->PDCRA = PWR_PDCRA_PD3 | PWR_PDCRA_PD4 | PWR_PDCRA_PD5;
  PWR->PUCRB = 0U;
  PWR->PDCRB = 0U;
  PWR->CR3  |= PWR_CR3_APC;

  /* Debug in low-power modes keeps clocks alive: off. */
  DBGMCU->CR &= ~(DBGMCU_CR_DBG_STOP | DBGMCU_CR_DBG_STANDBY);

  /* Wake-up pins 1 (BTN1) and 4 (RTC INT), falling edge / low level. */
  PWR->CR3 &= ~(PWR_CR3_EWUP1 | PWR_CR3_EWUP2 | PWR_CR3_EWUP3 | PWR_CR3_EWUP4
              | PWR_CR3_EWUP5 | PWR_CR3_EWUP7);
  PWR->CR4 |= PWR_CR4_WP1 | PWR_CR4_WP4;
  PWR->SCR  = PWR_SCR_CSBF | PWR_SCR_CWUF1 | PWR_SCR_CWUF2 | PWR_SCR_CWUF3 | PWR_SCR_CWUF4
            | PWR_SCR_CWUF5 | PWR_SCR_CWUF7;
  PWR->CR3 |= (btn1_wake ? PWR_CR3_EWUP1 : 0U) | PWR_CR3_EWUP4;

  /* LPMS = 1xx: Shutdown */
  PWR->CR1 = (PWR->CR1 & ~PWR_CR1_LPMS) | PWR_CR1_LPMS_2;
  SCB->SCR |= SCB_SCR_SLEEPDEEP_Msk;
  /* Nothing pending may abort the entry (WFI wakes on pending IRQs even
   * with interrupts masked). */
  SysTick->CTRL = 0U;
  SCB->ICSR = SCB_ICSR_PENDSTCLR_Msk;
  NVIC->ICER[0] = 0xFFFFFFFFUL;
  NVIC->ICPR[0] = 0xFFFFFFFFUL;
  __DSB();
  __WFI();

  /* Only reached if the entry was refused: never stay awake by accident.
   * The marker is set, so the reset is handled like a Shutdown wake-up. */
  NVIC_SystemReset();
}
