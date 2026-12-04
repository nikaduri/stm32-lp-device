/**
 * @file    font5x7.h
 * @brief   Classic 5x7 ASCII font (0x20..0x7E), column-major, LSB = top row.

 */
#ifndef FONT5X7_H_INCLUDED
#define FONT5X7_H_INCLUDED

#include <stdint.h>

#define FONT5X7_FIRST 0x20U
#define FONT5X7_LAST  0x7EU
#define FONT5X7_W     5U
#define FONT5X7_H     7U

extern const uint8_t font5x7[FONT5X7_LAST - FONT5X7_FIRST + 1U][FONT5X7_W];

#endif /* FONT5X7_H_INCLUDED */
