/**
 * @file    gfx.c
 * @brief   Canvas: see gfx.h. Pure C, no hardware.
 *
 * Everything clips to the 128 x 64 buffer. Rounded shapes are drawn as one
 * horizontal span per row; the outline of a shape is the part of each span
 * not covered by its neighbours, so outlines always sit exactly on the
 * edge of the matching fill and never draw a pixel twice (INVERT is safe).
 */
#include "gfx.h"
#include "gfx_font.h"
#include <string.h>

/* ------------------------------------------------------------ basics */

void gfx_init(Canvas *c, uint8_t *buf) { c->buf = buf; }

void gfx_clear(Canvas *c) { memset(c->buf, 0, GFX_BUF_SIZE); }

static inline void put(uint8_t *byte, uint8_t mask, GfxColor col)
{
  if (col == GFX_WHITE)      { *byte |= mask; }
  else if (col == GFX_BLACK) { *byte &= (uint8_t)~mask; }
  else                       { *byte ^= mask; }
}

void gfx_pixel(Canvas *c, int16_t x, int16_t y, GfxColor col)
{
  if ((x < 0) || (y < 0) || (x >= GFX_W) || (y >= GFX_H)) { return; }
  put(&c->buf[x + (y >> 3) * GFX_W], (uint8_t)(1U << (y & 7)), col);
}

bool gfx_get(const Canvas *c, int16_t x, int16_t y)
{
  if ((x < 0) || (y < 0) || (x >= GFX_W) || (y >= GFX_H)) { return false; }
  return ((c->buf[x + (y >> 3) * GFX_W] >> (y & 7)) & 1U) != 0U;
}

/* Clip [*a, *a + *len) to [0, max). False when nothing is left. */
static bool clip(int32_t *a, int32_t *len, int32_t max)
{
  if (*a < 0) { *len += *a; *a = 0; }
  if (*a + *len > max) { *len = max - *a; }
  return *len > 0;
}

void gfx_fill_rect(Canvas *c, int16_t x, int16_t y, int16_t w, int16_t h, GfxColor col)
{
  int32_t x0 = x, y0 = y, ww = w, hh = h;
  if (!clip(&x0, &ww, GFX_W) || !clip(&y0, &hh, GFX_H)) { return; }
  int32_t y1 = y0 + hh;               /* exclusive */
  for (int32_t page = y0 >> 3; page <= ((y1 - 1) >> 3); page++)
  {
    int32_t top = page * 8, lo = (y0 > top) ? y0 - top : 0, hi = (y1 < top + 8) ? y1 - top : 8;
    uint8_t mask = (uint8_t)((0xFFU << lo) & (0xFFU >> (8 - hi)));
    uint8_t *p = &c->buf[page * GFX_W + x0];
    for (int32_t i = 0; i < ww; i++) { put(&p[i], mask, col); }
  }
}

void gfx_hline(Canvas *c, int16_t x, int16_t y, int16_t w, GfxColor col) { gfx_fill_rect(c, x, y, w, 1, col); }
void gfx_vline(Canvas *c, int16_t x, int16_t y, int16_t h, GfxColor col) { gfx_fill_rect(c, x, y, 1, h, col); }

void gfx_line(Canvas *c, int16_t x0, int16_t y0, int16_t x1, int16_t y1, GfxColor col)
{
  int32_t dx = (x1 > x0) ? (x1 - x0) : (x0 - x1);
  int32_t dy = (y1 > y0) ? (y0 - y1) : (y1 - y0);   /* negative */
  int32_t sx = (x0 < x1) ? 1 : -1, sy = (y0 < y1) ? 1 : -1;
  int32_t err = dx + dy, x = x0, y = y0;
  for (;;)
  {
    gfx_pixel(c, (int16_t)x, (int16_t)y, col);
    if ((x == x1) && (y == y1)) { break; }
    int32_t e2 = 2 * err;
    if (e2 >= dy) { err += dy; x += sx; }
    if (e2 <= dx) { err += dx; y += sy; }
  }
}

void gfx_rect(Canvas *c, int16_t x, int16_t y, int16_t w, int16_t h, GfxColor col)
{
  if ((w <= 0) || (h <= 0)) { return; }
  gfx_hline(c, x, y, w, col);
  if (h > 1) { gfx_hline(c, x, (int16_t)(y + h - 1), w, col); }
  if (h > 2)
  {
    gfx_vline(c, x, (int16_t)(y + 1), (int16_t)(h - 2), col);
    if (w > 1) { gfx_vline(c, (int16_t)(x + w - 1), (int16_t)(y + 1), (int16_t)(h - 2), col); }
  }
}

/* ------------------------------------------------------------ span shapes */

static uint32_t isqrt(uint32_t v)
{
  uint32_t r = 0, bit = 1UL << 30;
  while (bit > v) { bit >>= 2; }
  while (bit != 0U)
  {
    if (v >= r + bit) { v -= r + bit; r = (r >> 1) + bit; } else { r >>= 1; }
    bit >>= 2;
  }
  return r;
}

typedef struct
{
  int32_t x, y, w, h, r;   /* round rect; a circle is a round rect with r = w / 2 */
  bool    circle;
} Shape;

/* Span [*l, *r] of row i (0..h-1). */
static void shape_span(const Shape *s, int32_t i, int32_t *l, int32_t *r)
{
  int32_t inset = 0;
  if (s->circle)
  {
    int32_t rad = s->r, dy = i - rad;
    int32_t half = (int32_t)(isqrt((uint32_t)(256 * (rad * rad + rad - dy * dy))) >> 4);
    inset = rad - half;
  }
  else
  {
    int32_t e = (i < s->h - 1 - i) ? i : (s->h - 1 - i);
    if (e < s->r)
    {
      int32_t dy8 = 8 * (2 * s->r - 2 * e - 1);          /* 16 * (r - e - 0.5) */
      int32_t hc16 = (int32_t)isqrt((uint32_t)(256 * s->r * s->r - dy8 * dy8));
      inset = (16 * s->r - hc16 + 8) >> 4;
    }
  }
  *l = s->x + inset;
  *r = s->x + s->w - 1 - inset;
}

static void span(Canvas *c, int32_t l, int32_t r, int32_t y, GfxColor col)
{
  if (r >= l) { gfx_fill_rect(c, (int16_t)l, (int16_t)y, (int16_t)(r - l + 1), 1, col); }
}

static void shape_draw(Canvas *c, const Shape *s, bool fill, GfxColor col)
{
  int32_t first = (s->y < 0) ? -s->y : 0;
  int32_t last = (s->y + s->h > GFX_H) ? (GFX_H - 1 - s->y) : (s->h - 1);
  for (int32_t i = first; i <= last; i++)
  {
    int32_t l, r, y = s->y + i;
    shape_span(s, i, &l, &r);
    if (fill || (i == 0) || (i == s->h - 1)) { span(c, l, r, y, col); continue; }
    int32_t pl, pr, nl, nr;
    shape_span(s, i - 1, &pl, &pr);
    shape_span(s, i + 1, &nl, &nr);
    int32_t le = ((pl < nl) ? pl : nl) - 1;           /* left edge: l .. le */
    int32_t rs = ((pr > nr) ? pr : nr) + 1;           /* right edge: rs .. r */
    if (le < l) { le = l; }
    if (rs > r) { rs = r; }
    if (le >= rs - 1) { span(c, l, r, y, col); }
    else { span(c, l, le, y, col); span(c, rs, r, y, col); }
  }
}

static void round_shape(Shape *s, int16_t x, int16_t y, int16_t w, int16_t h, uint8_t r)
{
  int32_t m = ((w < h) ? w : h) / 2;
  s->x = x; s->y = y; s->w = w; s->h = h;
  s->r = (r > m) ? m : r;
  s->circle = false;
}

void gfx_round_rect(Canvas *c, int16_t x, int16_t y, int16_t w, int16_t h, uint8_t r, GfxColor col)
{
  Shape s;
  if ((w <= 0) || (h <= 0)) { return; }
  round_shape(&s, x, y, w, h, r);
  shape_draw(c, &s, false, col);
}

void gfx_fill_round_rect(Canvas *c, int16_t x, int16_t y, int16_t w, int16_t h, uint8_t r, GfxColor col)
{
  Shape s;
  if ((w <= 0) || (h <= 0)) { return; }
  round_shape(&s, x, y, w, h, r);
  shape_draw(c, &s, true, col);
}

static void circle_shape(Shape *s, int16_t cx, int16_t cy, uint8_t r)
{
  s->x = cx - r; s->y = cy - r; s->w = 2 * r + 1; s->h = 2 * r + 1; s->r = r; s->circle = true;
}

void gfx_circle(Canvas *c, int16_t cx, int16_t cy, uint8_t r, GfxColor col)
{
  Shape s;
  circle_shape(&s, cx, cy, r);
  shape_draw(c, &s, false, col);
}

void gfx_fill_circle(Canvas *c, int16_t cx, int16_t cy, uint8_t r, GfxColor col)
{
  Shape s;
  circle_shape(&s, cx, cy, r);
  shape_draw(c, &s, true, col);
}

/* ------------------------------------------------------------ bitmaps */

typedef struct
{
  const uint8_t *p;
  bool           rle;
  uint8_t        left;    /* bytes left in the current packet */
  bool           run;
  uint8_t        value;
} Stream;

static void stream_init(Stream *s, const uint8_t *p, bool rle)
{
  s->p = p; s->rle = rle; s->left = 0U; s->run = false; s->value = 0U;
}

static uint8_t stream_next(Stream *s)
{
  if (!s->rle) { return *s->p++; }
  if (s->left == 0U)
  {
    uint8_t n = *s->p++;
    s->run = (n & 0x80U) != 0U;
    s->left = (uint8_t)((n & 0x7FU) + 1U);
    if (s->run) { s->value = *s->p++; }
  }
  s->left--;
  return s->run ? s->value : *s->p++;
}

uint16_t gfx_rle_decode(const uint8_t *rle, uint8_t *out, uint16_t out_len)
{
  Stream s;
  stream_init(&s, rle, true);
  for (uint16_t i = 0; i < out_len; i++) { out[i] = stream_next(&s); }
  return out_len;
}

void gfx_bitmap(Canvas *c, int16_t x, int16_t y, const Bitmap *b, GfxColor col, bool flip_x)
{
  Stream d, m;
  bool rle = (b->flags & GFX_BMP_RLE) != 0U;
  GfxColor bg = (col == GFX_WHITE) ? GFX_BLACK : ((col == GFX_BLACK) ? GFX_WHITE : (GfxColor)0xFF);
  uint8_t bpr = (uint8_t)((b->w + 7U) / 8U);
  stream_init(&d, b->data, rle);
  if (b->mask != NULL) { stream_init(&m, b->mask, rle); }

  for (int32_t row = 0; row < b->h; row++)
  {
    int32_t py = y + row;
    bool visible = (py >= 0) && (py < GFX_H);
    for (uint8_t bx = 0; bx < bpr; bx++)
    {
      uint8_t dv = stream_next(&d);
      uint8_t mv = (b->mask != NULL) ? stream_next(&m) : dv;
      if (!visible || (mv == 0U)) { continue; }
      for (uint8_t bit = 0; bit < 8U; bit++)
      {
        int32_t ix = bx * 8 + bit;
        uint8_t sel = (uint8_t)(0x80U >> bit);
        if ((ix >= b->w) || ((mv & sel) == 0U)) { continue; }
        int32_t px = flip_x ? (x + b->w - 1 - ix) : (x + ix);
        if ((dv & sel) != 0U) { gfx_pixel(c, (int16_t)px, (int16_t)py, col); }
        else if (bg != (GfxColor)0xFF) { gfx_pixel(c, (int16_t)px, (int16_t)py, bg); }
      }
    }
  }
}

/* ------------------------------------------------------------ text */

static uint8_t glyph_index(const Font *f, char ch, uint8_t *w)
{
  uint8_t code = (uint8_t)ch;
  if ((code >= f->first) && (code <= f->last) && (f->widths[code - f->first] != 0U))
  {
    *w = f->widths[code - f->first];
    return (uint8_t)(code - f->first);
  }
  if (('?' >= f->first) && ('?' <= f->last) && (f->widths['?' - f->first] != 0U))
  {
    *w = f->widths['?' - f->first];
    return (uint8_t)('?' - f->first);
  }
  *w = f->widths[0];   /* fonts start at the space */
  return 0U;
}

int16_t gfx_text_width(const Font *f, const char *s)
{
  int32_t w = 0;
  for (; *s != '\0'; s++)
  {
    uint8_t gw;
    (void)glyph_index(f, *s, &gw);
    w += gw + f->spacing;
  }
  return (int16_t)((w > 0) ? (w - f->spacing) : 0);
}

int16_t gfx_text(Canvas *c, int16_t x, int16_t y, const Font *f, const char *s, GfxColor col)
{
  int32_t cx = x;
  uint8_t bpc = (uint8_t)((f->height + 7U) / 8U);
  for (; *s != '\0'; s++)
  {
    uint8_t gw, gi = glyph_index(f, *s, &gw);
    if ((cx + gw > 0) && (cx < GFX_W) && (y + f->height > 0) && (y < GFX_H) && (*s != ' '))
    {
      const uint8_t *g = &f->data[f->offsets[gi]];
      for (uint8_t col_i = 0; col_i < gw; col_i++)
      {
        for (uint8_t row = 0; row < f->height; row++)
        {
          if ((g[col_i * bpc + (row >> 3)] >> (row & 7)) & 1U)
          {
            gfx_pixel(c, (int16_t)(cx + col_i), (int16_t)(y + row), col);
          }
        }
      }
    }
    cx += gw + f->spacing;
  }
  return (int16_t)((cx > x) ? (cx - x - f->spacing) : 0);
}

int16_t gfx_text_center(Canvas *c, int16_t cx, int16_t y, const Font *f, const char *s, GfxColor col)
{
  int16_t x = (int16_t)(cx - gfx_text_width(f, s) / 2);
  (void)gfx_text(c, x, y, f, s, col);
  return x;
}

uint8_t gfx_font_height(const Font *f) { return f->height; }

/* ------------------------------------------------------------ effects */

void gfx_fade(Canvas *c, int16_t y0, int16_t h, uint8_t level)
{
  static const uint8_t bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
  int32_t y = y0, hh = h;
  if ((level >= 16U) || !clip(&y, &hh, GFX_H)) { return; }
  for (int32_t yy = y; yy < y + hh; yy++)
  {
    uint8_t *row = &c->buf[(yy >> 3) * GFX_W];
    uint8_t bit = (uint8_t)(1U << (yy & 7));
    for (int32_t x = 0; x < GFX_W; x++)
    {
      if (bayer[yy & 3][x & 3] >= level) { row[x] &= (uint8_t)~bit; }
    }
  }
}

uint16_t gfx_ease(uint32_t t, uint32_t dur)
{
  if ((dur == 0U) || (t >= dur)) { return 256U; }
  uint32_t u = (t * 256U) / dur;
  return (uint16_t)((u * u * (768U - 2U * u)) >> 16);
}

uint8_t gfx_contrast_for(uint8_t brightness)
{
  return (uint8_t)((brightness == 0U) ? 0x10U : ((brightness == 1U) ? 0x60U : 0xFFU));
}
