/**
 * @file    sys.c
 * @brief   Clock and time base. Register level, no HAL.
 */
#include "sys.h"
#include "board.h"

uint32_t SystemCoreClock = 4000000UL;   /* MSI 4 MHz after reset; CMSIS name */

static volatile uint32_t s_ms;

/* Called by the startup code before main(). Nothing to do: the vector table
 * is at 0x08000000 (VTOR reset value) and the clock is set in main(). */
void SystemInit(void) { }

void sys_clock_init(void)
{
  /* Voltage range 1 is the reset value; 16 MHz needs 0 wait states there. */
  RCC->CR |= RCC_CR_HSION;
  while ((RCC->CR & RCC_CR_HSIRDY) == 0U) { }

  FLASH->ACR = (FLASH->ACR & ~FLASH_ACR_LATENCY) | (0UL << FLASH_ACR_LATENCY_Pos);

  /* SYSCLK = HSI16, AHB /1, APB /1 */
  RCC->CFGR = (RCC->CFGR & ~(RCC_CFGR_SW | RCC_CFGR_HPRE | RCC_CFGR_PPRE)) | RCC_CFGR_SW_0;
  while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_0) { }

  SystemCoreClock = SYSCLK_HZ;

  SysTick->LOAD = (SYSCLK_HZ / 1000UL) - 1UL;
  SysTick->VAL  = 0U;
  NVIC_SetPriority(SysTick_IRQn, 3U);
  SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_TICKINT_Msk | SysTick_CTRL_ENABLE_Msk;
}

void SysTick_Handler(void) { s_ms++; }

uint32_t millis(void) { return s_ms; }

void delay_ms(uint32_t ms)
{
  uint32_t t0 = s_ms;
  while ((s_ms - t0) < ms) { }
}

void delay_us(uint32_t us)
{
  /* About 4 cycles per iteration on Cortex-M0+ at 16 MHz. */
  volatile uint32_t n = us * (SYSCLK_HZ / 4000000UL);
  while (n-- != 0U) { }
}
