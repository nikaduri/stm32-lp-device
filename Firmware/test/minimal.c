/**
 * @file    minimal.c
 * @brief   Smallest possible life sign for the board, register level.
 *          No clock switch (runs on the 4 MHz MSI reset clock), no
 *          interrupts, no waits on any peripheral.
 *          1) VDD_SW on (PA4), buzzer PA3 toggled in software at ~4 kHz for 1 s.
 *          2) Then forever: "HELLO n" on USART1 TX swapped onto PA10
 *             (CON5 pin 1), 115200 8N1, about 2 lines per second.
 */
#include "stm32u0xx.h"

#define MSI_HZ 4000000UL

void SystemInit(void) { }

static void spin(volatile uint32_t n) { while (n-- != 0U) { } }

static void putc_raw(char c)
{
  uint32_t guard = 20000UL;
  while (((USART1->ISR & USART_ISR_TXE_TXFNF) == 0U) && (--guard != 0U)) { }
  USART1->TDR = (uint8_t)c;
}

static void puts_raw(const char *s) { while (*s) { putc_raw(*s++); } }

int main(void)
{
  RCC->IOPENR |= RCC_IOPENR_GPIOAEN;

  /* PA4 = VDD_SW enable, PA3 = buzzer gate: outputs */
  GPIOA->BRR = (1UL << 3) | (1UL << 4);
  GPIOA->MODER = (GPIOA->MODER & ~((3UL << 6) | (3UL << 8))) | (1UL << 6) | (1UL << 8);
  GPIOA->BSRR = (1UL << 4);                    /* VDD_SW on */
  spin(20000UL);

  /* ~4 kHz square wave for about 1 s: 125 us half period. */
  for (uint32_t i = 0U; i < 8000U; i++)
  {
    GPIOA->ODR ^= (1UL << 3);
    spin(60UL);                                 /* ~125 us at 4 MHz (about 8 cycles per loop) */
  }
  GPIOA->BRR = (1UL << 3);

  /* USART1, TX swapped onto PA10 (AF7), PCLK = MSI 4 MHz */
  RCC->APBENR2 |= RCC_APBENR2_USART1EN;
  GPIOA->PUPDR = (GPIOA->PUPDR & ~(3UL << 20)) | (1UL << 20);
  GPIOA->AFR[1] = (GPIOA->AFR[1] & ~(0xFUL << 8)) | (7UL << 8);
  GPIOA->MODER = (GPIOA->MODER & ~(3UL << 20)) | (2UL << 20);
  USART1->CR1 = 0U;
  USART1->CR2 = USART_CR2_SWAP;
  USART1->BRR = (MSI_HZ + 57600UL) / 115200UL;   /* 35 */
  USART1->CR1 = USART_CR1_TE | USART_CR1_UE;

  uint32_t n = 0U;
  for (;;)
  {
    char b[16] = "HELLO 0000\r\n";
    uint32_t v = n++;
    for (int k = 9; k >= 6; k--) { b[k] = (char)('0' + (v % 10U)); v /= 10U; }
    puts_raw(b);
    spin(200000UL);
  }
}

void HardFault_Handler(void) { for (;;) { } }
