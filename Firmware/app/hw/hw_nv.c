/**
 * @file    hw_nv.c
 * @brief   NvPort on the RV-3028 user EEPROM (00h..2Ah, through EEADDR /
 *          EEDATA / EECMD) and user RAM (registers 1Fh, 20h).
 *          VDD_SW must be on (the I2C pull-ups hang on it).
 *
 * EEPROM access (RV-3028-C7 application manual, EEPROM memory commands):
 *   EERD = 1 (stop the automatic refresh), wait EEbusy = 0,
 *   EEADDR = addr, [EEDATA = byte], EECMD = 00h then 21h (write one byte)
 *   or 22h (read one byte), wait EEbusy = 0, [read EEDATA], EERD back.
 * A byte write takes about 10 ms (EEbusy); settings.c writes only the bytes
 * that changed, so a normal Shutdown writes none.
 */
#include "hw.h"
#include "rv3028.h"
#include "sys.h"
#include "board.h"

#define REG_USER_RAM1   0x1FU
#define EE_USER_SIZE    43U      /* 00h..2Ah */
#define EECMD_FIRST     0x00U
#define EECMD_WRITE_ONE 0x21U
#define EECMD_READ_ONE  0x22U
#define EE_TIMEOUT_MS   50U

static int ee_wait_idle(void)
{
  uint32_t t0 = millis();
  for (;;)
  {
    uint8_t s;
    int st = RV3028_ReadReg(RV3028_REG_STATUS, &s);
    if (st != 0) { return st; }
    if ((s & RV3028_STATUS_EEBUSY) == 0U) { return 0; }
    if ((millis() - t0) >= EE_TIMEOUT_MS) { return -2; }
    __WFI();   /* next SysTick */
  }
}

/* EERD = 1 for the access, returns the previous CTRL1 EERD bit. */
static int ee_begin(uint8_t *old_eerd)
{
  uint8_t c1;
  int st = RV3028_ReadReg(RV3028_REG_CTRL1, &c1);
  if (st != 0) { return st; }
  *old_eerd = (uint8_t)(c1 & RV3028_CTRL1_EERD);
  if (*old_eerd == 0U) { st = RV3028_WriteReg(RV3028_REG_CTRL1, (uint8_t)(c1 | RV3028_CTRL1_EERD)); }
  if (st == 0) { st = ee_wait_idle(); }
  return st;
}

static void ee_end(uint8_t old_eerd)
{
  if (old_eerd == 0U) { (void)RV3028_UpdateBits(RV3028_REG_CTRL1, RV3028_CTRL1_EERD, 0U); }
}

static int ee_cmd(uint8_t addr, uint8_t cmd)
{
  int st = RV3028_WriteReg(RV3028_REG_EEADDR, addr);
  if (st == 0) { st = RV3028_WriteReg(RV3028_REG_EECMD, EECMD_FIRST); }
  if (st == 0) { st = RV3028_WriteReg(RV3028_REG_EECMD, cmd); }
  if (st == 0) { st = ee_wait_idle(); }
  return st;
}

static int ee_read(void *ctx, uint8_t a, uint8_t *b, uint8_t n)
{
  uint8_t old;
  int st;
  (void)ctx;
  if (((uint16_t)a + n) > EE_USER_SIZE) { return -3; }
  st = ee_begin(&old);
  for (uint8_t i = 0U; (st == 0) && (i < n); i++)
  {
    st = ee_cmd((uint8_t)(a + i), EECMD_READ_ONE);
    if (st == 0) { st = RV3028_ReadReg(RV3028_REG_EEDATA, &b[i]); }
  }
  ee_end(old);
  return st;
}

static int ee_write(void *ctx, uint8_t a, const uint8_t *b, uint8_t n)
{
  uint8_t old;
  int st;
  (void)ctx;
  if (((uint16_t)a + n) > EE_USER_SIZE) { return -3; }
  st = ee_begin(&old);
  for (uint8_t i = 0U; (st == 0) && (i < n); i++)
  {
    st = RV3028_WriteReg(RV3028_REG_EEDATA, b[i]);
    if (st == 0) { st = ee_cmd((uint8_t)(a + i), EECMD_WRITE_ONE); }
  }
  ee_end(old);
  return st;
}

static int ram_read(void *ctx, uint8_t i, uint8_t *v)
{
  (void)ctx;
  if (i > 1U) { return -3; }
  return RV3028_ReadReg((uint8_t)(REG_USER_RAM1 + i), v);
}

static int ram_write(void *ctx, uint8_t i, uint8_t v)
{
  (void)ctx;
  if (i > 1U) { return -3; }
  return RV3028_WriteReg((uint8_t)(REG_USER_RAM1 + i), v);
}

static const NvPort s_port = { 0, ee_read, ee_write, ram_read, ram_write };

const NvPort *hw_nv_port(void) { return &s_port; }
