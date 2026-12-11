/**
 * @file    board.h
 * @brief   Pin map of the birthday device (PCB_Bottom Sheet1/Sheet2 and
 *          PCB_Top RTC/OLED sheets). Read from the Altium schematics.
 *
 * MCU: STM32U031K8U6 (UFQFPN32), 64 KB flash, 12 KB RAM.
 * Clock: HSI16 (16 MHz). No LSE crystal is fitted (PC14/PC15 unconnected);
 * time-keeping is done by the external RV-3028 RTC.
 */
#ifndef BOARD_H
#define BOARD_H

#include "stm32u0xx.h"

#define SYSCLK_HZ           16000000UL

/*        name           port   pin   net (schematic)            direction */
#define BTN1_PORT         GPIOA
#define BTN1_PIN          0U   /* BTN1_2 : B1 to GND, C6 100n, WKUP1   in, pull-up */
#define RTC_INT_PORT      GPIOA
#define RTC_INT_PIN       2U   /* PA2_INT: RV-3028 INT, open drain, WKUP4  in, pull-up */
#define BUZZER_PORT       GPIOA
#define BUZZER_PIN        3U   /* BUZZER : Q1 gate, R1 1M pull-down    TIM2_CH4 AF1 */
#define VDD_SW_EN_PORT    GPIOA
#define VDD_SW_EN_PIN     4U   /* PA4_ON : U4 ON -> VDD_SW, R6 1M pd   out */
#define VBAT_MEAS_EN_PORT GPIOA
#define VBAT_MEAS_EN_PIN  5U   /* PA5_ON : U3 ON -> VBAT divider, R7   out */
#define VBAT_ADC_PORT     GPIOA
#define VBAT_ADC_PIN      6U   /* PA6_ADC: VBAT/2 (R2/R3 100k), C2 10n ADC1_IN10 */
#define VBAT_ADC_CH       10U
#define OLED_MOSI_PORT    GPIOA
#define OLED_MOSI_PIN     7U   /* SPI_MOSI -> OLED D1 (SDIN)           SPI1_MOSI AF5 */
#define USB_5V_DET_PORT   GPIOA
#define USB_5V_DET_PIN    9U   /* 5V_DETECT: VBUS/2 (R18/R19 100k)     in */
#define UART_LOG_PORT     GPIOA
#define UART_LOG_PIN      10U  /* UART_LOG: CON5 pin 1                 USART1 AF7, TX via SWAP */
#define SWDIO_PIN         13U  /* CON1 pin 2 */
#define SWCLK_PIN         14U  /* CON1 pin 3 */
#define BTN2_PORT         GPIOA
#define BTN2_PIN          15U  /* BTN2   : B2 to GND, C9 100n          in, pull-up */
#define CHG_STAT_PORT     GPIOB
#define CHG_STAT_PIN      0U   /* STAT   : MCP73831 STAT via R17/R16   in */
#define OLED_SCK_PORT     GPIOB
#define OLED_SCK_PIN      3U   /* SPI_SCK -> OLED D0 (SCLK)            SPI1_SCK AF5 */
#define OLED_DC_PORT      GPIOB
#define OLED_DC_PIN       4U   /* D/C    -> OLED D/C#                  out */
#define OLED_CS_PORT      GPIOB
#define OLED_CS_PIN       5U   /* SPI_CS -> OLED CS#                   out */
#define I2C_SCL_PORT      GPIOB
#define I2C_SCL_PIN       6U   /* I2C_SCL: RV-3028, R4 4.7k to VDD_SW  I2C1_SCL AF4 */
#define I2C_SDA_PORT      GPIOB
#define I2C_SDA_PIN       7U   /* I2C_SDA: RV-3028, R5 4.7k to VDD_SW  I2C1_SDA AF4 */

/* Alternate function numbers (STM32U031 datasheet AF table). */
#define AF_TIM2_PA3       1U
#define AF_SPI1           5U   /* PA7 MOSI, PB3 SCK: AF5 on STM32U031 (CubeMX pin DB) */
#define AF_I2C1_PB67      4U
#define AF_USART1_PA10    7U

/* Unused MCU pins: PA1, PA8, PA11, PA12, PB1, PC14, PC15. Left analog. */

#endif /* BOARD_H */
