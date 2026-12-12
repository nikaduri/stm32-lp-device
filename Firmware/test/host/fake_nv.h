/**
 * @file    fake_nv.h
 * @brief   Fake NvPort for host tests: a 43-byte user EEPROM and 2 bytes of
 *          user RAM, write counters and error injection.
 */
#ifndef FAKE_NV_H
#define FAKE_NV_H

#include "settings.h"

typedef struct
{
  uint8_t ee[43];
  uint8_t ram[2];
  int     ee_writes;     /* bytes written to the EEPROM */
  int     ram_writes;
  bool    fail_ee;       /* every EEPROM access fails */
  bool    fail_ram;
  NvPort  port;
} FakeNv;

/* Fresh RV-3028: EEPROM 00h, RAM 00h. */
void fake_nv_init(FakeNv *f);

#endif /* FAKE_NV_H */
