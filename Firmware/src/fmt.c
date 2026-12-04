/**
 * @file    fmt.c
 * @brief   See fmt.h.
 */
#include "fmt.h"
#include <stdint.h>
#include <stdbool.h>

typedef struct { char *buf; size_t size; size_t len; } out_t;

static void put(out_t *o, char c)
{
  if ((o->len + 1U) < o->size) { o->buf[o->len] = c; }
  o->len++;
}

static void put_padded(out_t *o, const char *s, size_t n, unsigned width, bool left, char pad)
{
  size_t fill = (width > n) ? (width - n) : 0U;
  if (!left) { while (fill--) { put(o, pad); } }
  for (size_t i = 0U; i < n; i++) { put(o, s[i]); }
  if (left) { while (fill--) { put(o, ' '); } }
}

int fmt_vsnprintf(char *buf, size_t size, const char *fmt, va_list ap)
{
  out_t o = {buf, size, 0U};

  while (*fmt != '\0')
  {
    if (*fmt != '%') { put(&o, *fmt++); continue; }
    fmt++;

    bool left = false, zero = false, lng = false;
    unsigned width = 0U;
    int prec = -1;

    for (;; fmt++)
    {
      if (*fmt == '-')      { left = true; }
      else if (*fmt == '0') { zero = true; }
      else { break; }
    }
    while ((*fmt >= '0') && (*fmt <= '9')) { width = width * 10U + (unsigned)(*fmt++ - '0'); }
    if (*fmt == '.')
    {
      fmt++;
      prec = 0;
      while ((*fmt >= '0') && (*fmt <= '9')) { prec = prec * 10 + (*fmt++ - '0'); }
    }
    while (*fmt == 'l') { lng = true; fmt++; }

    char tmp[12];
    char c = *fmt++;
    switch (c)
    {
      case 'd': case 'i': case 'u': case 'x': case 'X':
      {
        uint32_t v;
        bool neg = false;
        if ((c == 'd') || (c == 'i'))
        {
          int32_t s = lng ? (int32_t)va_arg(ap, long) : (int32_t)va_arg(ap, int);
          neg = (s < 0);
          v = neg ? (uint32_t)(-(s + 1)) + 1U : (uint32_t)s;
        }
        else
        {
          v = lng ? (uint32_t)va_arg(ap, unsigned long) : (uint32_t)va_arg(ap, unsigned int);
        }
        uint32_t base = ((c == 'x') || (c == 'X')) ? 16U : 10U;
        const char *dig = (c == 'X') ? "0123456789ABCDEF" : "0123456789abcdef";
        size_t n = 0U;
        do { tmp[sizeof(tmp) - 1U - n++] = dig[v % base]; v /= base; } while (v != 0U);
        if (neg)
        {
          if (zero && !left) { put(&o, '-'); if (width > 0U) { width--; } }
          else { tmp[sizeof(tmp) - 1U - n++] = '-'; }
        }
        put_padded(&o, &tmp[sizeof(tmp) - n], n, width, left, (zero && !left) ? '0' : ' ');
        break;
      }
      case 'c':
        tmp[0] = (char)va_arg(ap, int);
        put_padded(&o, tmp, 1U, width, left, ' ');
        break;
      case 's':
      {
        const char *s = va_arg(ap, const char *);
        size_t n = 0U;
        if (s == NULL) { s = "(null)"; }
        while ((s[n] != '\0') && ((prec < 0) || (n < (size_t)prec))) { n++; }
        put_padded(&o, s, n, width, left, ' ');
        break;
      }
      case '%':
        put(&o, '%');
        break;
      case '\0':
        fmt--;
        break;
      default:
        put(&o, '%');
        put(&o, c);
        break;
    }
  }
  if (size > 0U) { buf[(o.len < size) ? o.len : (size - 1U)] = '\0'; }
  return (int)o.len;
}

int fmt_snprintf(char *buf, size_t size, const char *fmt, ...)
{
  va_list ap;
  va_start(ap, fmt);
  int n = fmt_vsnprintf(buf, size, fmt, ap);
  va_end(ap);
  return n;
}
