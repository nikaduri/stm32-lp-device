/**
 * @file    i2c.h
 * @brief   Register-level I2C1 master on PB6 (SCL) / PB7 (SDA), 100 kHz.
 *          The bus pull-ups R4/R5 are powered from VDD_SW (PA4), so turn
 *          VDD_SW on before using the bus and call i2c_init() again after.
 *          Addresses are 7-bit. Functions return 0 on success, <0 on error.
 */
#ifndef I2C_H
#define I2C_H

#include <stdint.h>
#include <stdbool.h>

#define I2C_OK        0
#define I2C_ERR_NACK  (-1)
#define I2C_ERR_TIME  (-2)
#define I2C_ERR_BUS   (-3)

void i2c_init(void);
void i2c_deinit(void);   /* pins back to analog, peripheral off */
bool i2c_probe(uint8_t addr7);
int  i2c_mem_write(uint8_t addr7, uint8_t reg, const uint8_t *data, uint8_t len);
int  i2c_mem_read(uint8_t addr7, uint8_t reg, uint8_t *data, uint8_t len);

#endif /* I2C_H */
