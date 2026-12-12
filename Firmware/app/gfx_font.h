/**
 * @file    gfx_font.h
 * @brief   The Font struct, shared by gfx.c and the generated gfx_font.c.
 *          Private to the graphics workstream: other modules only use the
 *          FONT_* objects through gfx.h.
 *
 * Glyphs are stored column by column, (height + 7) / 8 bytes per column,
 * bit 0 of each byte = the top row of that 8-row band (SSD1306 order).
 * A width of 0 marks a missing glyph; gfx draws '?' instead.
 */
#ifndef APP_GFX_FONT_H
#define APP_GFX_FONT_H

#include "gfx.h"

struct Font
{
  uint8_t         height;    /* rows per glyph */
  uint8_t         first;     /* first character code */
  uint8_t         last;      /* last character code */
  uint8_t         spacing;   /* blank columns after each glyph */
  const uint8_t  *widths;    /* columns per glyph, last - first + 1 entries */
  const uint16_t *offsets;   /* byte offset of each glyph in data */
  const uint8_t  *data;
};

#endif /* APP_GFX_FONT_H */
