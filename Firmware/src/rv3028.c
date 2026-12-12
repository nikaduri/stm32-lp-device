/**
 * @file    rv3028.c
 * @brief   Minimal RV-3028-C7 driver. See rv3028.h.

 */
#include "rv3028.h"
#include <string.h>

#include "i2c.h"
#include "sys.h"

static uint8_t bcd2bin(uint8_t v) { return (uint8_t)((v >> 4) * 10U + (v & 0x0FU)); }
static uint8_t bin2bcd(uint8_t v) { return (uint8_t)(((v / 10U) << 4) | (v % 10U)); }

int RV3028_Read(uint8_t reg, uint8_t *buf, uint16_t len)
{
  return i2c_mem_read(RV3028_I2C_ADDR, reg, buf, (uint8_t)len);
}

int RV3028_Write(uint8_t reg, const uint8_t *buf, uint16_t len)
{
  return i2c_mem_write(RV3028_I2C_ADDR, reg, buf, (uint8_t)len);
}

int RV3028_ReadReg(uint8_t reg, uint8_t *val) { return RV3028_Read(reg, val, 1U); }

int RV3028_WriteReg(uint8_t reg, uint8_t val) { return RV3028_Write(reg, &val, 1U); }

int RV3028_UpdateBits(uint8_t reg, uint8_t mask, uint8_t val)
{
  uint8_t v;
  int st = RV3028_ReadReg(reg, &v);
  if (st != 0) { return st; }
  v = (uint8_t)((v & (uint8_t)~mask) | (val & mask));
  return RV3028_WriteReg(reg, v);
}

bool RV3028_IsPresent(void)
{
  for (int i = 0; i < 3; i++) { if (i2c_probe(RV3028_I2C_ADDR)) { return true; } }
  return false;
}

int RV3028_GetTime(RV3028_Time *t)
{
  uint8_t r[7];
  int st = RV3028_Read(RV3028_REG_SECONDS, r, sizeof(r));
  if (st != 0) { return st; }
  t->sec     = bcd2bin(r[0] & 0x7FU);
  t->min     = bcd2bin(r[1] & 0x7FU);
  t->hour    = bcd2bin(r[2] & 0x3FU);
  t->weekday = r[3] & 0x07U;
  t->date    = bcd2bin(r[4] & 0x3FU);
  t->month   = bcd2bin(r[5] & 0x1FU);
  t->year    = (uint16_t)(2000U + bcd2bin(r[6]));
  return 0;
}

int RV3028_SetTime(const RV3028_Time *t)
{
  uint8_t r[7];
  r[0] = bin2bcd(t->sec);
  r[1] = bin2bcd(t->min);
  r[2] = bin2bcd(t->hour);
  r[3] = t->weekday & 0x07U;
  r[4] = bin2bcd(t->date);
  r[5] = bin2bcd(t->month);
  r[6] = bin2bcd((uint8_t)(t->year % 100U));
  return RV3028_Write(RV3028_REG_SECONDS, r, sizeof(r));
}

int RV3028_ClearStatus(uint8_t flags)
{
  /* Flags clear on a written 0 and ignore a written 1 (EEbusy is read-only),
   * so one plain write clears exactly these. A read-modify-write could
   * wipe a flag that gets set between the read and the write. */
  return RV3028_WriteReg(RV3028_REG_STATUS, (uint8_t)~(flags & 0x7FU));
}

static int rv3028_wait_ee_idle(void)
{
  uint8_t s;
  uint32_t t0 = millis();
  do
  {
    int st = RV3028_ReadReg(RV3028_REG_STATUS, &s);
    if (st != 0) { return st; }
    if ((s & RV3028_STATUS_EEBUSY) == 0U) { return 0; }
  } while ((millis() - t0) < 200U);
  return -2;
}

int RV3028_ConfigureBackup(bool *eeprom_written)
{
  int st;
  uint8_t cur_bkp, cur_clk;
  uint8_t want_bkp, want_clk;

  *eeprom_written = false;

  /* 24 h mode */
  st = RV3028_UpdateBits(RV3028_REG_CTRL2, RV3028_CTRL2_12_24, 0x00U);
  if (st != 0) { return st; }

  st = RV3028_ReadReg(RV3028_REG_EE_BACKUP, &cur_bkp);
  if (st == 0) { st = RV3028_ReadReg(RV3028_REG_EE_CLKOUT, &cur_clk); }
  if (st != 0) { return st; }

  /* Keep EEOffset[0] (bit 7) and TCR; trickle charger OFF (BT1 is a primary
   * cell), FEDE=1 (manual: always 1), BSM = direct switching (a 1.5 V cell is
   * below the 2.0 V threshold of level switching mode), no BSIE. */
  want_bkp = (uint8_t)((cur_bkp & 0x83U) | RV3028_BKP_FEDE | RV3028_BKP_BSM_DSM);
  want_bkp &= (uint8_t)~(RV3028_BKP_TCE | RV3028_BKP_BSIE);

  /* CLKOUT is not used on this board, but it leaves the factory running at
   * 32.768 kHz, which costs about 1 uA (manual: IDD = C x V x f), ten times
   * the rest of the 3 V domain in Shutdown. Off: CLKOE = 0 and FD = 111.
   * PORIE stays as it is (0: no interrupt on power-on reset). */
  want_clk = (uint8_t)((cur_clk & (uint8_t)~(RV3028_CLK_CLKOE | RV3028_CLK_FD_MASK)) | RV3028_CLK_FD_OFF);

  if ((want_bkp == cur_bkp) && (want_clk == cur_clk)) { return 0; }

  /* EEPROM update procedure (App manual 4.6): EERD=1, write the RAM
   * mirrors, EECMD=00h then 11h (update all configuration EEPROM), wait
   * EEbusy=0, EERD=0. The RAM mirrors act at once. */
  st = RV3028_UpdateBits(RV3028_REG_CTRL1, RV3028_CTRL1_EERD, RV3028_CTRL1_EERD);
  if (st == 0) { st = rv3028_wait_ee_idle(); }
  if (st == 0) { st = RV3028_WriteReg(RV3028_REG_EE_BACKUP, want_bkp); }
  if (st == 0) { st = RV3028_WriteReg(RV3028_REG_EE_CLKOUT, want_clk); }
  if (st == 0) { st = RV3028_WriteReg(RV3028_REG_EECMD, 0x00U); }
  if (st == 0) { st = RV3028_WriteReg(RV3028_REG_EECMD, 0x11U); }
  if (st == 0) { delay_ms(70U); st = rv3028_wait_ee_idle(); }
  (void)RV3028_UpdateBits(RV3028_REG_CTRL1, RV3028_CTRL1_EERD, 0x00U);
  if (st == 0) { *eeprom_written = true; }
  return st;
}

int RV3028_StartCountdown(uint16_t seconds)
{
  int st;
  uint8_t tv[2];

  if ((seconds == 0U) || (seconds > 4095U)) { return -4; }

  /* Stop timer, disable its interrupt, clear TF. */
  st = RV3028_UpdateBits(RV3028_REG_CTRL1, RV3028_CTRL1_TE, 0x00U);
  if (st == 0) { st = RV3028_UpdateBits(RV3028_REG_CTRL2, RV3028_CTRL2_TIE, 0x00U); }
  if (st == 0) { st = RV3028_ClearStatus(RV3028_STATUS_TF); }

  tv[0] = (uint8_t)(seconds & 0xFFU);
  tv[1] = (uint8_t)((seconds >> 8) & 0x0FU);
  if (st == 0) { st = RV3028_Write(RV3028_REG_TIMER0, tv, 2U); }

  /* Single shot (TRPT=0), 1 Hz clock, interrupt on INT, then start. */
  if (st == 0)
  {
    st = RV3028_UpdateBits(RV3028_REG_CTRL1,
                           RV3028_CTRL1_TRPT | RV3028_CTRL1_TD_MASK,
                           RV3028_CTRL1_TD_1HZ);
  }
  if (st == 0) { st = RV3028_UpdateBits(RV3028_REG_CTRL2, RV3028_CTRL2_TIE, RV3028_CTRL2_TIE); }
  if (st == 0) { st = RV3028_UpdateBits(RV3028_REG_CTRL1, RV3028_CTRL1_TE, RV3028_CTRL1_TE); }
  return st;
}

int RV3028_StopCountdown(void)
{
  int st = RV3028_UpdateBits(RV3028_REG_CTRL1, RV3028_CTRL1_TE, 0x00U);
  if (st == 0) { st = RV3028_UpdateBits(RV3028_REG_CTRL2, RV3028_CTRL2_TIE, 0x00U); }
  if (st == 0) { st = RV3028_ClearStatus(RV3028_STATUS_TF); }
  return st;
}

int RV3028_SetDateAlarm(uint8_t date, uint8_t hour, uint8_t min)
{
  int st;
  uint8_t a[3];

  st = RV3028_UpdateBits(RV3028_REG_CTRL2, RV3028_CTRL2_AIE, 0x00U);
  if (st == 0) { st = RV3028_ClearStatus(RV3028_STATUS_AF); }
  /* WADA=1: the weekday/date alarm register holds a date. */
  if (st == 0) { st = RV3028_UpdateBits(RV3028_REG_CTRL1, RV3028_CTRL1_WADA, RV3028_CTRL1_WADA); }

  /* AE_x bit 7 = 0 means "compare this field". */
  a[0] = bin2bcd(min);
  a[1] = bin2bcd(hour);
  a[2] = bin2bcd(date);
  if (st == 0) { st = RV3028_Write(RV3028_REG_ALM_MIN, a, 3U); }
  if (st == 0) { st = RV3028_UpdateBits(RV3028_REG_CTRL2, RV3028_CTRL2_AIE, RV3028_CTRL2_AIE); }
  return st;
}

int RV3028_DisableAlarm(void)
{
  static const uint8_t off[3] = {0x80U, 0x80U, 0x80U};
  int st = RV3028_UpdateBits(RV3028_REG_CTRL2, RV3028_CTRL2_AIE, 0x00U);
  if (st == 0) { st = RV3028_Write(RV3028_REG_ALM_MIN, off, 3U); }
  if (st == 0) { st = RV3028_ClearStatus(RV3028_STATUS_AF); }
  return st;
}

void RV3028_TimeFromBuild(RV3028_Time *t)
{
  static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
  const char *d = __DATE__;   /* "Mmm dd yyyy" */
  const char *tm = __TIME__;  /* "hh:mm:ss"    */
  uint8_t m = 1U;

  for (uint8_t i = 0U; i < 12U; i++)
  {
    if (strncmp(&months[i * 3U], d, 3) == 0) { m = (uint8_t)(i + 1U); break; }
  }
  t->month   = m;
  t->date    = (uint8_t)(((d[4] == ' ') ? 0 : (d[4] - '0')) * 10 + (d[5] - '0'));
  t->year    = (uint16_t)((d[7] - '0') * 1000 + (d[8] - '0') * 100 + (d[9] - '0') * 10 + (d[10] - '0'));
  t->hour    = (uint8_t)((tm[0] - '0') * 10 + (tm[1] - '0'));
  t->min     = (uint8_t)((tm[3] - '0') * 10 + (tm[4] - '0'));
  t->sec     = (uint8_t)((tm[6] - '0') * 10 + (tm[7] - '0'));
  {
    /* Sakamoto's day-of-week, 0 = Sunday */
    static const uint8_t k[12] = {0U, 3U, 2U, 5U, 0U, 3U, 5U, 1U, 4U, 6U, 2U, 4U};
    uint16_t y = (uint16_t)(t->year - ((t->month < 3U) ? 1U : 0U));
    t->weekday = (uint8_t)((y + y / 4U - y / 100U + y / 400U + k[t->month - 1U] + t->date) % 7U);
  }
}
