/**
 * @file    gfx.h
 * @brief   Canvas "class": drawing into the 128x64 1-bit frame buffer.
 *
 * Owner: graphics and UI workstream. Pure logic (host-testable): the
 * frame buffer is flushed to the SSD1306 by the DisplayPort.
 *
 * Buffer layout = SSD1306 page layout: byte (x + (y/8)*128), bit (y%8).
 * Coordinates are signed and everything clips, so sprites can slide in
 * from off-screen. Flash budget for fonts: 3 KB.
 */
#ifndef APP_GFX_H
#define APP_GFX_H

#include <stdint.h>
#include <stdbool.h>
#include "config.h"

#define GFX_W        CFG_SCREEN_W
#define GFX_H        CFG_SCREEN_H
#define GFX_BUF_SIZE (GFX_W * GFX_H / 8)

typedef enum
{
  GFX_BLACK = 0,
  GFX_WHITE,
  GFX_INVERT,
} GfxColor;

typedef struct
{
  uint8_t *buf;        /* GFX_BUF_SIZE bytes */
} Canvas;

/* 1-bit image. data is row-major, MSB first, rows padded to whole bytes.
 * mask (optional, same layout): 1 = draw this pixel, 0 = transparent.
 * flags: GFX_BMP_RLE when data/mask are run-length encoded.
 *
 * RLE format (tools/gfx_rle.py has the reference encoder): the plain byte
 * stream above, ((w + 7) / 8) * h bytes, cut into packets. Header byte n:
 *   n & 0x80: one byte follows, repeated (n & 0x7F) + 1 times (1..128)
 *   else:     n + 1 literal bytes follow (1..128)
 * data and mask are encoded separately, each as its own stream. */
#define GFX_BMP_RLE 0x01U
typedef struct
{
  uint8_t        w, h;
  uint8_t        flags;
  const uint8_t *data;
  const uint8_t *mask;
} Bitmap;

typedef struct Font Font;     /* defined in gfx_font.c */
extern const Font FONT_SMALL;     /* 5x7, status bar and hints */
extern const Font FONT_MEDIUM;    /* rounded ~8x12, menu titles */
extern const Font FONT_DIGITS;    /* ~16x24, digits only: age, year, percent */

void    gfx_init(Canvas *c, uint8_t *buf);
void    gfx_clear(Canvas *c);
void    gfx_pixel(Canvas *c, int16_t x, int16_t y, GfxColor col);
bool    gfx_get(const Canvas *c, int16_t x, int16_t y);
void    gfx_hline(Canvas *c, int16_t x, int16_t y, int16_t w, GfxColor col);
void    gfx_vline(Canvas *c, int16_t x, int16_t y, int16_t h, GfxColor col);
void    gfx_line(Canvas *c, int16_t x0, int16_t y0, int16_t x1, int16_t y1, GfxColor col);
void    gfx_rect(Canvas *c, int16_t x, int16_t y, int16_t w, int16_t h, GfxColor col);
void    gfx_fill_rect(Canvas *c, int16_t x, int16_t y, int16_t w, int16_t h, GfxColor col);
void    gfx_round_rect(Canvas *c, int16_t x, int16_t y, int16_t w, int16_t h, uint8_t r, GfxColor col);
void    gfx_fill_round_rect(Canvas *c, int16_t x, int16_t y, int16_t w, int16_t h, uint8_t r, GfxColor col);
void    gfx_circle(Canvas *c, int16_t cx, int16_t cy, uint8_t r, GfxColor col);
void    gfx_fill_circle(Canvas *c, int16_t cx, int16_t cy, uint8_t r, GfxColor col);
/* Draws set pixels in `col`; with a mask, masked-in clear pixels in the
 * opposite colour. flip_x mirrors the image (frog looking left/right). */
void    gfx_bitmap(Canvas *c, int16_t x, int16_t y, const Bitmap *b, GfxColor col, bool flip_x);
/* Returns the advance width in pixels. */
int16_t gfx_text(Canvas *c, int16_t x, int16_t y, const Font *f, const char *s, GfxColor col);
int16_t gfx_text_width(const Font *f, const char *s);
uint8_t gfx_font_height(const Font *f);

/* Interface to the panel. Target implementation: app/hw/hw_display.c. */
typedef struct
{
  void *ctx;
  void (*power)(void *ctx, bool on);              /* VDD_SW must already be on */
  void (*flush)(void *ctx, const uint8_t *buf);   /* whole frame */
  void (*contrast)(void *ctx, uint8_t level);     /* 0..255, used for fades */
} DisplayPort;

/* Panel contrast for a brightness setting (0 = Low .. 2 = High). */
uint8_t gfx_contrast_for(uint8_t brightness);

/* ---- extras (graphics workstream) ---- */

/* Text centred on cx. Returns the left x it used. */
int16_t gfx_text_center(Canvas *c, int16_t cx, int16_t y, const Font *f, const char *s, GfxColor col);
/* Ordered-dither fade of rows y0..y0+h-1: level 16 keeps every pixel,
 * 0 clears them all, values between keep a Bayer pattern (a smooth fade on
 * a 1-bit panel). */
void    gfx_fade(Canvas *c, int16_t y0, int16_t h, uint8_t level);
/* Ease in-out (smoothstep) of t in 0..dur, as 0..256. t >= dur gives 256. */
uint16_t gfx_ease(uint32_t t, uint32_t dur);
/* Decodes one RLE stream (format above) into out; returns bytes written
 * (at most out_len). For tests and tools. */
uint16_t gfx_rle_decode(const uint8_t *rle, uint8_t *out, uint16_t out_len);

#endif /* APP_GFX_H */
