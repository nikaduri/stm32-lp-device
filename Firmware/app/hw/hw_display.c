/**
 * @file    hw_display.c
 * @brief   DisplayPort on the SSD1306 driver. Graphics and UI workstream
 *          (the driver keeps its own 1 KB buffer today; this copies into it.
 *          The workstream should drop the duplicate buffer to save RAM).
 */
#include "hw.h"
#include "ssd1306.h"

static void power(void *ctx, bool on)
{
  (void)ctx;
  if (on) { SSD1306_Init(); SSD1306_DisplayOn(true); } else { SSD1306_DisplayOn(false); }
}

static void flush(void *ctx, const uint8_t *buf)
{
  (void)ctx;
  for (uint8_t y = 0U; y < SSD1306_HEIGHT; y++)
  {
    for (uint8_t x = 0U; x < SSD1306_WIDTH; x++)
    {
      SSD1306_DrawPixel(x, y, (buf[x + (y / 8U) * SSD1306_WIDTH] & (1U << (y & 7U))) != 0U);
    }
  }
  SSD1306_Update();
}

static void contrast(void *ctx, uint8_t level) { (void)ctx; SSD1306_SetContrast(level); }

static const DisplayPort s_port = { 0, power, flush, contrast };

const DisplayPort *hw_display_port(void) { return &s_port; }
