/**
 * @file    rng.h
 * @brief   Tiny deterministic random numbers (xorshift32), shared by all
 *          modules. Seeded from the RTC time and ADC noise at wake-up.
 */
#ifndef APP_RNG_H
#define APP_RNG_H

#include <stdint.h>

static inline uint32_t rng_next(uint32_t *state)
{
  uint32_t x = (*state != 0U) ? *state : 0x9E3779B9UL;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  *state = x;
  return x;
}

/* 0..n-1 (n > 0). */
static inline uint32_t rng_below(uint32_t *state, uint32_t n)
{
  return (n == 0U) ? 0U : (rng_next(state) % n);
}

#endif /* APP_RNG_H */
