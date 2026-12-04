/**
 * @file    spi.c
 * @brief   See spi.h.
 */
#include "spi.h"
#include "board.h"
#include "gpio.h"

void spi_init(void)
{
  RCC->IOPENR  |= RCC_IOPENR_GPIOAEN | RCC_IOPENR_GPIOBEN;
  RCC->APBENR2 |= RCC_APBENR2_SPI1EN;

  gpio_speed(OLED_MOSI_PORT, OLED_MOSI_PIN, 1U);
  gpio_speed(OLED_SCK_PORT, OLED_SCK_PIN, 1U);
  gpio_af(OLED_MOSI_PORT, OLED_MOSI_PIN, AF_SPI1);
  gpio_af(OLED_SCK_PORT, OLED_SCK_PIN, AF_SPI1);

  SPI1->CR1 = 0U;
  /* 8-bit frames, RXFIFO threshold 8-bit */
  SPI1->CR2 = (7UL << SPI_CR2_DS_Pos) | SPI_CR2_FRXTH;
  /* Master, software NSS, f = PCLK/4 = 4 MHz, CPOL=0 CPHA=0, MSB first,
   * 1-line bidirectional with output enabled (transmit only, MISO unused:
   * PB4 is the OLED D/C line). */
  SPI1->CR1 = SPI_CR1_BIDIMODE | SPI_CR1_BIDIOE | SPI_CR1_SSM | SPI_CR1_SSI | SPI_CR1_MSTR
            | (1UL << SPI_CR1_BR_Pos);
  SPI1->CR1 |= SPI_CR1_SPE;
}

void spi_deinit(void)
{
  while ((SPI1->SR & SPI_SR_BSY) != 0U) { }
  SPI1->CR1 = 0U;
  RCC->APBENR2 &= ~RCC_APBENR2_SPI1EN;
}

void spi_write(const uint8_t *data, size_t len)
{
  for (size_t i = 0U; i < len; i++)
  {
    while ((SPI1->SR & SPI_SR_TXE) == 0U) { }
    *(volatile uint8_t *)&SPI1->DR = data[i];   /* byte access: one frame */
  }
  while ((SPI1->SR & SPI_SR_FTLVL) != 0U) { }
  while ((SPI1->SR & SPI_SR_BSY) != 0U) { }
}
