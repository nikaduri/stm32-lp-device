/**
 * @file    test_gfx.c
 * @brief   Canvas primitives, clipping, bitmaps (raw, masked, flipped, RLE),
 *          fonts, fades and easing.
 */
#include "test.h"
#include "gfx.h"

static uint8_t s_buf[GFX_BUF_SIZE];
static Canvas  s_c;

static Canvas *fresh(void)
{
  gfx_init(&s_c, s_buf);
  gfx_clear(&s_c);
  return &s_c;
}

static int count_px(void)
{
  int n = 0;
  for (int i = 0; i < GFX_BUF_SIZE; i++) { for (int b = 0; b < 8; b++) { n += (s_buf[i] >> b) & 1; } }
  return n;
}

static int count_rect(int x0, int y0, int w, int h)
{
  int n = 0;
  for (int y = y0; y < y0 + h; y++) { for (int x = x0; x < x0 + w; x++) { n += gfx_get(&s_c, (int16_t)x, (int16_t)y) ? 1 : 0; } }
  return n;
}

/* Same algorithm as tools/gfx_rle.py. */
static uint16_t rle_encode(const uint8_t *in, uint16_t n, uint8_t *out)
{
  uint16_t i = 0, o = 0, lit_start = 0, lit_len = 0;
  while (i < n)
  {
    uint16_t run = 1;
    while ((i + run < n) && (in[i + run] == in[i]) && (run < 128U)) { run++; }
    if (run >= 3U)
    {
      while (lit_len > 0U) { uint16_t k = lit_len > 128U ? 128U : lit_len; out[o++] = (uint8_t)(k - 1U); memcpy(&out[o], &in[lit_start], k); o += k; lit_start += k; lit_len -= k; }
      out[o++] = (uint8_t)(0x80U | (run - 1U));
      out[o++] = in[i];
      i += run;
      lit_start = i;
    }
    else
    {
      if (lit_len == 0U) { lit_start = i; }
      lit_len += run;
      i += run;
    }
  }
  while (lit_len > 0U) { uint16_t k = lit_len > 128U ? 128U : lit_len; out[o++] = (uint8_t)(k - 1U); memcpy(&out[o], &in[lit_start], k); o += k; lit_start += k; lit_len -= k; }
  return o;
}

TEST(gfx_pixel_layout_matches_ssd1306_pages)
{
  Canvas *c = fresh();
  gfx_pixel(c, 0, 0, GFX_WHITE);
  gfx_pixel(c, 5, 9, GFX_WHITE);
  CHECK_EQ_INT(0x01, s_buf[0]);
  CHECK_EQ_INT(0x02, s_buf[128 + 5]);
  CHECK(gfx_get(c, 5, 9));
  CHECK(!gfx_get(c, 5, 8));
  gfx_pixel(c, 5, 9, GFX_INVERT);
  CHECK(!gfx_get(c, 5, 9));
  gfx_pixel(c, 0, 0, GFX_BLACK);
  CHECK_EQ_INT(0, count_px());
}

TEST(gfx_pixel_clips_everything_outside)
{
  Canvas *c = fresh();
  gfx_pixel(c, -1, 0, GFX_WHITE);
  gfx_pixel(c, 0, -1, GFX_WHITE);
  gfx_pixel(c, 128, 0, GFX_WHITE);
  gfx_pixel(c, 0, 64, GFX_WHITE);
  gfx_pixel(c, -32768, 32767, GFX_WHITE);
  CHECK_EQ_INT(0, count_px());
  CHECK(!gfx_get(c, -1, -1));
  CHECK(!gfx_get(c, 200, 10));
}

TEST(gfx_fill_rect_clips_and_counts)
{
  Canvas *c = fresh();
  gfx_fill_rect(c, -5, -5, 10, 10, GFX_WHITE);
  CHECK_EQ_INT(25, count_px());
  gfx_clear(c);
  gfx_fill_rect(c, 120, 60, 100, 100, GFX_WHITE);
  CHECK_EQ_INT(8 * 4, count_px());
  gfx_clear(c);
  gfx_fill_rect(c, 3, 5, 7, 13, GFX_WHITE);   /* spans three pages */
  CHECK_EQ_INT(7 * 13, count_px());
  CHECK(gfx_get(c, 3, 5));
  CHECK(gfx_get(c, 9, 17));
  CHECK(!gfx_get(c, 10, 17));
  CHECK(!gfx_get(c, 9, 18));
  gfx_fill_rect(c, 0, 0, 128, 64, GFX_INVERT);
  CHECK_EQ_INT(128 * 64 - 7 * 13, count_px());
  gfx_fill_rect(c, 0, 0, 0, 10, GFX_WHITE);
  gfx_fill_rect(c, 0, 0, 10, -3, GFX_WHITE);
  CHECK_EQ_INT(128 * 64 - 7 * 13, count_px());
}

TEST(gfx_lines_hv_and_diagonal)
{
  Canvas *c = fresh();
  gfx_hline(c, -10, 3, 20, GFX_WHITE);
  CHECK_EQ_INT(10, count_px());
  gfx_clear(c);
  gfx_vline(c, 7, 60, 10, GFX_WHITE);
  CHECK_EQ_INT(4, count_px());
  gfx_clear(c);
  gfx_line(c, 0, 0, 9, 9, GFX_WHITE);
  CHECK_EQ_INT(10, count_px());
  CHECK(gfx_get(c, 0, 0) && gfx_get(c, 9, 9) && gfx_get(c, 4, 4));
  gfx_clear(c);
  gfx_line(c, 10, 2, 0, 5, GFX_WHITE);
  CHECK(gfx_get(c, 10, 2) && gfx_get(c, 0, 5));
  CHECK_EQ_INT(11, count_px());
  gfx_clear(c);
  gfx_line(c, -100, -100, 300, 300, GFX_WHITE);   /* clipped, no crash */
  CHECK_EQ_INT(64, count_px());
}

TEST(gfx_rect_outline_is_invert_safe)
{
  Canvas *c = fresh();
  gfx_rect(c, 10, 10, 20, 8, GFX_INVERT);
  CHECK_EQ_INT(2 * 20 + 2 * 8 - 4, count_px());
  CHECK(gfx_get(c, 10, 10) && gfx_get(c, 29, 17));
  CHECK(!gfx_get(c, 11, 11));
  gfx_clear(c);
  gfx_rect(c, 0, 0, 1, 1, GFX_INVERT);
  CHECK_EQ_INT(1, count_px());
}

TEST(gfx_round_rect_cuts_corners_and_outline_fits_fill)
{
  Canvas *c = fresh();
  gfx_fill_round_rect(c, 10, 10, 30, 12, 2, GFX_WHITE);
  CHECK(!gfx_get(c, 10, 10));
  CHECK(!gfx_get(c, 39, 21));
  CHECK(gfx_get(c, 11, 10));
  CHECK(gfx_get(c, 10, 11));
  int filled = count_px();
  CHECK_EQ_INT(30 * 12 - 4, filled);

  /* the outline is inside the fill and closed */
  gfx_round_rect(c, 10, 10, 30, 12, 2, GFX_INVERT);
  int inner = count_px();
  CHECK(inner < filled);
  CHECK(!gfx_get(c, 11, 10));     /* outline pixels were inverted away */
  CHECK(gfx_get(c, 12, 12));      /* the inside stays */

  /* INVERT outline equals WHITE outline: no pixel drawn twice */
  fresh();
  gfx_round_rect(c, 5, 5, 40, 20, 6, GFX_WHITE);
  int white = count_px();
  fresh();
  gfx_round_rect(c, 5, 5, 40, 20, 6, GFX_INVERT);
  CHECK_EQ_INT(white, count_px());
  /* symmetric */
  for (int y = 0; y < 20; y++)
  {
    for (int x = 0; x < 40; x++)
    {
      CHECK(gfx_get(c, (int16_t)(5 + x), (int16_t)(5 + y)) == gfx_get(c, (int16_t)(5 + 39 - x), (int16_t)(5 + y)));
      CHECK(gfx_get(c, (int16_t)(5 + x), (int16_t)(5 + y)) == gfx_get(c, (int16_t)(5 + x), (int16_t)(5 + 19 - y)));
    }
  }
}

TEST(gfx_round_rect_radius_is_clamped)
{
  Canvas *c = fresh();
  gfx_fill_round_rect(c, 0, 0, 6, 4, 50, GFX_WHITE);
  CHECK(count_px() > 0);
  CHECK(count_px() < 24);
  gfx_clear(c);
  gfx_fill_round_rect(c, 0, 0, 1, 1, 3, GFX_WHITE);
  CHECK_EQ_INT(1, count_px());
}

TEST(gfx_circle_symmetric_and_filled)
{
  Canvas *c = fresh();
  gfx_fill_circle(c, 30, 30, 0, GFX_WHITE);
  CHECK_EQ_INT(1, count_px());
  gfx_clear(c);
  gfx_fill_circle(c, 30, 30, 6, GFX_WHITE);
  int filled = count_px();
  CHECK(filled > 100 && filled < 13 * 13);
  for (int dy = -6; dy <= 6; dy++)
  {
    for (int dx = -6; dx <= 6; dx++)
    {
      bool v = gfx_get(c, (int16_t)(30 + dx), (int16_t)(30 + dy));
      CHECK(v == gfx_get(c, (int16_t)(30 - dx), (int16_t)(30 + dy)));
      CHECK(v == gfx_get(c, (int16_t)(30 + dy), (int16_t)(30 + dx)));
    }
  }
  CHECK(gfx_get(c, 36, 30) && gfx_get(c, 30, 24));
  CHECK(!gfx_get(c, 37, 30));
  fresh();
  gfx_circle(c, 30, 30, 6, GFX_WHITE);
  int ring = count_px();
  CHECK(ring > 20 && ring < filled);
  CHECK(!gfx_get(c, 30, 30));
  fresh();
  gfx_circle(c, 30, 30, 6, GFX_INVERT);
  CHECK_EQ_INT(ring, count_px());
  fresh();
  gfx_fill_circle(c, -3, 70, 10, GFX_WHITE);   /* mostly off-screen */
  CHECK(count_px() > 0);
}

/* 10x3 test image: an arrow pointing right. */
static const uint8_t k_arrow[] = {
  0x30, 0x00,   /* ..##...... */
  0xFF, 0xC0,   /* ########## */
  0x30, 0x00,   /* ..##...... */
};
static const uint8_t k_arrow_mask[] = { 0x3C, 0x00, 0xFF, 0xC0, 0x3C, 0x00 };   /* ..####.... */

TEST(gfx_bitmap_raw_flip_and_clip)
{
  Canvas *c = fresh();
  Bitmap b = { 10, 3, 0U, k_arrow, NULL };
  gfx_bitmap(c, 0, 0, &b, GFX_WHITE, false);
  CHECK_EQ_INT(14, count_px());
  CHECK(gfx_get(c, 2, 0) && gfx_get(c, 3, 0) && !gfx_get(c, 4, 0));
  CHECK(gfx_get(c, 9, 1));
  fresh();
  gfx_bitmap(c, 0, 0, &b, GFX_WHITE, true);
  CHECK(gfx_get(c, 7, 0) && gfx_get(c, 6, 0) && !gfx_get(c, 2, 0));
  fresh();
  gfx_bitmap(c, -5, 62, &b, GFX_WHITE, false);
  CHECK_EQ_INT(5 + 0, count_rect(0, 63, 5, 1));
  CHECK_EQ_INT(5, count_px());
}

TEST(gfx_bitmap_mask_clears_transparent_holes)
{
  Canvas *c = fresh();
  Bitmap b = { 10, 3, 0U, k_arrow, k_arrow_mask };
  gfx_fill_rect(c, 0, 0, 20, 5, GFX_WHITE);
  gfx_bitmap(c, 0, 0, &b, GFX_WHITE, false);
  /* mask covers columns 2..5 of rows 0 and 2: data 0 there draws black */
  CHECK(!gfx_get(c, 4, 0) && !gfx_get(c, 5, 2));
  CHECK(gfx_get(c, 2, 0));
  CHECK(gfx_get(c, 0, 0) && gfx_get(c, 8, 2));   /* outside the mask: untouched */
  CHECK_EQ_INT(100 - 4, count_px());
}

TEST(gfx_bitmap_rle_draws_like_raw)
{
  static uint8_t img[4 * 20], rle[200], rmask[200];
  Canvas *c = fresh();
  for (int i = 0; i < (int)sizeof(img); i++) { img[i] = (i < 30) ? 0x00 : (uint8_t)(i * 37U); }
  uint16_t n = rle_encode(img, sizeof(img), rle);
  CHECK(n < 200);
  uint8_t dec[sizeof(img)];
  CHECK_EQ_INT(sizeof(img), gfx_rle_decode(rle, dec, sizeof(img)));
  CHECK(memcmp(dec, img, sizeof(img)) == 0);

  Bitmap raw = { 30, 20, 0U, img, img };
  Bitmap enc = { 30, 20, GFX_BMP_RLE, rle, NULL };
  (void)rle_encode(img, sizeof(img), rmask);
  enc.mask = rmask;
  static uint8_t a[GFX_BUF_SIZE];
  gfx_fill_rect(c, 0, 0, 128, 64, GFX_WHITE);
  gfx_bitmap(c, 50, 20, &raw, GFX_WHITE, true);
  memcpy(a, s_buf, sizeof(a));
  gfx_fill_rect(c, 0, 0, 128, 64, GFX_WHITE);
  gfx_bitmap(c, 50, 20, &enc, GFX_WHITE, true);
  CHECK(memcmp(a, s_buf, sizeof(a)) == 0);
}

TEST(gfx_fonts_have_the_agreed_sizes)
{
  CHECK_EQ_INT(7, gfx_font_height(&FONT_SMALL));
  CHECK_EQ_INT(12, gfx_font_height(&FONT_MEDIUM));
  CHECK_EQ_INT(24, gfx_font_height(&FONT_DIGITS));
  /* digits are tabular in every font, so counters don't wobble */
  CHECK_EQ_INT(gfx_text_width(&FONT_SMALL, "1"), gfx_text_width(&FONT_SMALL, "8"));
  CHECK_EQ_INT(gfx_text_width(&FONT_MEDIUM, "1"), gfx_text_width(&FONT_MEDIUM, "0"));
  CHECK_EQ_INT(gfx_text_width(&FONT_DIGITS, "11"), gfx_text_width(&FONT_DIGITS, "47"));
  int dw = gfx_text_width(&FONT_DIGITS, "0");
  CHECK(dw >= 14 && dw <= 18);
  int mw = gfx_text_width(&FONT_MEDIUM, "A");
  CHECK(mw >= 5 && mw <= 8);
  CHECK_EQ_INT(0, gfx_text_width(&FONT_SMALL, ""));
}

TEST(gfx_text_draws_and_returns_advance)
{
  Canvas *c = fresh();
  int16_t w = gfx_text(c, 0, 0, &FONT_SMALL, "Hi", GFX_WHITE);
  CHECK_EQ_INT(gfx_text_width(&FONT_SMALL, "Hi"), w);
  CHECK(count_px() > 5);
  CHECK_EQ_INT(0, count_rect(0, 7, 128, 57));      /* nothing below the 7 rows */
  CHECK_EQ_INT(0, count_rect(w, 0, 128 - w, 64));  /* nothing past the advance */
  fresh();
  (void)gfx_text(c, -200, -50, &FONT_DIGITS, "2027", GFX_WHITE);
  (void)gfx_text(c, 120, 60, &FONT_MEDIUM, "Brightness", GFX_WHITE);
  CHECK(count_px() > 0);
  /* a glyph the font lacks still takes room (drawn as '?') */
  CHECK(gfx_text_width(&FONT_DIGITS, "A") > 0);
  fresh();
  int16_t x = gfx_text_center(c, 64, 10, &FONT_MEDIUM, "Music", GFX_WHITE);
  CHECK_EQ_INT(64 - gfx_text_width(&FONT_MEDIUM, "Music") / 2, x);
}

TEST(gfx_fade_levels)
{
  Canvas *c = fresh();
  gfx_fill_rect(c, 0, 0, 128, 64, GFX_WHITE);
  gfx_fade(c, 0, 64, 16);
  CHECK_EQ_INT(8192, count_px());
  gfx_fade(c, 0, 64, 8);
  CHECK_EQ_INT(4096, count_px());
  gfx_fill_rect(c, 0, 0, 128, 64, GFX_WHITE);
  gfx_fade(c, 9, 55, 0);
  CHECK_EQ_INT(128 * 9, count_px());
  gfx_fill_rect(c, 0, 0, 128, 64, GFX_WHITE);
  gfx_fade(c, 0, 64, 4);
  CHECK_EQ_INT(2048, count_px());
}

TEST(gfx_ease_and_contrast)
{
  CHECK_EQ_INT(0, gfx_ease(0, 150));
  CHECK_EQ_INT(256, gfx_ease(150, 150));
  CHECK_EQ_INT(256, gfx_ease(9999, 150));
  CHECK_EQ_INT(128, gfx_ease(75, 150));
  uint16_t prev = 0;
  for (uint32_t t = 0; t <= 150; t++) { uint16_t e = gfx_ease(t, 150); CHECK(e >= prev); prev = e; }
  CHECK(gfx_ease(15, 150) < 15 * 256 / 150);   /* starts slow */
  CHECK(gfx_contrast_for(0) < gfx_contrast_for(1));
  CHECK(gfx_contrast_for(1) < gfx_contrast_for(2));
}
