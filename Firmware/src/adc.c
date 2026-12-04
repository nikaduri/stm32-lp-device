/**
 * @file    adc.c
 * @brief   See adc.h.
 */
#include "adc.h"
#include "sys.h"
#include "board.h"
#include "gpio.h"
#include <stdbool.h>

#define VREFINT_CAL_ADDR  ((const uint16_t *)0x1FFF6EA4UL)  /* raw at 3.0 V, 30 degC */
#define VREFINT_CAL_MV    3000UL

static bool s_on;

static bool wait_set(volatile uint32_t *reg, uint32_t mask, uint32_t ms)
{
  uint32_t t0 = millis();
  while ((*reg & mask) == 0U) { if ((millis() - t0) > ms) { return false; } }
  return true;
}

static bool wait_clear(volatile uint32_t *reg, uint32_t mask, uint32_t ms)
{
  uint32_t t0 = millis();
  while ((*reg & mask) != 0U) { if ((millis() - t0) > ms) { return false; } }
  return true;
}

void adc_init(void)
{
  RCC->IOPENR  |= RCC_IOPENR_GPIOAEN;
  RCC->APBENR2 |= RCC_APBENR2_ADCEN;
  gpio_mode(VBAT_ADC_PORT, VBAT_ADC_PIN, GPIO_ANALOG);

  /* Synchronous clock PCLK/2 = 8 MHz. Must be set while ADEN=0. */
  ADC1->CFGR2 = (1UL << ADC_CFGR2_CKMODE_Pos);

  ADC1->CR |= ADC_CR_ADVREGEN;
  delay_us(30U);                       /* tADCVREG_STUP is 20 us max */

  ADC1->CR |= ADC_CR_ADCAL;
  (void)wait_clear(&ADC1->CR, ADC_CR_ADCAL, 5U);

  /* Single conversion, 12-bit, right aligned, CHSELR bitmap mode. */
  ADC1->CFGR1 = 0U;
  ADC1->SMPR  = (7UL << ADC_SMPR_SMP1_Pos);   /* 160.5 cycles = 20 us */

  ADC1->ISR = ADC_ISR_ADRDY;
  ADC1->CR |= ADC_CR_ADEN;
  (void)wait_set(&ADC1->ISR, ADC_ISR_ADRDY, 5U);
  s_on = true;
}

void adc_deinit(void)
{
  if ((ADC1->CR & ADC_CR_ADSTART) != 0U)
  {
    ADC1->CR |= ADC_CR_ADSTP;
    (void)wait_clear(&ADC1->CR, ADC_CR_ADSTP, 5U);
  }
  if ((ADC1->CR & ADC_CR_ADEN) != 0U)
  {
    ADC1->CR |= ADC_CR_ADDIS;
    (void)wait_clear(&ADC1->CR, ADC_CR_ADEN, 5U);
  }
  ADC1_COMMON->CCR &= ~ADC_CCR_VREFEN;
  ADC1->CR &= ~ADC_CR_ADVREGEN;
  RCC->APBENR2 &= ~RCC_APBENR2_ADCEN;
  s_on = false;
}

uint16_t adc_read(uint32_t channel, uint32_t samples)
{
  uint32_t sum = 0U;
  if (!s_on) { adc_init(); }
  if (samples == 0U) { samples = 1U; }

  if (channel == ADC_CH_VREFINT)
  {
    if ((ADC1_COMMON->CCR & ADC_CCR_VREFEN) == 0U)
    {
      ADC1_COMMON->CCR |= ADC_CCR_VREFEN;
      delay_ms(1U);   /* VREFINT buffer start-up */
    }
  }

  ADC1->ISR = ADC_ISR_CCRDY;
  ADC1->CHSELR = (1UL << channel);
  if (!wait_set(&ADC1->ISR, ADC_ISR_CCRDY, 5U)) { return 0U; }

  for (uint32_t i = 0U; i < samples; i++)
  {
    ADC1->ISR = ADC_ISR_EOC | ADC_ISR_EOS | ADC_ISR_OVR;
    ADC1->CR |= ADC_CR_ADSTART;
    if (!wait_set(&ADC1->ISR, ADC_ISR_EOC, 5U)) { return 0U; }
    sum += ADC1->DR;
  }
  return (uint16_t)(sum / samples);
}

uint32_t adc_vdda_mv(void)
{
  uint32_t raw = adc_read(ADC_CH_VREFINT, 8U);
  if (raw == 0U) { return 0U; }
  return (VREFINT_CAL_MV * (uint32_t)(*VREFINT_CAL_ADDR)) / raw;
}

uint32_t adc_raw_to_mv(uint32_t raw, uint32_t vdda_mv)
{
  return (raw * vdda_mv) / 4095UL;
}
