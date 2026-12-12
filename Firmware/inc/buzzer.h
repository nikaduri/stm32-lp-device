/**
 * @file    buzzer.h
 * @brief   Magnetic buzzer LS1 (rated 4 kHz) switched by Q1 from PA3 =
 *          TIM2_CH4 PWM. LS1 is fed from VDD_SW, so VDD_SW must be ON.
 *          R1 (1M) keeps Q1 off while the MCU sleeps.
 */
#ifndef BUZZER_H
#define BUZZER_H

#include <stdint.h>

#define BUZZER_RESONANT_HZ 4000UL

void buzzer_init(void);
void buzzer_on(uint32_t freq_hz);
void buzzer_off(void);
/* Loudness: the PWM high time is the period >> shift (1 = 50 %, the loudest;
 * each step halves it). Applies from the next tone. */
void buzzer_set_duty_shift(uint8_t shift);
/* Non-blocking: sounds for `ms` (whole PWM periods) and stops by itself in
 * the TIM2 interrupt. buzzer_on/off cancel it. */
void buzzer_burst(uint32_t freq_hz, uint32_t ms);
void buzzer_beep(uint32_t freq_hz, uint32_t ms);
void buzzer_sweep(uint32_t from_hz, uint32_t to_hz, uint32_t step_hz, uint32_t step_ms);

#endif /* BUZZER_H */
