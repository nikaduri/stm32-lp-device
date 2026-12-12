/**
 * @file    buzzer.c
 * @brief   See buzzer.h. TIM2 counts at 1 MHz (PSC = 15 at 16 MHz).
 */
#include "buzzer.h"
#include "board.h"
#include "gpio.h"
#include "sys.h"

#define TIM2_TICK_HZ 1000000UL

static volatile uint32_t s_burst_left;   /* PWM periods left in a burst */
static uint8_t s_duty_shift = 1U;        /* 50 % */

void buzzer_set_duty_shift(uint8_t shift)
{
  uint32_t ccr;
  s_duty_shift = (shift < 1U) ? 1U : ((shift > 7U) ? 7U : shift);
  ccr = (TIM2->ARR + 1UL) >> s_duty_shift;
  TIM2->CCR4 = (ccr == 0U) ? 1U : ccr;     /* a tone already playing follows */
}

void buzzer_init(void)
{
  RCC->IOPENR  |= RCC_IOPENR_GPIOAEN;
  RCC->APBENR1 |= RCC_APBENR1_TIM2EN;

  /* Pin stays a low GPIO output while silent, so Q1 is surely off. */
  gpio_clr(BUZZER_PORT, BUZZER_PIN);
  gpio_mode(BUZZER_PORT, BUZZER_PIN, GPIO_OUT);
  gpio_af(BUZZER_PORT, BUZZER_PIN, AF_TIM2_PA3);
  gpio_mode(BUZZER_PORT, BUZZER_PIN, GPIO_OUT);

  TIM2->CR1   = TIM_CR1_ARPE;
  TIM2->PSC   = (SYSCLK_HZ / TIM2_TICK_HZ) - 1UL;
  TIM2->ARR   = (TIM2_TICK_HZ / BUZZER_RESONANT_HZ) - 1UL;
  TIM2->CCR4  = (TIM2_TICK_HZ / BUZZER_RESONANT_HZ) / 2UL;
  TIM2->CCMR2 = (6UL << TIM_CCMR2_OC4M_Pos) | TIM_CCMR2_OC4PE;   /* PWM mode 1 */
  TIM2->CCER  = TIM_CCER_CC4E;                                    /* active high */
  TIM2->EGR   = TIM_EGR_UG;
}

void buzzer_on(uint32_t freq_hz)
{
  if (freq_hz == 0U) { buzzer_off(); return; }
  TIM2->DIER &= ~TIM_DIER_UIE;   /* a plain tone ends any burst */
  s_burst_left = 0U;
  uint32_t arr = TIM2_TICK_HZ / freq_hz;
  if (arr < 2U) { arr = 2U; }
  TIM2->ARR  = arr - 1U;
  TIM2->CCR4 = ((arr >> s_duty_shift) == 0U) ? 1U : (arr >> s_duty_shift);
  TIM2->EGR  = TIM_EGR_UG;
  TIM2->CR1 |= TIM_CR1_CEN;
  gpio_mode(BUZZER_PORT, BUZZER_PIN, GPIO_AF);
}

void buzzer_off(void)
{
  gpio_mode(BUZZER_PORT, BUZZER_PIN, GPIO_OUT);   /* ODR = 0 -> gate low */
  TIM2->CR1  &= ~TIM_CR1_CEN;
  TIM2->DIER &= ~TIM_DIER_UIE;
  s_burst_left = 0U;
}

void buzzer_burst(uint32_t freq_hz, uint32_t ms)
{
  uint32_t periods = (freq_hz * ms + 999U) / 1000U;
  if ((freq_hz == 0U) || (periods == 0U)) { return; }
  buzzer_on(freq_hz);
  s_burst_left = periods;
  TIM2->SR    = ~TIM_SR_UIF;
  TIM2->DIER |= TIM_DIER_UIE;
  NVIC_EnableIRQ(TIM2_IRQn);
}

/* Counts the PWM periods of a burst and stops the buzzer after the last. */
void TIM2_IRQHandler(void)
{
  TIM2->SR = ~TIM_SR_UIF;
  if (s_burst_left > 1U) { s_burst_left--; return; }
  buzzer_off();
}

void buzzer_beep(uint32_t freq_hz, uint32_t ms)
{
  buzzer_on(freq_hz);
  delay_ms(ms);
  buzzer_off();
}

void buzzer_sweep(uint32_t from_hz, uint32_t to_hz, uint32_t step_hz, uint32_t step_ms)
{
  if (step_hz == 0U) { return; }
  for (uint32_t f = from_hz; f <= to_hz; f += step_hz)
  {
    buzzer_on(f);
    delay_ms(step_ms);
  }
  buzzer_off();
}
