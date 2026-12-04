/**
 * @file    i2c.c
 * @brief   See i2c.h. Polling driver, transfers of at most 255 bytes.
 */
#include "i2c.h"
#include "board.h"
#include "gpio.h"
#include "sys.h"

/* 100 kHz with I2CCLK = PCLK = 16 MHz: PRESC=0, SCLDEL=5, SDADEL=0,
 * SCLH=0x3D, SCLL=0x58 (about 5.6 us low / 3.9 us high + sync). */
#define I2C_TIMINGR_100K  0x00503D58UL
#define I2C_TIMEOUT_MS    10U

void i2c_init(void)
{
  RCC->IOPENR  |= RCC_IOPENR_GPIOBEN;
  RCC->APBENR1 |= RCC_APBENR1_I2C1EN;

  I2C1->CR1 = 0U;   /* PE=0 also resets the I2C state machine */

  for (uint32_t pin = I2C_SCL_PIN; pin <= I2C_SDA_PIN; pin++)
  {
    gpio_opendrain(GPIOB, pin, true);
    gpio_pull(GPIOB, pin, GPIO_NOPULL);   /* external 4.7k to VDD_SW */
    gpio_speed(GPIOB, pin, 0U);
    gpio_af(GPIOB, pin, AF_I2C1_PB67);
  }

  I2C1->TIMINGR = I2C_TIMINGR_100K;
  I2C1->CR1 = I2C_CR1_PE;
}

void i2c_deinit(void)
{
  I2C1->CR1 = 0U;
  gpio_mode(GPIOB, I2C_SCL_PIN, GPIO_ANALOG);
  gpio_mode(GPIOB, I2C_SDA_PIN, GPIO_ANALOG);
  RCC->APBENR1 &= ~RCC_APBENR1_I2C1EN;
}

/* Waits until (ISR & flag) != 0. Returns error on NACK, bus error or timeout. */
static int wait_flag(uint32_t flag)
{
  uint32_t t0 = millis();
  for (;;)
  {
    uint32_t isr = I2C1->ISR;
    if ((isr & flag) != 0U) { return I2C_OK; }
    if ((isr & I2C_ISR_NACKF) != 0U) { return I2C_ERR_NACK; }
    if ((isr & (I2C_ISR_BERR | I2C_ISR_ARLO)) != 0U) { return I2C_ERR_BUS; }
    if ((millis() - t0) > I2C_TIMEOUT_MS) { return I2C_ERR_TIME; }
  }
}

/* Ends a failed transfer: STOP if needed, clear flags, reset on hard errors. */
static int finish(int err)
{
  uint32_t t0 = millis();
  if (err != I2C_OK)
  {
    if ((I2C1->ISR & I2C_ISR_BUSY) != 0U) { I2C1->CR2 |= I2C_CR2_STOP; }
    while (((I2C1->ISR & I2C_ISR_STOPF) == 0U) && ((millis() - t0) <= I2C_TIMEOUT_MS)) { }
    if (err != I2C_ERR_NACK)
    {
      I2C1->CR1 &= ~I2C_CR1_PE;
      delay_us(5U);
      I2C1->CR1 |= I2C_CR1_PE;
    }
  }
  I2C1->ICR = I2C_ICR_STOPCF | I2C_ICR_NACKCF | I2C_ICR_BERRCF | I2C_ICR_ARLOCF;
  I2C1->CR2 = 0U;
  return err;
}

static void start(uint8_t addr7, uint8_t nbytes, bool read, bool autoend)
{
  I2C1->CR2 = ((uint32_t)addr7 << 1)
            | ((uint32_t)nbytes << I2C_CR2_NBYTES_Pos)
            | (read ? I2C_CR2_RD_WRN : 0U)
            | (autoend ? I2C_CR2_AUTOEND : 0U)
            | I2C_CR2_START;
}

bool i2c_probe(uint8_t addr7)
{
  int err;
  if ((I2C1->ISR & I2C_ISR_BUSY) != 0U) { (void)finish(I2C_ERR_BUS); }
  I2C1->ICR = I2C_ICR_STOPCF | I2C_ICR_NACKCF;
  start(addr7, 0U, false, true);
  err = wait_flag(I2C_ISR_STOPF);
  if ((err == I2C_OK) && ((I2C1->ISR & I2C_ISR_NACKF) != 0U)) { err = I2C_ERR_NACK; }
  return finish(err) == I2C_OK;
}

int i2c_mem_write(uint8_t addr7, uint8_t reg, const uint8_t *data, uint8_t len)
{
  int err;
  if (len == 255U) { return I2C_ERR_BUS; }   /* reg + data must fit NBYTES */
  start(addr7, (uint8_t)(len + 1U), false, true);
  err = wait_flag(I2C_ISR_TXIS);
  if (err == I2C_OK) { I2C1->TXDR = reg; }
  for (uint8_t i = 0U; (err == I2C_OK) && (i < len); i++)
  {
    err = wait_flag(I2C_ISR_TXIS);
    if (err == I2C_OK) { I2C1->TXDR = data[i]; }
  }
  if (err == I2C_OK) { err = wait_flag(I2C_ISR_STOPF); }
  return finish(err);
}

int i2c_mem_read(uint8_t addr7, uint8_t reg, uint8_t *data, uint8_t len)
{
  int err;
  if (len == 0U) { return I2C_OK; }
  start(addr7, 1U, false, false);
  err = wait_flag(I2C_ISR_TXIS);
  if (err == I2C_OK) { I2C1->TXDR = reg; err = wait_flag(I2C_ISR_TC); }
  if (err == I2C_OK)
  {
    start(addr7, len, true, true);   /* repeated START */
    for (uint8_t i = 0U; (err == I2C_OK) && (i < len); i++)
    {
      err = wait_flag(I2C_ISR_RXNE);
      if (err == I2C_OK) { data[i] = (uint8_t)I2C1->RXDR; }
    }
  }
  if (err == I2C_OK) { err = wait_flag(I2C_ISR_STOPF); }
  return finish(err);
}
