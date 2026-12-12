/**
 * @file    art.c
 * @brief   See art.h.
 *
 * RLE picture format (written by tools/img2c.py): one byte per run, row
 * major, runs may cross rows. Bits 7..6 = colour (0 transparent, 1 black,
 * 2 white), bits 5..0 = run length - 1 (1..64 pixels).
 */
#include "art.h"

static inline bool ink_hits(Ink ink, int16_t x, int16_t y)
{
  switch (ink)
  {
    case INK_DARK50:
    case INK_LIGHT50: return ((x ^ y) & 1) == 0;
    case INK_LIGHT25:
    case INK_DARK25:  return ((x & 1) == 0) && ((y & 1) == 0) && ((((x >> 1) ^ (y >> 1)) & 1) == 0);
    default:          return true;
  }
}

/* Clip box (inclusive) and an optional keep-out box inside it. */
static int16_t s_cx0 = 0, s_cy0 = 0, s_cx1 = GFX_W - 1, s_cy1 = GFX_H - 1;
static int16_t s_kx0 = 1, s_ky0 = 1, s_kx1 = 0, s_ky1 = 0;   /* empty */

void art_set_clip(int16_t x0, int16_t y0, int16_t x1, int16_t y1)
{
  s_cx0 = (x0 < 0) ? 0 : x0; s_cy0 = (y0 < 0) ? 0 : y0;
  s_cx1 = (x1 >= GFX_W) ? (GFX_W - 1) : x1; s_cy1 = (y1 >= GFX_H) ? (GFX_H - 1) : y1;
}

void art_set_keepout(int16_t x0, int16_t y0, int16_t x1, int16_t y1)
{
  s_kx0 = x0; s_ky0 = y0; s_kx1 = x1; s_ky1 = y1;
}

void art_clip_reset(void)
{
  s_cx0 = 0; s_cy0 = 0; s_cx1 = GFX_W - 1; s_cy1 = GFX_H - 1;
  s_kx0 = 1; s_ky0 = 1; s_kx1 = 0; s_ky1 = 0;
}

void art_px(Canvas *c, int16_t x, int16_t y, Ink ink)
{
  uint8_t *b, m;
  if ((x < s_cx0) || (y < s_cy0) || (x > s_cx1) || (y > s_cy1)) { return; }
  if ((x >= s_kx0) && (x <= s_kx1) && (y >= s_ky0) && (y <= s_ky1)) { return; }
  if (!ink_hits(ink, x, y)) { return; }
  b = &c->buf[x + (y >> 3) * GFX_W];
  m = (uint8_t)(1U << (y & 7));
  switch (ink)
  {
    case INK_BLACK: case INK_DARK50: case INK_DARK25: *b &= (uint8_t)~m; break;
    case INK_INVERT: *b ^= m; break;
    default: *b |= m; break;
  }
}

void art_hspan(Canvas *c, int16_t x0, int16_t x1, int16_t y, Ink ink)
{
  int16_t x;
  if ((y < 0) || (y >= GFX_H)) { return; }
  if (x0 > x1) { x = x0; x0 = x1; x1 = x; }
  if (x0 < s_cx0) { x0 = s_cx0; }
  if (x1 > s_cx1) { x1 = s_cx1; }
  for (x = x0; x <= x1; x++) { art_px(c, x, y, ink); }
}

void art_fill_rect(Canvas *c, int16_t x, int16_t y, int16_t w, int16_t h, Ink ink)
{
  int16_t j;
  for (j = 0; j < h; j++) { art_hspan(c, x, (int16_t)(x + w - 1), (int16_t)(y + j), ink); }
}

static uint16_t isqrt32(uint32_t v)
{
  uint32_t r = 0, bit = 1UL << 30;
  while (bit > v) { bit >>= 2; }
  while (bit != 0U)
  {
    if (v >= r + bit) { v -= r + bit; r = (r >> 1) + bit; }
    else { r >>= 1; }
    bit >>= 2;
  }
  return (uint16_t)r;
}

int16_t art_ellipse_hw(int16_t rx, int16_t ry, int16_t dy)
{
  int32_t q;
  if (dy < 0) { dy = (int16_t)-dy; }
  if ((rx < 0) || (ry < 0) || (dy > ry)) { return -1; }
  if (ry == 0) { return rx; }
  /* +ry rounds the ends so small ellipses look like ellipses, not diamonds */
  q = (int32_t)ry * ry - (int32_t)dy * dy + ry;
  return (int16_t)isqrt32((uint32_t)(((int32_t)rx * rx * q) / ((int32_t)ry * ry)));
}

void art_fill_ellipse(Canvas *c, int16_t cx, int16_t cy, int16_t rx, int16_t ry, Ink ink)
{
  int16_t dy, hw;
  for (dy = (int16_t)-ry; dy <= ry; dy++)
  {
    hw = art_ellipse_hw(rx, ry, dy);
    if (hw > rx) { hw = rx; }
    art_hspan(c, (int16_t)(cx - hw), (int16_t)(cx + hw), (int16_t)(cy + dy), ink);
  }
}

void art_ring_ellipse(Canvas *c, int16_t cx, int16_t cy, int16_t rx, int16_t ry, int16_t t, Ink ink)
{
  int16_t dy, hw, iw;
  int16_t irx = (int16_t)(rx - t), iry = (int16_t)(ry - t);
  for (dy = (int16_t)-ry; dy <= ry; dy++)
  {
    hw = art_ellipse_hw(rx, ry, dy);
    if (hw > rx) { hw = rx; }
    iw = (irx >= 0) ? art_ellipse_hw(irx, iry, dy) : -1;
    if (iw > irx) { iw = irx; }
    if (iw < 0) { art_hspan(c, (int16_t)(cx - hw), (int16_t)(cx + hw), (int16_t)(cy + dy), ink); }
    else
    {
      art_hspan(c, (int16_t)(cx - hw), (int16_t)(cx - iw - 1), (int16_t)(cy + dy), ink);
      art_hspan(c, (int16_t)(cx + iw + 1), (int16_t)(cx + hw), (int16_t)(cy + dy), ink);
    }
  }
}

void art_line(Canvas *c, int16_t x0, int16_t y0, int16_t x1, int16_t y1, Ink ink)
{
  int16_t dx = (int16_t)((x1 > x0) ? (x1 - x0) : (x0 - x1));
  int16_t dy = (int16_t)-((y1 > y0) ? (y1 - y0) : (y0 - y1));
  int16_t sx = (x0 < x1) ? 1 : -1, sy = (y0 < y1) ? 1 : -1;
  int16_t err = (int16_t)(dx + dy), e2;
  for (;;)
  {
    art_px(c, x0, y0, ink);
    if ((x0 == x1) && (y0 == y1)) { break; }
    e2 = (int16_t)(2 * err);
    if (e2 >= dy) { err = (int16_t)(err + dy); x0 = (int16_t)(x0 + sx); }
    if (e2 <= dx) { err = (int16_t)(err + dx); y0 = (int16_t)(y0 + sy); }
  }
}

void art_capsule(Canvas *c, int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t r, Ink ink)
{
  int16_t n, i, steps;
  if (r <= 0) { art_line(c, x0, y0, x1, y1, ink); return; }
  n = (int16_t)(((x1 > x0) ? (x1 - x0) : (x0 - x1)) + ((y1 > y0) ? (y1 - y0) : (y0 - y1)));
  steps = (int16_t)((n / ((r > 1) ? (r / 2 + 1) : 1)) + 1);
  for (i = 0; i <= steps; i++)
  {
    art_fill_ellipse(c, (int16_t)(x0 + ((int32_t)(x1 - x0) * i) / steps),
                     (int16_t)(y0 + ((int32_t)(y1 - y0) * i) / steps), r, r, ink);
  }
}

void art_curve(Canvas *c, int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, Ink ink)
{
  int16_t i, n = 16, px = x0, py = y0;
  for (i = 1; i <= n; i++)
  {
    int32_t t = (i * 256) / n, u = 256 - t;
    int16_t x = (int16_t)((u * u * x0 + 2 * u * t * x1 + t * t * x2 + 32768) >> 16);
    int16_t y = (int16_t)((u * u * y0 + 2 * u * t * y1 + t * t * y2 + 32768) >> 16);
    art_line(c, px, py, x, y, ink);
    px = x; py = y;
  }
}

void art_heart(Canvas *c, int16_t cx, int16_t cy, int16_t size, Ink ink)
{
  /* 1: 5x4, 2: 7x6, 3: 9x8 ... two bumps and a point */
  int16_t s = (size < 1) ? 1 : size, y, w;
  art_fill_ellipse(c, (int16_t)(cx - s), (int16_t)(cy - s / 2), s, s, ink);
  art_fill_ellipse(c, (int16_t)(cx + s), (int16_t)(cy - s / 2), s, s, ink);
  for (y = 0; y <= 2 * s; y++)
  {
    w = (int16_t)(2 * s - y);
    art_hspan(c, (int16_t)(cx - w), (int16_t)(cx + w), (int16_t)(cy + y), ink);
  }
}

void art_star(Canvas *c, int16_t cx, int16_t cy, int16_t size, Ink ink)
{
  int16_t i;
  if (size <= 1) { art_px(c, cx, cy, ink); art_px(c, (int16_t)(cx - 1), cy, ink); art_px(c, (int16_t)(cx + 1), cy, ink);
                   art_px(c, cx, (int16_t)(cy - 1), ink); art_px(c, cx, (int16_t)(cy + 1), ink); return; }
  art_hspan(c, (int16_t)(cx - size - 1), (int16_t)(cx + size + 1), cy, ink);
  for (i = (int16_t)-(size + 1); i <= size + 1; i++) { art_px(c, cx, (int16_t)(cy + i), ink); }
  for (i = 1; i < size; i++)
  {
    art_px(c, (int16_t)(cx - i), (int16_t)(cy - i), ink); art_px(c, (int16_t)(cx + i), (int16_t)(cy - i), ink);
    art_px(c, (int16_t)(cx - i), (int16_t)(cy + i), ink); art_px(c, (int16_t)(cx + i), (int16_t)(cy + i), ink);
  }
}

/* --------------------------------------------------------------- digits */
/* 5x7 rounded digits, one byte per row, bit 4 = left column. */
static const uint8_t k_digit_rows[10][7] =
{
  { 0x0E, 0x1B, 0x1B, 0x1B, 0x1B, 0x1B, 0x0E },  /* 0 */
  { 0x06, 0x0E, 0x16, 0x06, 0x06, 0x06, 0x0F },  /* 1 */
  { 0x0E, 0x1B, 0x03, 0x06, 0x0C, 0x18, 0x1F },  /* 2 */
  { 0x0E, 0x1B, 0x03, 0x0E, 0x03, 0x1B, 0x0E },  /* 3 */
  { 0x03, 0x07, 0x0B, 0x1B, 0x1F, 0x03, 0x03 },  /* 4 */
  { 0x1F, 0x18, 0x1E, 0x03, 0x03, 0x1B, 0x0E },  /* 5 */
  { 0x0E, 0x18, 0x18, 0x1E, 0x1B, 0x1B, 0x0E },  /* 6 */
  { 0x1F, 0x03, 0x03, 0x06, 0x0C, 0x0C, 0x0C },  /* 7 */
  { 0x0E, 0x1B, 0x1B, 0x0E, 0x1B, 0x1B, 0x0E },  /* 8 */
  { 0x0E, 0x1B, 0x1B, 0x0F, 0x03, 0x03, 0x0E },  /* 9 */
};

static uint8_t count_digits(uint16_t v)
{
  uint8_t n = 1;
  while (v >= 10U) { v /= 10U; n++; }
  return n;
}

int16_t art_digits_width(uint16_t value, int16_t cell)
{
  uint8_t n = count_digits(value);
  return (int16_t)(n * 5 * cell + (n - 1) * cell);
}

static bool digit_cell(uint8_t d, int16_t col, int16_t row)
{
  if ((col < 0) || (col > 4) || (row < 0) || (row > 6)) { return false; }
  return ((k_digit_rows[d][row] >> (4 - col)) & 1U) != 0U;
}

/* Is pixel (x, y) of a digit drawn at `cell` px per grid cell set? Cells are
 * squares; a corner is rounded off only where both of its side neighbours
 * are empty, so strokes stay solid and the outside is soft. */
static bool digit_px(uint8_t d, int16_t cell, int16_t x, int16_t y)
{
  int16_t col, row, u, v, r, dx, dy, sx, sy;
  if ((x < 0) || (y < 0)) { return false; }
  col = (int16_t)(x / cell); row = (int16_t)(y / cell);
  if (!digit_cell(d, col, row)) { return false; }
  r = (int16_t)((cell + 1) / 2);
  u = (int16_t)(x - col * cell); v = (int16_t)(y - row * cell);
  sx = (u < r) ? -1 : ((u >= cell - r) ? 1 : 0);
  sy = (v < r) ? -1 : ((v >= cell - r) ? 1 : 0);
  if ((sx == 0) || (sy == 0)) { return true; }
  if (digit_cell(d, (int16_t)(col + sx), row) || digit_cell(d, col, (int16_t)(row + sy))) { return true; }
  /* distance from the corner circle's centre */
  dx = (int16_t)((sx < 0) ? (r - 1 - u) : (u - (cell - r)));
  dy = (int16_t)((sy < 0) ? (r - 1 - v) : (v - (cell - r)));
  return (dx * dx + dy * dy) <= (r - 1) * (r - 1) + (r - 1);
}

static void draw_digit(Canvas *c, int16_t x, int16_t y, uint8_t d, int16_t cell, Ink ink, bool outline)
{
  int16_t i, j;
  for (j = -1; j <= 7 * cell; j++)
  {
    for (i = -1; i <= 5 * cell; i++)
    {
      bool on = digit_px(d, cell, i, j);
      if (outline && !on)
      {
        on = digit_px(d, cell, (int16_t)(i - 1), j) || digit_px(d, cell, (int16_t)(i + 1), j) ||
             digit_px(d, cell, i, (int16_t)(j - 1)) || digit_px(d, cell, i, (int16_t)(j + 1));
      }
      if (on) { art_px(c, (int16_t)(x + i), (int16_t)(y + j), ink); }
    }
  }
}

int16_t art_digits(Canvas *c, int16_t cx, int16_t cy, uint16_t value, int16_t cell, Ink ink)
{
  uint8_t n = count_digits(value), i;
  int16_t w = art_digits_width(value, cell);
  int16_t x0 = (int16_t)(cx - w / 2), y0 = (int16_t)(cy - (7 * cell) / 2);
  uint16_t div = 1;
  Ink back = (ink == INK_BLACK) ? INK_WHITE : INK_BLACK;
  for (i = 1; i < n; i++) { div = (uint16_t)(div * 10U); }
  for (i = 0; i < n; i++)
  {
    uint8_t d = (uint8_t)((value / div) % 10U);
    int16_t x = (int16_t)(x0 + i * 6 * cell);
    if (cell >= 2) { draw_digit(c, x, y0, d, cell, back, true); }
    draw_digit(c, x, y0, d, cell, ink, false);
    div = (uint16_t)(div / 10U);
  }
  return w;
}

/* --------------------------------------------------------------- pictures */
void art_pic(Canvas *c, int16_t x, int16_t y, const ArtPic *p, bool flip_x)
{
  const uint8_t *r = p->rle;
  uint32_t total = (uint32_t)p->w * p->h, i = 0;
  while (i < total)
  {
    uint8_t b = *r++;
    uint8_t col = (uint8_t)(b >> 6);
    uint8_t n = (uint8_t)((b & 0x3FU) + 1U);
    while ((n-- > 0U) && (i < total))
    {
      if (col != 0U)
      {
        int16_t px = (int16_t)(i % p->w), py = (int16_t)(i / p->w);
        if (flip_x) { px = (int16_t)(p->w - 1 - px); }
        art_px(c, (int16_t)(x + px), (int16_t)(y + py), (col == 2U) ? INK_WHITE : INK_BLACK);
      }
      i++;
    }
  }
}

/* --------------------------------------------------------------- maths */
int32_t art_ease_out(int32_t t)
{
  int32_t u;
  if (t <= 0) { return 0; }
  if (t >= 256) { return 256; }
  u = 256 - t;
  return 256 - ((u * u * u) >> 16);
}

int32_t art_ease_in_out(int32_t t)
{
  if (t <= 0) { return 0; }
  if (t >= 256) { return 256; }
  if (t < 128) { return (4 * t * t * t) >> 16; }
  t = 256 - t;
  return 256 - ((4 * t * t * t) >> 16);
}

int32_t art_ease_back(int32_t t)
{
  /* easeOutBack (c1 = 1.70158): overshoots about 10 %, then settles */
  int32_t u, u2;
  if (t <= 0) { return 0; }
  if (t >= 256) { return 256; }
  u = t - 256;
  u2 = (u * u) >> 8;
  return 256 + ((u2 * u * 173) / 64) / 256 + (u2 * 109) / 64;
}

static const int8_t k_sin_q[65] =
{
  0, 3, 6, 9, 12, 16, 19, 22, 25, 28, 31, 34, 37, 40, 43, 46,
  49, 51, 54, 57, 60, 63, 65, 68, 71, 73, 76, 78, 81, 83, 85, 88,
  90, 92, 94, 96, 98, 100, 102, 104, 106, 107, 109, 111, 112, 113, 115, 116,
  117, 118, 120, 121, 122, 122, 123, 124, 125, 125, 126, 126, 126, 127, 127, 127, 127,
};

int16_t art_sin(uint8_t phase)
{
  uint8_t q = (uint8_t)(phase & 63U);
  switch (phase >> 6)
  {
    case 0:  return k_sin_q[q];
    case 1:  return k_sin_q[64 - q];
    case 2:  return (int16_t)-k_sin_q[q];
    default: return (int16_t)-k_sin_q[64 - q];
  }
}

uint32_t art_hash(uint32_t x)
{
  x ^= x >> 16; x *= 0x7FEB352DUL;
  x ^= x >> 15; x *= 0x846CA68BUL;
  x ^= x >> 16;
  return x;
}
