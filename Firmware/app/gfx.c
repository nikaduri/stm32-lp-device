/**
 * @file    gfx.c
 * @brief   See gfx.h. STUB: graphics and UI workstream.
 */
#include "gfx.h"
#include <string.h>

void    gfx_init(Canvas *c, uint8_t *buf)  { c->buf = buf; }
void    gfx_clear(Canvas *c)               { memset(c->buf, 0, GFX_BUF_SIZE); }
void    gfx_pixel(Canvas *c, int16_t x, int16_t y, GfxColor col) { (void)c; (void)x; (void)y; (void)col; }
bool    gfx_get(const Canvas *c, int16_t x, int16_t y) { (void)c; (void)x; (void)y; return false; }
void    gfx_hline(Canvas *c, int16_t x, int16_t y, int16_t w, GfxColor col) { (void)c; (void)x; (void)y; (void)w; (void)col; }
void    gfx_vline(Canvas *c, int16_t x, int16_t y, int16_t h, GfxColor col) { (void)c; (void)x; (void)y; (void)h; (void)col; }
void    gfx_line(Canvas *c, int16_t x0, int16_t y0, int16_t x1, int16_t y1, GfxColor col)
{
  (void)c; (void)x0; (void)y0; (void)x1; (void)y1; (void)col;
}
void    gfx_rect(Canvas *c, int16_t x, int16_t y, int16_t w, int16_t h, GfxColor col)
{
  (void)c; (void)x; (void)y; (void)w; (void)h; (void)col;
}
void    gfx_fill_rect(Canvas *c, int16_t x, int16_t y, int16_t w, int16_t h, GfxColor col)
{
  (void)c; (void)x; (void)y; (void)w; (void)h; (void)col;
}
void    gfx_round_rect(Canvas *c, int16_t x, int16_t y, int16_t w, int16_t h, uint8_t r, GfxColor col)
{
  (void)c; (void)x; (void)y; (void)w; (void)h; (void)r; (void)col;
}
void    gfx_fill_round_rect(Canvas *c, int16_t x, int16_t y, int16_t w, int16_t h, uint8_t r, GfxColor col)
{
  (void)c; (void)x; (void)y; (void)w; (void)h; (void)r; (void)col;
}
void    gfx_circle(Canvas *c, int16_t cx, int16_t cy, uint8_t r, GfxColor col) { (void)c; (void)cx; (void)cy; (void)r; (void)col; }
void    gfx_fill_circle(Canvas *c, int16_t cx, int16_t cy, uint8_t r, GfxColor col) { (void)c; (void)cx; (void)cy; (void)r; (void)col; }
void    gfx_bitmap(Canvas *c, int16_t x, int16_t y, const Bitmap *b, GfxColor col, bool flip_x)
{
  (void)c; (void)x; (void)y; (void)b; (void)col; (void)flip_x;
}
int16_t gfx_text(Canvas *c, int16_t x, int16_t y, const Font *f, const char *s, GfxColor col)
{
  (void)c; (void)x; (void)y; (void)f; (void)s; (void)col; return 0;
}
int16_t gfx_text_width(const Font *f, const char *s) { (void)f; (void)s; return 0; }
uint8_t gfx_font_height(const Font *f)              { (void)f; return 0U; }
uint8_t gfx_contrast_for(uint8_t brightness)        { return (uint8_t)(brightness == 0U ? 0x10U : (brightness == 1U ? 0x60U : 0xFFU)); }
