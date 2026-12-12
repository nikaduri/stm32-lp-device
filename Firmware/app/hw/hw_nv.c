/**
 * @file    hw_nv.c
 * @brief   NvPort on the RV-3028 user EEPROM and user RAM.
 *          STUB: power, input and persistence workstream (VDD_SW must be on).
 */
#include "hw.h"
#include "rv3028.h"

static int ee_read(void *ctx, uint8_t a, uint8_t *b, uint8_t n)        { (void)ctx; (void)a; (void)b; (void)n; return -1; }
static int ee_write(void *ctx, uint8_t a, const uint8_t *b, uint8_t n) { (void)ctx; (void)a; (void)b; (void)n; return -1; }
static int ram_read(void *ctx, uint8_t i, uint8_t *v)                  { (void)ctx; (void)i; (void)v; return -1; }
static int ram_write(void *ctx, uint8_t i, uint8_t v)                  { (void)ctx; (void)i; (void)v; return -1; }

static const NvPort s_port = { 0, ee_read, ee_write, ram_read, ram_write };

const NvPort *hw_nv_port(void) { return &s_port; }
