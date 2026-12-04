/**
 * @file    sys.h
 * @brief   Clock setup (HSI16), 1 ms SysTick time base, delays.
 */
#ifndef SYS_H
#define SYS_H

#include <stdint.h>

void     sys_clock_init(void);  /* HSI16 as SYSCLK, 0 wait states, SysTick 1 ms */
uint32_t millis(void);
void     delay_ms(uint32_t ms);
void     delay_us(uint32_t us); /* busy loop, approximate */

#endif /* SYS_H */
