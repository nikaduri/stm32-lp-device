/**
 * @file    art.h
 * @brief   Low-level drawing for the frog and the shows.
 *
 * Owner: frog and shows workstream. Pure logic (host-testable).
 *
 * The frog and the show scenes are drawn from shapes (filled ellipses,
 * rings, capsules) and from a few small RLE pictures, straight into the
 * Canvas frame buffer (layout from gfx.h: byte x + (y/8)*128, bit y%8).
 * This module has its own "inks" so parts can be shaded with dither
 * patterns (blush, belly, smoke) on a 1-bit screen. Everything clips.
 */
#ifndef APP_ART_H
#define APP_ART_H

#include <stdint.h>
#include <stdbool.h>
#include "gfx.h"

typedef enum
{
  INK_BLACK = 0,   /* clear pixels */
  INK_WHITE,       /* set pixels */
  INK_INVERT,      /* toggle pixels */
  INK_DARK50,      /* clear every other pixel (checker): grey on white */
  INK_LIGHT50,     /* set every other pixel (checker): grey on black */
  INK_LIGHT25,     /* set one pixel in four: faint glow on black */
  INK_DARK25,      /* clear one pixel in four: soft shade on white */
} Ink;

/* Everything drawn by this module stays inside the clip box (inclusive)
 * and outside the keep-out box, until art_clip_reset(). */
void art_set_clip(int16_t x0, int16_t y0, int16_t x1, int16_t y1);
void art_set_keepout(int16_t x0, int16_t y0, int16_t x1, int16_t y1);
void art_clip_reset(void);
void art_px(Canvas *c, int16_t x, int16_t y, Ink ink);
void art_hspan(Canvas *c, int16_t x0, int16_t x1, int16_t y, Ink ink);
void art_fill_rect(Canvas *c, int16_t x, int16_t y, int16_t w, int16_t h, Ink ink);
/* Half-width of an ellipse row (dy from the centre), -1 outside. */
int16_t art_ellipse_hw(int16_t rx, int16_t ry, int16_t dy);
void art_fill_ellipse(Canvas *c, int16_t cx, int16_t cy, int16_t rx, int16_t ry, Ink ink);
/* Outline of thickness t drawn inside the ellipse edge. */
void art_ring_ellipse(Canvas *c, int16_t cx, int16_t cy, int16_t rx, int16_t ry, int16_t t, Ink ink);
void art_line(Canvas *c, int16_t x0, int16_t y0, int16_t x1, int16_t y1, Ink ink);
/* A line with round ends, radius r (r = 0 is a 1 px line). */
void art_capsule(Canvas *c, int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t r, Ink ink);
/* Quadratic curve from p0 to p2 pulled towards p1, 1 px. */
void art_curve(Canvas *c, int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, Ink ink);
/* Small shapes used by the effects. size 1..4. */
void art_heart(Canvas *c, int16_t cx, int16_t cy, int16_t size, Ink ink);
void art_star(Canvas *c, int16_t cx, int16_t cy, int16_t size, Ink ink);

/* Big rounded digits for the age and the year: each glyph is a 5x7 grid of
 * cells, drawn as blobs of `cell` pixels with a black outline so they stay
 * readable over fireworks. Returns the width drawn. */
int16_t art_digits(Canvas *c, int16_t cx, int16_t cy, uint16_t value, int16_t cell, Ink ink);
int16_t art_digits_width(uint16_t value, int16_t cell);

/* RLE pictures (tools/img2c.py). See art.c for the format. */
typedef struct
{
  uint8_t        w, h;
  const uint8_t *rle;     /* 2 colours + transparent */
} ArtPic;
void art_pic(Canvas *c, int16_t x, int16_t y, const ArtPic *p, bool flip_x);

/* Easing on 0..256 (fixed point, 256 = 1.0). */
int32_t art_ease_out(int32_t t);        /* decelerating */
int32_t art_ease_in_out(int32_t t);
int32_t art_ease_back(int32_t t);       /* overshoots a little, then settles */
/* Sine on a 0..255 phase, result -127..127. */
int16_t art_sin(uint8_t phase);
/* Deterministic hash for scene effects that are drawn from time alone. */
uint32_t art_hash(uint32_t x);

#endif /* APP_ART_H */
