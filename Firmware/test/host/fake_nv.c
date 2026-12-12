/**
 * @file    fake_nv.c
 * @brief   See fake_nv.h.
 */
#include "fake_nv.h"
#include <string.h>

static int ee_read(void *ctx, uint8_t a, uint8_t *b, uint8_t n)
{
  FakeNv *f = ctx;
  if (f->fail_ee || (a + n) > sizeof(f->ee)) { return -1; }
  memcpy(b, &f->ee[a], n);
  return 0;
}

static int ee_write(void *ctx, uint8_t a, const uint8_t *b, uint8_t n)
{
  FakeNv *f = ctx;
  if (f->fail_ee || (a + n) > sizeof(f->ee)) { return -1; }
  memcpy(&f->ee[a], b, n);
  f->ee_writes += n;
  return 0;
}

static int ram_read(void *ctx, uint8_t i, uint8_t *v)
{
  FakeNv *f = ctx;
  if (f->fail_ram || i > 1U) { return -1; }
  *v = f->ram[i];
  return 0;
}

static int ram_write(void *ctx, uint8_t i, uint8_t v)
{
  FakeNv *f = ctx;
  if (f->fail_ram || i > 1U) { return -1; }
  f->ram[i] = v;
  f->ram_writes++;
  return 0;
}

void fake_nv_init(FakeNv *f)
{
  memset(f, 0, sizeof(*f));
  f->port.ctx = f;
  f->port.eeprom_read = ee_read;
  f->port.eeprom_write = ee_write;
  f->port.ram_read = ram_read;
  f->port.ram_write = ram_write;
}
