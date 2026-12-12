/**
 * @file    gfx_font.c
 * @brief   Fonts for gfx.h. STUB: graphics and UI workstream defines the
 *          Font struct and the glyph data here.
 */
#include "gfx.h"

struct Font { uint8_t height; };

const Font FONT_SMALL  = { 7U };
const Font FONT_MEDIUM = { 12U };
const Font FONT_DIGITS = { 24U };
