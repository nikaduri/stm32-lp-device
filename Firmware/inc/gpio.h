/**
 * @file    gpio.h
 * @brief   Tiny register-level GPIO helpers (inline, no HAL).
 */
#ifndef GPIO_H
#define GPIO_H

#include "stm32u0xx.h"
#include <stdbool.h>

typedef enum { GPIO_IN = 0U, GPIO_OUT = 1U, GPIO_AF = 2U, GPIO_ANALOG = 3U } gpio_mode_t;
typedef enum { GPIO_NOPULL = 0U, GPIO_PU = 1U, GPIO_PD = 2U } gpio_pull_t;

static inline void gpio_mode(GPIO_TypeDef *p, uint32_t pin, gpio_mode_t m)
{
  p->MODER = (p->MODER & ~(3UL << (pin * 2U))) | ((uint32_t)m << (pin * 2U));
}

static inline void gpio_pull(GPIO_TypeDef *p, uint32_t pin, gpio_pull_t pu)
{
  p->PUPDR = (p->PUPDR & ~(3UL << (pin * 2U))) | ((uint32_t)pu << (pin * 2U));
}

static inline void gpio_opendrain(GPIO_TypeDef *p, uint32_t pin, bool od)
{
  if (od) { p->OTYPER |= (1UL << pin); } else { p->OTYPER &= ~(1UL << pin); }
}

/* 0 = low, 1 = medium, 2 = high, 3 = very high */
static inline void gpio_speed(GPIO_TypeDef *p, uint32_t pin, uint32_t s)
{
  p->OSPEEDR = (p->OSPEEDR & ~(3UL << (pin * 2U))) | ((s & 3UL) << (pin * 2U));
}

static inline void gpio_af(GPIO_TypeDef *p, uint32_t pin, uint32_t af)
{
  uint32_t i = pin >> 3, s = (pin & 7U) * 4U;
  p->AFR[i] = (p->AFR[i] & ~(0xFUL << s)) | ((af & 0xFUL) << s);
  gpio_mode(p, pin, GPIO_AF);
}

static inline void gpio_set(GPIO_TypeDef *p, uint32_t pin)   { p->BSRR = (1UL << pin); }
static inline void gpio_clr(GPIO_TypeDef *p, uint32_t pin)   { p->BRR  = (1UL << pin); }
static inline void gpio_write(GPIO_TypeDef *p, uint32_t pin, bool v) { if (v) { gpio_set(p, pin); } else { gpio_clr(p, pin); } }
static inline bool gpio_read(GPIO_TypeDef *p, uint32_t pin)  { return (p->IDR & (1UL << pin)) != 0U; }
static inline bool gpio_out_state(GPIO_TypeDef *p, uint32_t pin) { return (p->ODR & (1UL << pin)) != 0U; }

#endif /* GPIO_H */
