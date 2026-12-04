/**
 * @file    fmt.h
 * @brief   Small vsnprintf replacement (saves the newlib stdio code).
 *          Supports %d %i %u %x %X %c %s %%, the l length modifier, a field
 *          width, '0' padding and '-' left alignment. %.Ns limits a string.
 */
#ifndef FMT_H
#define FMT_H

#include <stdarg.h>
#include <stddef.h>

int fmt_vsnprintf(char *buf, size_t size, const char *fmt, va_list ap);
int fmt_snprintf(char *buf, size_t size, const char *fmt, ...) __attribute__((format(printf, 3, 4)));

#endif /* FMT_H */
