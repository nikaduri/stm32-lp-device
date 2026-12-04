/**
 * @file    buzzer.c
 * @brief   See buzzer.h. TIM2 counts at 1 MHz (PSC = 15 at 16 MHz).
 */
#include "buzzer.h"
#include "board.h"
#include "gpio.h"
#include "sys.h"

#define TIM2_TICK_HZ 1000000UL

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
  uint32_t arr = TIM2_TICK_HZ / freq_hz;
  if (arr < 2U) { arr = 2U; }
  TIM2->ARR  = arr - 1U;
  TIM2->CCR4 = arr / 2U;
  TIM2->EGR  = TIM_EGR_UG;
  TIM2->CR1 |= TIM_CR1_CEN;
  gpio_mode(BUZZER_PORT, BUZZER_PIN, GPIO_AF);
}

void buzzer_off(void)
{
  gpio_mode(BUZZER_PORT, BUZZER_PIN, GPIO_OUT);   /* ODR = 0 -> gate low */
  TIM2->CR1 &= ~TIM_CR1_CEN;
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
