/**
 * @file    ssd1306.c
 * @brief   SSD1306 SPI driver. See ssd1306.h.
 *
 * Two ways to draw: SSD1306_Flush() sends a frame buffer the caller owns
 * (the application's Canvas), and the bring-up helpers (Print, DrawPixel,
 * ...) draw into this file's own 1 KB buffer and send it with
 * SSD1306_Update(). Init and Flush never touch that buffer, so with
 * --gc-sections it is not linked into the application at all.

 */
#include "ssd1306.h"
#include "font5x7.h"
#include "board.h"
#include "gpio.h"
#include "spi.h"
#include "sys.h"
#include "fmt.h"
#include <stdarg.h>
#include <string.h>

static uint8_t s_fb[SSD1306_WIDTH * SSD1306_HEIGHT / 8U];

static void oled_tx(bool data, const uint8_t *buf, uint16_t len)
{
  gpio_write(OLED_DC_PORT, OLED_DC_PIN, data);
  gpio_clr(OLED_CS_PORT, OLED_CS_PIN);
  spi_write(buf, len);
  gpio_set(OLED_CS_PORT, OLED_CS_PIN);
}

static void oled_cmds(const uint8_t *c, uint16_t n) { oled_tx(false, c, n); }

static void oled_window(void)
{
  static const uint8_t win[] = {0x21, 0x00, (uint8_t)(SSD1306_WIDTH - 1U),
                                0x22, 0x00, (uint8_t)(SSD1306_HEIGHT / 8U - 1U)};
  oled_cmds(win, sizeof(win));
}

/* Blank the panel's RAM without a frame buffer: zeros in small chunks. */
static void oled_clear_ram(void)
{
  static const uint8_t zeros[32] = {0};
  oled_window();
  for (uint16_t i = 0U; i < SSD1306_WIDTH * SSD1306_HEIGHT / 8U; i += sizeof(zeros))
  {
    oled_tx(true, zeros, sizeof(zeros));
  }
}

void SSD1306_Init(void)
{
  static const uint8_t init_seq[] = {
    0xAE,             /* display off */
    0xD5, 0x80,       /* clock divide / osc freq */
    0xA8, (uint8_t)(SSD1306_HEIGHT - 1U), /* multiplex */
    0xD3, 0x00,       /* display offset */
    0x40,             /* start line 0 */
    0x8D, 0x14,       /* charge pump ON (VCC generated internally) */
    0x20, 0x00,       /* horizontal addressing mode */
    0xA1,             /* segment remap (col 127 -> SEG0) */
    0xC8,             /* COM scan direction remapped */
    0xDA, (SSD1306_HEIGHT == 64U) ? 0x12 : 0x02, /* COM pins config */
    0x81, 0xCF,       /* contrast */
    0xD9, 0xF1,       /* pre-charge (internal charge pump) */
    0xDB, 0x40,       /* VCOMH deselect */
    0xA4,             /* display follows RAM */
    0xA6,             /* normal (not inverted) */
    0x2E,             /* no scrolling */
  };
  spi_init();
  gpio_set(OLED_CS_PORT, OLED_CS_PIN);
  /* RES# is released by the RC network after VDD_SW comes up. */
  delay_ms(50U);

  oled_cmds(init_seq, sizeof(init_seq));
  oled_clear_ram();
  delay_ms(100U);  /* charge pump settle before panel on */
  SSD1306_DisplayOn(true);
}

void SSD1306_Flush(const uint8_t *buf)
{
  oled_window();
  oled_tx(true, buf, SSD1306_WIDTH * SSD1306_HEIGHT / 8U);
}

void SSD1306_Update(void) { SSD1306_Flush(s_fb); }

void SSD1306_DisplayOn(bool on)
{
  uint8_t c = on ? 0xAF : 0xAE;
  oled_cmds(&c, 1U);
}

void SSD1306_SetContrast(uint8_t c)
{
  uint8_t cmd[2] = {0x81, c};
  oled_cmds(cmd, 2U);
}

void SSD1306_Invert(bool inv)
{
  uint8_t c = inv ? 0xA7 : 0xA6;
  oled_cmds(&c, 1U);
}

void SSD1306_Clear(void) { memset(s_fb, 0, sizeof(s_fb)); }

void SSD1306_Fill(uint8_t pattern) { memset(s_fb, pattern, sizeof(s_fb)); }

void SSD1306_Checkerboard(uint8_t cell)
{
  if (cell == 0U) { cell = 1U; }
  for (uint8_t y = 0U; y < SSD1306_HEIGHT; y++)
  {
    for (uint8_t x = 0U; x < SSD1306_WIDTH; x++)
    {
      SSD1306_DrawPixel(x, y, (((x / cell) + (y / cell)) & 1U) != 0U);
    }
  }
}

void SSD1306_DrawPixel(uint8_t x, uint8_t y, bool on)
{
  if ((x >= SSD1306_WIDTH) || (y >= SSD1306_HEIGHT)) { return; }
  uint16_t i = (uint16_t)(x + (y / 8U) * SSD1306_WIDTH);
  uint8_t  m = (uint8_t)(1U << (y & 7U));
  if (on) { s_fb[i] |= m; } else { s_fb[i] &= (uint8_t)~m; }
}

void SSD1306_DrawRect(uint8_t x, uint8_t y, uint8_t w, uint8_t h)
{
  if ((w == 0U) || (h == 0U)) { return; }
  for (uint8_t i = 0U; i < w; i++)
  {
    SSD1306_DrawPixel((uint8_t)(x + i), y, true);
    SSD1306_DrawPixel((uint8_t)(x + i), (uint8_t)(y + h - 1U), true);
  }
  for (uint8_t j = 0U; j < h; j++)
  {
    SSD1306_DrawPixel(x, (uint8_t)(y + j), true);
    SSD1306_DrawPixel((uint8_t)(x + w - 1U), (uint8_t)(y + j), true);
  }
}

uint8_t SSD1306_Print(uint8_t col, uint8_t row, const char *s)
{
  while ((*s != '\0') && (col < SSD1306_COLS) && (row < SSD1306_ROWS))
  {
    uint8_t ch = (uint8_t)*s++;
    if ((ch < FONT5X7_FIRST) || (ch > FONT5X7_LAST)) { ch = '?'; }
    uint8_t *dst = &s_fb[row * SSD1306_WIDTH + col * 6U];
    memcpy(dst, font5x7[ch - FONT5X7_FIRST], FONT5X7_W);
    dst[5] = 0x00U;
    col++;
  }
  return col;
}

void SSD1306_PrintRowf(uint8_t row, const char *fmt, ...)
{
  char buf[SSD1306_COLS + 1U];
  va_list ap;
  if (row >= SSD1306_ROWS) { return; }
  va_start(ap, fmt);
  (void)fmt_vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  memset(&s_fb[row * SSD1306_WIDTH], 0, SSD1306_WIDTH);
  (void)SSD1306_Print(0U, row, buf);
}

void SSD1306_PrintBig(uint8_t x, uint8_t y, const char *s)
{
  while (*s != '\0')
  {
    uint8_t ch = (uint8_t)*s++;
    if ((ch < FONT5X7_FIRST) || (ch > FONT5X7_LAST)) { ch = '?'; }
    const uint8_t *g = font5x7[ch - FONT5X7_FIRST];
    for (uint8_t cx = 0U; cx < FONT5X7_W; cx++)
    {
      for (uint8_t cy = 0U; cy < FONT5X7_H; cy++)
      {
        bool on = ((g[cx] >> cy) & 1U) != 0U;
        uint8_t px = (uint8_t)(x + cx * 2U);
        uint8_t py = (uint8_t)(y + cy * 2U);
        SSD1306_DrawPixel(px, py, on);
        SSD1306_DrawPixel((uint8_t)(px + 1U), py, on);
        SSD1306_DrawPixel(px, (uint8_t)(py + 1U), on);
        SSD1306_DrawPixel((uint8_t)(px + 1U), (uint8_t)(py + 1U), on);
      }
    }
    x = (uint8_t)(x + 12U);
    if (x > (SSD1306_WIDTH - 10U)) { break; }
  }
}
