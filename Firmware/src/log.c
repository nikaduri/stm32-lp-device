/**
 * @file    log.c
 * @brief   TX-only USART1 on PA10 with pin swap. See log.h.
 */
#include "log.h"
#include "board.h"
#include "gpio.h"
#include "fmt.h"
#include <stdarg.h>
#include <stdbool.h>

static bool s_ready;

void log_init(void)
{
  RCC->IOPENR  |= RCC_IOPENR_GPIOAEN;
  RCC->APBENR2 |= RCC_APBENR2_USART1EN;
  RCC->APBRSTR2 |= RCC_APBRSTR2_USART1RST;
  RCC->APBRSTR2 &= ~RCC_APBRSTR2_USART1RST;

  gpio_pull(UART_LOG_PORT, UART_LOG_PIN, GPIO_PU);
  gpio_af(UART_LOG_PORT, UART_LOG_PIN, AF_USART1_PA10);

  /* Kernel clock = PCLK = 16 MHz (RCC_CCIPR.USART1SEL reset value). */
  USART1->CR1 = 0U;
  USART1->CR2 = USART_CR2_SWAP;
  USART1->CR3 = 0U;
  USART1->PRESC = 0U;
  USART1->BRR = (SYSCLK_HZ + (LOG_BAUD / 2UL)) / LOG_BAUD;
  USART1->CR1 = USART_CR1_TE | USART_CR1_UE;
  s_ready = true;
}

static void putc_raw(char c)
{
  uint32_t guard = 100000UL;
  while (((USART1->ISR & USART_ISR_TXE_TXFNF) == 0U) && (--guard != 0U)) { }
  USART1->TDR = (uint8_t)c;
}

void log_write(const char *s)
{
  if (!s_ready) { return; }
  while (*s != '\0')
  {
    if (*s == '\n') { putc_raw('\r'); }
    putc_raw(*s++);
  }
}

void log_printf(const char *fmt, ...)
{
  char buf[128];
  va_list ap;
  va_start(ap, fmt);
  (void)fmt_vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  log_write(buf);
}

void log_flush(void)
{
  uint32_t guard = 200000UL;
  if (!s_ready) { return; }
  while (((USART1->ISR & USART_ISR_TC) == 0U) && (--guard != 0U)) { }
}
