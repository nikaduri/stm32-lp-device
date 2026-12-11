/**
 * @file    bringup.c
 * @brief   Bring-up tests for every part on the two boards.
 *
 * Output goes to the UART log (CON5, PA10, 115200 8N1) and, once the OLED
 * works, to the OLED. Every test prints PASS / FAIL / SKIP / INFO.
 *
 *  #  Test           What it exercises
 *  1  boot           reset cause, wake-up source (Standby flags)
 *  2  vdda           U5 LDO output through VREFINT (expect 2.90..3.10 V)
 *  3  vdd_sw         U4 load switch (PA4); checked through the I2C pull-ups
 *  4  vbat           U3 load switch (PA5) + R2/R3 divider + ADC (PA6)
 *  5  charger        USB 5 V detect (PA9), MCP73831 STAT (PB0), LD1
 *  6  i2c_scan       I2C1 bus (PB6/PB7), pull-ups R4/R5
 *  7  rtc_id         RV-3028 present, status flags, backup switchover config
 *  8  rtc_tick       RV-3028 32 kHz crystal running (seconds advance)
 *  9  rtc_int        RV-3028 countdown -> INT pin (PA2) goes low
 * 10  oled           SSD1306 over SPI1 (PA7/PB3/PB4/PB5), patterns, confirm
 * 11  buttons        BTN1 (PA0, B1) and BTN2 (PA15, B2)
 * 12  buzzer         Q1 + LS1 on TIM2_CH4 (PA3), confirm by ear
 * 13  standby        BTN1 on the status screen (or right after the tests with
 *                    BRINGUP_AUTO_STANDBY): Standby, wake by RTC after N s or by BTN1
 *
 * After the run, a status screen shows the clock, battery and charger.
 * BTN1 = enter Standby test, BTN2 = run all tests again.
 */
#include "bringup.h"
#include "board.h"
#include "gpio.h"
#include "sys.h"
#include "fmt.h"
#include "log.h"
#include "power.h"
#include "adc.h"
#include "i2c.h"
#include "buzzer.h"
#include "rv3028.h"
#include "ssd1306.h"
#include <stdbool.h>

/* BRINGUP_BOTTOM_ONLY=1: the top board (OLED, BTN1/BTN2, coin cell) is not
 * fitted. The OLED and button tests are skipped, the buzzer sounds once for
 * 1 s with no prompt, and nothing waits for a button. */
#ifndef BRINGUP_BOTTOM_ONLY
#define BRINGUP_BOTTOM_ONLY 0
#endif

/* BRINGUP_AUTO_STANDBY=1: enter Standby right after the tests and sleep again
 * after each wake. Default on for the bottom-only build (no screen), off for
 * the full build so the OLED stays on with the status screen. */
/* BRINGUP_STANDBY_ONLY=1: skip everything and go straight to Standby (storage). */
#ifndef BRINGUP_STANDBY_ONLY
#define BRINGUP_STANDBY_ONLY 0
#endif

#ifndef BRINGUP_AUTO_STANDBY
#define BRINGUP_AUTO_STANDBY BRINGUP_BOTTOM_ONLY
#endif
/* Functions that only the full (two-board) build calls. */
#define TOP_BOARD_ONLY __attribute__((unused))

typedef enum { R_SKIP = 0, R_PASS, R_FAIL, R_INFO } Result;

typedef struct
{
  const char *name;
  Result      res;
} TestEntry;

enum
{
  T_BOOT = 0, T_VDDA, T_VDDSW, T_VBAT, T_CHARGER, T_I2C, T_RTC_ID, T_RTC_TICK,
  T_RTC_INT, T_OLED, T_BUTTONS, T_BUZZER, T_STANDBY, T_COUNT
};

static TestEntry s_tests[T_COUNT] = {
  {"boot", R_SKIP},    {"vdda", R_SKIP},     {"vdd_sw", R_SKIP},   {"vbat", R_SKIP},
  {"charger", R_SKIP}, {"i2c_scan", R_SKIP}, {"rtc_id", R_SKIP},   {"rtc_tick", R_SKIP},
  {"rtc_int", R_SKIP}, {"oled", R_SKIP},     {"buttons", R_SKIP},  {"buzzer", R_SKIP},
  {"standby", R_SKIP},
};

static wake_t           s_wake;
static uint32_t         s_rcc_csr;
static bool             s_oled_ok;
static bool             s_rtc_ok;

/* ------------------------------------------------------------ helpers */

static const char *res_str(Result r)
{
  switch (r)
  {
    case R_PASS: return "PASS";
    case R_FAIL: return "FAIL";
    case R_INFO: return "INFO";
    default:     return "SKIP";
  }
}

static void report(int idx, Result r, const char *detail)
{
  s_tests[idx].res = r;
  log_printf("[%-8s] %s  %s\n", s_tests[idx].name, res_str(r), detail ? detail : "");
}

static void oled_title(const char *title)
{
  if (!s_oled_ok) { return; }
  SSD1306_Clear();
  SSD1306_PrintRowf(0U, "%s", title);
  for (uint8_t x = 0U; x < SSD1306_WIDTH; x++) { SSD1306_DrawPixel(x, 9U, true); }
  SSD1306_Update();
}

static void wait_buttons_released(void)
{
  uint32_t t0 = millis();
  while ((btn1_pressed() || btn2_pressed()) && ((millis() - t0) < 5000U)) { }
  delay_ms(30U);
}

/* Waits for one press. Returns 1 for BTN1, 2 for BTN2, 0 on timeout. */
static int wait_button(uint32_t timeout_ms)
{
  uint32_t t0 = millis();
  wait_buttons_released();
  while ((millis() - t0) < timeout_ms)
  {
    if (btn1_pressed()) { delay_ms(30U); if (btn1_pressed()) { wait_buttons_released(); return 1; } }
    if (btn2_pressed()) { delay_ms(30U); if (btn2_pressed()) { wait_buttons_released(); return 2; } }
  }
  return 0;
}

/* Yes/no question answered with the buttons: BTN1 = yes, BTN2 = no. */
static Result ask_yes_no(const char *question)
{
  log_printf("    ? %s  (BTN1 = yes, BTN2 = no)\n", question);
  if (s_oled_ok)
  {
    SSD1306_PrintRowf(5U, "%s", question);
    SSD1306_PrintRowf(6U, "BTN1=yes BTN2=no");
    SSD1306_PrintRowf(7U, " ");
    SSD1306_Update();
  }
  switch (wait_button(BRINGUP_PROMPT_TIMEOUT_MS))
  {
    case 1:  return R_PASS;
    case 2:  return R_FAIL;
    default: log_write("    (no answer, timeout)\n"); return R_SKIP;
  }
}

/* ------------------------------------------------------------ tests */

static void test_boot(void)
{
  char d[96];
  /* Wake reason and reset flags were latched in bringup_run() before anything else. */
  (void)fmt_snprintf(d, sizeof(d), "wake=%s rst=%s%s%s%s SYSCLK=%luHz",
                 power_wake_str(s_wake),
                 (s_rcc_csr & RCC_CSR_PWRRSTF) ? "POR " : "",
                 (s_rcc_csr & RCC_CSR_PINRSTF) ? "PIN " : "",
                 (s_rcc_csr & RCC_CSR_SFTRSTF) ? "SW " : "",
                 (s_rcc_csr & RCC_CSR_IWDGRSTF) ? "IWDG " : "",
                 (unsigned long)SystemCoreClock);
  report(T_BOOT, R_INFO, d);
}

static void test_vdda(void)
{
  char d[64];
  uint32_t mv = adc_vdda_mv();
  Result r = ((mv >= 2900U) && (mv <= 3100U)) ? R_PASS : R_FAIL;
  (void)fmt_snprintf(d, sizeof(d), "VDDA=%lu mV (expect 2900..3100, U5 = 3.0 V)", (unsigned long)mv);
  report(T_VDDA, r, d);
}

static void test_vdd_sw(void)
{
  /* With VDD_SW off, the I2C lines have no pull-up and read low. With it on,
   * R4/R5 pull them high. Read PB6/PB7 through the IDR (works in AF mode too). */
  const uint32_t mask = (1UL << I2C_SCL_PIN) | (1UL << I2C_SDA_PIN);
  bool off_low, on_high;
  power_vdd_sw(false);
  gpio_pull(GPIOB, I2C_SCL_PIN, GPIO_NOPULL);
  gpio_pull(GPIOB, I2C_SDA_PIN, GPIO_NOPULL);
  gpio_mode(GPIOB, I2C_SCL_PIN, GPIO_IN);
  gpio_mode(GPIOB, I2C_SDA_PIN, GPIO_IN);
  delay_ms(20U);
  off_low = ((GPIOB->IDR & mask) != mask);
  power_vdd_sw(true);
  on_high = ((GPIOB->IDR & mask) == mask);
  report(T_VDDSW, on_high ? R_PASS : R_FAIL,
         on_high ? (off_low ? "SCL/SDA follow VDD_SW" : "SCL/SDA high, but also high with VDD_SW off")
                 : "SCL/SDA not high with VDD_SW on: check U4, R4/R5, PA4");
}

static void test_vbat(void)
{
  char d[64];
  uint32_t mv = power_vbat_mv();
  Result r = ((mv >= 3000U) && (mv <= 4350U)) ? R_PASS : R_FAIL;
  (void)fmt_snprintf(d, sizeof(d), "VBAT=%lu mV (expect 3000..4350)", (unsigned long)mv);
  report(T_VBAT, r, d);
}

static void test_charger(void)
{
  char d[80];
  chg_state_t s = power_chg_state();
  (void)fmt_snprintf(d, sizeof(d), "USB=%d STAT=%d -> %s (plug/unplug USB-C and re-run)",
                 power_usb_present() ? 1 : 0, power_chg_stat_high() ? 1 : 0, power_chg_str(s));
  report(T_CHARGER, (s == CHG_INCONSISTENT) ? R_FAIL : R_INFO, d);
}

static void test_i2c_scan(void)
{
  char d[80];
  int n = 0, pos = 0;
  bool rtc = false;
  pos += fmt_snprintf(&d[pos], sizeof(d) - (size_t)pos, "found:");
  for (uint8_t a = 0x08U; a < 0x78U; a++)
  {
    if (i2c_probe(a))
    {
      n++;
      if (a == 0x52U) { rtc = true; }
      if (pos < (int)sizeof(d) - 6) { pos += fmt_snprintf(&d[pos], sizeof(d) - (size_t)pos, " 0x%02X", a); }
    }
  }
  if (n == 0) { (void)fmt_snprintf(d, sizeof(d), "no device answered (expect 0x52)"); }
  report(T_I2C, (rtc && (n == 1)) ? R_PASS : R_FAIL, d);
}

static void test_rtc_id(void)
{
  char d[96];
  uint8_t id = 0U, st = 0U, bkp = 0U;
  bool ee = false;

  if (!RV3028_IsPresent()) { report(T_RTC_ID, R_FAIL, "no ACK at 0x52"); return; }
  if ((RV3028_ReadReg(RV3028_REG_ID, &id) != 0) ||
      (RV3028_ReadReg(RV3028_REG_STATUS, &st) != 0))
  {
    report(T_RTC_ID, R_FAIL, "register read failed");
    return;
  }
  log_printf("    ID=0x%02X STATUS=0x%02X%s%s\n", id, st,
             (st & RV3028_STATUS_PORF) ? " PORF(lost power)" : "",
             (st & RV3028_STATUS_BSF) ? " BSF(ran on backup)" : "");

  if (RV3028_ConfigureBackup(&ee) != 0)
  {
    report(T_RTC_ID, R_FAIL, "backup switchover config failed");
    return;
  }
  (void)RV3028_ReadReg(RV3028_REG_EE_BACKUP, &bkp);
  log_printf("    EEPROM backup reg=0x%02X (BSM=DSM, TCE=off)%s\n", bkp, ee ? " [EEPROM updated]" : "");

  if ((st & RV3028_STATUS_PORF) != 0U)
  {
    RV3028_Time t;
    RV3028_TimeFromBuild(&t);
    (void)RV3028_SetTime(&t);
    log_printf("    clock set from build time %04u-%02u-%02u %02u:%02u:%02u\n",
               t.year, t.month, t.date, t.hour, t.min, t.sec);
  }
  (void)RV3028_ClearStatus(RV3028_STATUS_PORF | RV3028_STATUS_BSF | RV3028_STATUS_AF |
                           RV3028_STATUS_TF | RV3028_STATUS_EVF | RV3028_STATUS_UF);
  s_rtc_ok = true;
  (void)fmt_snprintf(d, sizeof(d), "RV-3028 ID=0x%02X", id);
  report(T_RTC_ID, R_PASS, d);
}

static void test_rtc_tick(void)
{
  RV3028_Time a, b;
  char d[64];
  if (!s_rtc_ok) { report(T_RTC_TICK, R_SKIP, "RTC not found"); return; }
  if (RV3028_GetTime(&a) != 0) { report(T_RTC_TICK, R_FAIL, "read failed"); return; }
  delay_ms(2200U);
  if (RV3028_GetTime(&b) != 0) { report(T_RTC_TICK, R_FAIL, "read failed"); return; }
  uint32_t sa = a.hour * 3600U + a.min * 60U + a.sec;
  uint32_t sb = b.hour * 3600U + b.min * 60U + b.sec;
  uint32_t dt = (sb + 86400U - sa) % 86400U;
  (void)fmt_snprintf(d, sizeof(d), "%02u:%02u:%02u -> %02u:%02u:%02u (+%lus in 2.2s)",
                 a.hour, a.min, a.sec, b.hour, b.min, b.sec, (unsigned long)dt);
  report(T_RTC_TICK, ((dt == 2U) || (dt == 3U)) ? R_PASS : R_FAIL, d);
}

static void test_rtc_int(void)
{
  char d[64];
  uint8_t st = 0U;
  if (!s_rtc_ok) { report(T_RTC_INT, R_SKIP, "RTC not found"); return; }
  if (rtc_int_active()) { report(T_RTC_INT, R_FAIL, "INT (PA2) low before test: short or flag set"); return; }
  if (RV3028_StartCountdown(2U) != 0) { report(T_RTC_INT, R_FAIL, "timer setup failed"); return; }

  uint32_t t0 = millis();
  while (!rtc_int_active() && ((millis() - t0) < 4000U)) { }
  uint32_t dt = millis() - t0;
  bool low = rtc_int_active();
  (void)RV3028_ReadReg(RV3028_REG_STATUS, &st);
  (void)RV3028_StopCountdown();
  delay_ms(2U);
  bool released = !rtc_int_active();

  (void)fmt_snprintf(d, sizeof(d), "INT low after %lu ms, TF=%d, released=%d",
                 (unsigned long)dt, (st & RV3028_STATUS_TF) ? 1 : 0, released ? 1 : 0);
  report(T_RTC_INT, (low && released && (dt >= 1000U)) ? R_PASS : R_FAIL, d);
}

TOP_BOARD_ONLY static void test_oled(void)
{
  SSD1306_Init();
  s_oled_ok = true;   /* SPI is TX only: the eye decides */

  SSD1306_Fill(0xFF);              SSD1306_Update(); delay_ms(800U);
  SSD1306_Checkerboard(8U);        SSD1306_Update(); delay_ms(800U);
  SSD1306_Clear();
  SSD1306_DrawRect(0U, 0U, SSD1306_WIDTH, SSD1306_HEIGHT);
  SSD1306_PrintBig(10U, 8U, "OLED OK?");
  SSD1306_Print(2U, 3U, "frame, 2 lines,");
  SSD1306_Update();

  Result r = ask_yes_no("Fill+checker+text OK?");
  if (r == R_FAIL) { s_oled_ok = false; }
  report(T_OLED, r, (r == R_PASS) ? "confirmed by user" : (r == R_FAIL) ? "user says no" : "no answer");
}

TOP_BOARD_ONLY static void test_buttons(void)
{
  bool b1 = false, b2 = false;
  oled_title("Buttons");
  log_write("    press BTN1 (B1)...\n");
  if (s_oled_ok) { SSD1306_PrintRowf(2U, "Press BTN1"); SSD1306_Update(); }
  b1 = (wait_button(BRINGUP_PROMPT_TIMEOUT_MS) == 1);
  log_printf("    BTN1 %s\n", b1 ? "ok" : "NOT seen");

  log_write("    press BTN2 (B2)...\n");
  if (s_oled_ok)
  {
    SSD1306_PrintRowf(2U, "BTN1 %s", b1 ? "ok" : "FAIL");
    SSD1306_PrintRowf(3U, "Press BTN2");
    SSD1306_Update();
  }
  b2 = (wait_button(BRINGUP_PROMPT_TIMEOUT_MS) == 2);
  log_printf("    BTN2 %s\n", b2 ? "ok" : "NOT seen");

  report(T_BUTTONS, (b1 && b2) ? R_PASS : R_FAIL,
         b1 ? (b2 ? "BTN1 + BTN2" : "BTN2 missing") : "BTN1 missing");
}

static void test_buzzer(void)
{
#if BRINGUP_BOTTOM_ONLY
  buzzer_beep(BUZZER_RESONANT_HZ, 1000U);
  report(T_BUZZER, R_INFO, "one 4 kHz beep for 1 s (listen)");
  return;
#endif
  oled_title("Buzzer");
  if (s_oled_ok) { SSD1306_PrintRowf(2U, "4kHz beeps, sweep"); SSD1306_Update(); }
  for (int i = 0; i < 3; i++) { buzzer_beep(BUZZER_RESONANT_HZ, 150U); delay_ms(150U); }
  buzzer_sweep(2000U, 5000U, 100U, 40U);
  Result r = ask_yes_no("Heard beeps+sweep?");
  report(T_BUZZER, r, (r == R_PASS) ? "confirmed by user" : (r == R_FAIL) ? "user says no" : "no answer");
}

/* ------------------------------------------------------------ menu */

static void print_summary(void)
{
  int fails = 0;
  log_write("\n========== SUMMARY ==========\n");
  for (int i = 0; i < T_COUNT; i++)
  {
    log_printf("  %-9s %s\n", s_tests[i].name, res_str(s_tests[i].res));
    if (s_tests[i].res == R_FAIL) { fails++; }
  }
  log_printf("  => %d FAIL\n=============================\n", fails);

  if (s_oled_ok && !BRINGUP_BOTTOM_ONLY)
  {
    SSD1306_Clear();
    uint8_t row = 0U, col = 0U;
    for (int i = 0; i < T_COUNT; i++)
    {
      char b[11];
      (void)fmt_snprintf(b, sizeof(b), "%-6.6s%c", s_tests[i].name,
                     (s_tests[i].res == R_PASS) ? '+' : (s_tests[i].res == R_FAIL) ? 'X' :
                     (s_tests[i].res == R_INFO) ? 'i' : '-');
      SSD1306_Print(col, row, b);
      if (++row == 7U) { row = 0U; col = 11U; }
    }
    SSD1306_PrintRowf(7U, "%d FAIL  any btn: next", fails);
    SSD1306_Update();
    (void)wait_button(BRINGUP_PROMPT_TIMEOUT_MS);
  }
}

static void run_all_tests(void)
{
  log_write("\n--- running bring-up tests ---\n");
  test_boot();
  test_vdda();
  test_vdd_sw();       /* leaves VDD_SW on */
  test_vbat();
  test_charger();
  test_i2c_scan();
  test_rtc_id();
  test_rtc_tick();
  test_rtc_int();
#if BRINGUP_BOTTOM_ONLY
  report(T_OLED, R_SKIP, "top board not fitted");
  report(T_BUTTONS, R_SKIP, "top board not fitted");
#else
  test_oled();
  test_buttons();
#endif
  test_buzzer();
  print_summary();
}

/* rtc_wake: arm the RV-3028 countdown so the board wakes by itself after
 * BRINGUP_STANDBY_WAKE_S. Without it only BTN1 (or a reset) wakes the board. */
static void standby_test(bool rtc_wake)
{
  if (rtc_wake) { log_printf("\n--- standby: RTC wakes in %u s, or press BTN1 ---\n", (unsigned)BRINGUP_STANDBY_WAKE_S); }
  else          { log_write("\n--- standby until BTN1 or reset ---\n"); }
  log_write("    Disconnect the debugger and measure battery current now.\n");
  if (s_oled_ok)
  {
    oled_title("Standby test");
    SSD1306_PrintRowf(2U, "RTC wake in %us", (unsigned)BRINGUP_STANDBY_WAKE_S);
    SSD1306_PrintRowf(3U, "or press BTN1");
    SSD1306_PrintRowf(4U, "(screen goes off)");
    SSD1306_Update();
    delay_ms(1500U);
  }

  wait_buttons_released();
  if (rtc_wake && s_rtc_ok && (RV3028_StartCountdown(BRINGUP_STANDBY_WAKE_S) != 0))
  {
    log_write("    RTC timer setup failed, only BTN1 can wake\n");
  }

  if (s_oled_ok) { SSD1306_DisplayOn(false); }
  buzzer_off();
  /* Drive OLED lines low so nothing back-powers the panel through its IOs. */
  gpio_clr(OLED_CS_PORT, OLED_CS_PIN);
  gpio_clr(OLED_DC_PORT, OLED_DC_PIN);
  power_vdd_sw(false);
  power_enter_standby();
}

/* Shows/logs status every second. run_ms = 0 runs forever. Returns true when
 * BTN2 asks for a test rerun, false when run_ms has passed. */
static bool status_screen_loop(uint32_t run_ms)
{
  uint32_t last = 0U;
  const uint32_t t0 = millis();
  for (;;)
  {
    if ((run_ms != 0U) && ((millis() - t0) >= run_ms)) { return false; }
    if ((millis() - last) >= 1000U)
    {
      RV3028_Time t = {0};
      last = millis();
      bool tok = s_rtc_ok && (RV3028_GetTime(&t) == 0);
      uint32_t vbat = power_vbat_mv();
      chg_state_t cs = power_chg_state();
      if (s_oled_ok)
      {
        SSD1306_Clear();
        SSD1306_PrintRowf(0U, "%s", tok ? "" : "RTC ?");
        if (tok)
        {
          char b[12];
          (void)fmt_snprintf(b, sizeof(b), "%02u:%02u:%02u", t.hour, t.min, t.sec);
          SSD1306_PrintBig(16U, 0U, b);
          SSD1306_PrintRowf(3U, "%04u-%02u-%02u", t.year, t.month, t.date);
        }
        SSD1306_PrintRowf(4U, "VBAT %lu mV", (unsigned long)vbat);
        SSD1306_PrintRowf(5U, "USB: %s", power_chg_str(cs));
        SSD1306_PrintRowf(6U, "BTN1 standby test");
        SSD1306_PrintRowf(7U, "BTN2 rerun tests");
        SSD1306_Update();
      }
      if (tok)
      {
        log_printf("%04u-%02u-%02u %02u:%02u:%02u  VBAT=%lu mV  %s\n", t.year, t.month, t.date,
                   t.hour, t.min, t.sec, (unsigned long)vbat, power_chg_str(cs));
      }
    }
#if !BRINGUP_BOTTOM_ONLY
    if (btn1_pressed()) { delay_ms(30U); if (btn1_pressed()) { standby_test(true); } }
    if (btn2_pressed()) { delay_ms(30U); if (btn2_pressed()) { wait_buttons_released(); return true; } }
#endif
  }
}

/* ------------------------------------------------------------ entry */

void bringup_run(void)
{
  s_wake = power_wake_reason(&s_rcc_csr);
  log_init();
  log_write("\n\n=== Birthday device bring-up ===\n");
  log_printf("build %s %s%s\n", __DATE__, __TIME__, BRINGUP_BOTTOM_ONLY ? " (bottom board only)" : "");

#if BRINGUP_STANDBY_ONLY
  /* Storage build: no tests. Make sure no RTC countdown can wake the board,
   * then sleep with VDD_SW off until BTN1 or reset (BTN1 just sleeps again). */
  (void)s_wake;
  power_vdd_sw(true);
  if (RV3028_IsPresent()) { (void)RV3028_StopCountdown(); }
  standby_test(false);   /* does not return */
  for (;;) { }
#endif

  if (s_wake != WAKE_POWER_ON)
  {
    /* Back from the Standby test: report how the board woke up. */
    Result r = ((s_wake == WAKE_STANDBY_RTC) || (s_wake == WAKE_STANDBY_BTN1)) ? R_PASS : R_FAIL;
    report(T_STANDBY, r, power_wake_str(s_wake));
    power_vdd_sw(true);
    if (RV3028_IsPresent()) { s_rtc_ok = true; (void)RV3028_StopCountdown(); }
#if !BRINGUP_BOTTOM_ONLY
    SSD1306_Init();
    s_oled_ok = true;
    oled_title("Woke from Standby");
    SSD1306_PrintRowf(2U, "%s", power_wake_str(s_wake));
    SSD1306_Update();
#endif
    buzzer_beep(BUZZER_RESONANT_HZ, 100U);
    delay_ms(1500U);
    /* Stay awake only briefly, then sleep until BTN1 so the battery lasts.
     * BTN2 during the status screen reruns the tests first. */
#if BRINGUP_AUTO_STANDBY
    while (status_screen_loop(BRINGUP_AWAKE_MS)) { run_all_tests(); }
    standby_test(false);   /* does not return */
    for (;;) { }
#else
    for (;;) { (void)status_screen_loop(0U); run_all_tests(); }
#endif
  }

  /* Power-on: run the tests once, then the Standby test (RTC wake after
   * BRINGUP_STANDBY_WAKE_S or BTN1). The wake path above reports how the board
   * woke up and goes back to Standby. */
  run_all_tests();
#if BRINGUP_AUTO_STANDBY
  standby_test(true);   /* does not return */
  for (;;) { }
#else
  /* Keep the OLED on with the clock/VBAT/charger screen. BTN1 runs the
   * Standby test, BTN2 reruns the tests. */
  for (;;) { (void)status_screen_loop(0U); run_all_tests(); }
#endif
}
