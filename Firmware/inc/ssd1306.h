/**
 * @file    ssd1306.h
 * @brief   SSD1306 128x64 OLED (Oled1, top board) over 4-wire SPI1, TX only.
 *
 * SPI is transmit only, so the panel cannot be detected: check it by eye.
 * Wiring through CON2 (bottom) / CON2 (top): MOSI=PA7, SCK=PB3, D/C#=PB4,
 * CS#=PB5. BS0..BS2 are tied to GND (4-wire SPI). RES# is driven by an RC
 * network (R2/C3/D1) at power-up, not by the MCU. VDD/VBAT come from VDD_SW
 * (PA4 load switch), so VDD_SW must be ON and settled before Init.
 * The charge pump is internal (C6/C7 on C1P/C1N, C2P/C2N).
 *
 * Assumption: 128x64 panel (the 30-pin SSD1306 footprint is used for
 * 128x64 and 128x32 glass). Change SSD1306_HEIGHT if yours is 128x32.

 */
#ifndef SSD1306_H
#define SSD1306_H

#include <stdint.h>
#include <stdbool.h>

#define SSD1306_WIDTH   128U
#define SSD1306_HEIGHT  64U
#define SSD1306_COLS    (SSD1306_WIDTH / 6U)   /* 21 text columns */
#define SSD1306_ROWS    (SSD1306_HEIGHT / 8U)  /* 8 text rows */

void SSD1306_Init(void);
/* Sends a whole 1 KB frame (page layout) from the caller's buffer. */
void SSD1306_Flush(const uint8_t *buf);
/* Sends the driver's own buffer (bring-up helpers below draw into it). */
void SSD1306_Update(void);
void SSD1306_DisplayOn(bool on);
void SSD1306_SetContrast(uint8_t c);
void SSD1306_Invert(bool inv);

void SSD1306_Clear(void);
void SSD1306_Fill(uint8_t pattern);
void SSD1306_Checkerboard(uint8_t cell);
void SSD1306_DrawPixel(uint8_t x, uint8_t y, bool on);
void SSD1306_DrawRect(uint8_t x, uint8_t y, uint8_t w, uint8_t h);
/* Text at character cell (col 0..20, row 0..7). Returns next column. */
uint8_t SSD1306_Print(uint8_t col, uint8_t row, const char *s);
void SSD1306_PrintRowf(uint8_t row, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
/* Text scaled x2 at pixel position. */
void SSD1306_PrintBig(uint8_t x, uint8_t y, const char *s);

#endif /* SSD1306_H */
