/**
 * @file    hw_display.c
 * @brief   DisplayPort on the SSD1306 driver. Graphics and UI workstream.
 *
 * The application's Canvas buffer is sent as is (it already uses the
 * SSD1306 page layout), so there is only one 1 KB frame buffer in RAM.
 */
#include "hw.h"
#include "ssd1306.h"

static void power(void *ctx, bool on)
{
  (void)ctx;
  if (on) { SSD1306_Init(); } else { SSD1306_DisplayOn(false); }
}

static void flush(void *ctx, const uint8_t *buf) { (void)ctx; SSD1306_Flush(buf); }

static void contrast(void *ctx, uint8_t level) { (void)ctx; SSD1306_SetContrast(level); }

static const DisplayPort s_port = { 0, power, flush, contrast };

const DisplayPort *hw_display_port(void) { return &s_port; }
