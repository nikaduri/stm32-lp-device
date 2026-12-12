/**
 * @file    test_battery.c
 * @brief   BatteryGauge: OCV curve, monotonic shown %, noise, load sag,
 *          plug/unplug, LOW/EMPTY thresholds, saved value across Shutdown.
 */
#include "test.h"
#include "battery.h"
#include "config.h"
#include "rng.h"

/* Voltage drop (mV) of `ma` through the cell's internal resistance. */
static uint16_t sag(uint16_t ma) { return (uint16_t)(((uint32_t)ma * CFG_BATT_RINT_MOHM) / 1000U); }

/* Lowest rested mV that reads as `pct`. */
static uint16_t mv_for(uint8_t pct)
{
  for (uint16_t mv = 3000U; mv < 4400U; mv++)
  {
    if (batt_ocv_to_percent(mv) >= pct) { return mv; }
  }
  return 4400U;
}

/* Signed noise in [-amp, +amp]. */
static int noise(uint32_t *seed, int amp) { return (int)rng_below(seed, (uint32_t)(2 * amp + 1)) - amp; }

static BatteryGauge woke(uint8_t saved, uint16_t rested_mv, ChargerState chg)
{
  BatteryGauge g;
  batt_init(&g, saved);
  batt_update_rested(&g, rested_mv, chg);
  return g;
}

/* ------------------------------------------------------------ the curve */

TEST(batt_curve_end_points)
{
  CHECK_EQ_INT(0, batt_ocv_to_percent(CFG_BATT_EMPTY_MV));
  CHECK_EQ_INT(0, batt_ocv_to_percent(3000U));
  CHECK_EQ_INT(0, batt_ocv_to_percent(0U));
  CHECK_EQ_INT(100, batt_ocv_to_percent(CFG_BATT_FULL_MV));
  CHECK_EQ_INT(100, batt_ocv_to_percent(4250U));
  CHECK_EQ_INT(100, batt_ocv_to_percent(0xFFFFU));
}

TEST(batt_curve_is_monotonic_and_not_linear)
{
  uint8_t prev = 0U;
  for (uint16_t mv = 3000U; mv <= 4300U; mv++)
  {
    uint8_t p = batt_ocv_to_percent(mv);
    CHECK(p >= prev);
    CHECK(p <= 100U);
    prev = p;
  }
  /* LiPo shape: the knee near empty holds little charge, the 3.7-3.9 V
   * plateau holds most of it. A linear map would put 3.6 V at 35 %. */
  CHECK(batt_ocv_to_percent(3600U) < 12U);
  CHECK(batt_ocv_to_percent(3800U) > 35U);
  CHECK(batt_ocv_to_percent(3800U) < 60U);
  CHECK(batt_ocv_to_percent(4000U) > 70U);
  CHECK(batt_ocv_to_percent(4000U) < 90U);
}

/* ------------------------------------------------------------ cold boot and saved */

TEST(batt_cold_boot_unknown_takes_the_rested_reading)
{
  BatteryGauge g;
  batt_init(&g, BATT_SAVED_UNKNOWN);
  CHECK_EQ_INT(BATT_SAVED_UNKNOWN, batt_saved(&g));
  batt_update_rested(&g, 3900U, CHARGER_NONE);
  CHECK_EQ_INT(batt_ocv_to_percent(3900U), batt_percent(&g));
  CHECK_EQ_INT(BATT_NORMAL, batt_state(&g));
  CHECK_EQ_INT(batt_percent(&g), batt_saved(&g));
  CHECK(!batt_usb(&g));
}

TEST(batt_cold_boot_any_invalid_saved_value_is_unknown)
{
  BatteryGauge g = woke(150U, 3700U, CHARGER_NONE);   /* garbage in RTC user RAM */
  CHECK_EQ_INT(batt_ocv_to_percent(3700U), batt_percent(&g));
}

TEST(batt_cold_boot_low_and_empty)
{
  BatteryGauge g = woke(BATT_SAVED_UNKNOWN, mv_for(10U), CHARGER_NONE);
  CHECK_EQ_INT(BATT_LOW, batt_state(&g));
  g = woke(BATT_SAVED_UNKNOWN, 3250U, CHARGER_NONE);
  CHECK_EQ_INT(BATT_EMPTY, batt_state(&g));
  CHECK_EQ_INT(0, batt_percent(&g));
}

TEST(batt_cold_boot_while_charging_is_capped)
{
  BatteryGauge g = woke(BATT_SAVED_UNKNOWN, 4200U, CHARGER_CHARGING);
  CHECK_EQ_INT(BATT_CHARGING, batt_state(&g));
  CHECK(batt_percent(&g) <= 99U);
  CHECK(batt_percent(&g) >= 90U);
  CHECK(batt_usb(&g));
}

TEST(batt_cold_boot_bad_adc_reading_is_ignored)
{
  BatteryGauge g = woke(BATT_SAVED_UNKNOWN, 0U, CHARGER_NONE);
  CHECK(batt_state(&g) != BATT_EMPTY);                 /* a broken ADC must not brick it */
  CHECK_EQ_INT(BATT_SAVED_UNKNOWN, batt_saved(&g));
  batt_update_rested(&g, 3900U, CHARGER_NONE);
  CHECK_EQ_INT(batt_ocv_to_percent(3900U), batt_percent(&g));
}

TEST(batt_saved_value_round_trips)
{
  for (uint8_t p = 1U; p <= 100U; p++)
  {
    BatteryGauge g;
    batt_init(&g, p);
    CHECK_EQ_INT(p, batt_percent(&g));
    CHECK_EQ_INT(p, batt_saved(&g));
  }
}

TEST(batt_rested_at_wake_never_rises_by_a_little)
{
  /* Saved 57 %; the rested voltage now reads a few % higher (relaxation,
   * temperature, noise). The shown value must not go up. */
  for (uint8_t up = 0U; up < 7U; up++)
  {
    BatteryGauge g = woke(57U, mv_for((uint8_t)(57U + up)), CHARGER_NONE);
    CHECK_EQ_INT(57, batt_percent(&g));
  }
}

TEST(batt_rested_at_wake_jumps_up_after_charging_while_off)
{
  /* USB can't wake the MCU, so the cell may have charged in Shutdown. */
  BatteryGauge g = woke(30U, mv_for(80U), CHARGER_NONE);
  CHECK_EQ_INT(80, batt_percent(&g));
  CHECK_EQ_INT(BATT_NORMAL, batt_state(&g));
  g = woke(10U, mv_for(95U), CHARGER_CHARGING);        /* still on USB */
  CHECK(batt_percent(&g) >= 90U);
  CHECK_EQ_INT(BATT_CHARGING, batt_state(&g));
}

TEST(batt_rested_at_wake_follows_a_drop)
{
  BatteryGauge g = woke(60U, mv_for(50U), CHARGER_NONE);
  CHECK(batt_percent(&g) <= 52U);
  CHECK(batt_percent(&g) >= 50U);
}

TEST(batt_many_wakes_converge_without_drifting)
{
  /* 200 wake-ups at the same true charge with ADC noise: the shown value
   * settles within the hysteresis above the truth and never below it. */
  uint32_t seed = 7U;
  uint16_t ocv = mv_for(45U);
  uint8_t saved = 45U, prev = 45U;
  for (int i = 0; i < 200; i++)
  {
    BatteryGauge g = woke(saved, (uint16_t)(ocv + noise(&seed, 2)), CHARGER_NONE);
    CHECK(batt_percent(&g) <= prev);
    CHECK(batt_percent(&g) >= 44U);
    prev = batt_percent(&g);
    saved = batt_saved(&g);
  }
}

/* ------------------------------------------------------------ awake, discharging */

TEST(batt_load_sag_is_compensated)
{
  BatteryGauge g = woke(BATT_SAVED_UNKNOWN, 3900U, CHARGER_NONE);
  uint8_t p0 = batt_percent(&g);
  for (uint32_t t = 0U; t < 30000U; t += 1000U)
  {
    batt_update_loaded(&g, (uint16_t)(3900U - sag(40U)), 40U, CHARGER_NONE, t);
  }
  CHECK_EQ_INT(p0, batt_percent(&g));
}

TEST(batt_uncompensated_sag_is_bounded_by_the_rested_reading)
{
  /* The load estimate is wrong (says 5 mA, really 100 mA): the awake
   * readings may not drag the % far below the trusted rested reading. */
  BatteryGauge g = woke(BATT_SAVED_UNKNOWN, 3850U, CHARGER_NONE);
  uint8_t p0 = batt_percent(&g);
  for (uint32_t t = 0U; t < 30000U; t += 1000U)
  {
    batt_update_loaded(&g, (uint16_t)(3850U - sag(100U)), 5U, CHARGER_NONE, t);
  }
  CHECK(batt_percent(&g) + 3U >= p0);
  CHECK(batt_percent(&g) <= p0);
  CHECK(batt_state(&g) != BATT_EMPTY);
}

TEST(batt_discharge_with_noise_only_goes_down_and_tracks)
{
  /* 3 hours awake on the loaded path: the cell drains from 80 % to 25 %,
   * the load jumps around (OLED, buzzer), the ADC is noisy. */
  uint32_t seed = 12345U;
  BatteryGauge g;
  batt_init(&g, BATT_SAVED_UNKNOWN);
  uint16_t hi = mv_for(80U), lo = mv_for(25U);
  uint32_t steps = 3U * 3600U;
  uint8_t prev = 101U;
  for (uint32_t s = 0U; s < steps; s++)
  {
    uint16_t ocv = (uint16_t)(hi - ((uint32_t)(hi - lo) * s) / steps);
    uint16_t load = (uint16_t)(5U + rng_below(&seed, 60U));
    uint16_t mv = (uint16_t)(ocv - sag(load) + noise(&seed, 10));
    if (s == 0U) { batt_update_rested(&g, ocv, CHARGER_NONE); }
    batt_update_loaded(&g, mv, load, CHARGER_NONE, s * 1000U);
    CHECK(batt_percent(&g) <= prev);
    prev = batt_percent(&g);
  }
  CHECK(prev >= 24U);
  CHECK(prev <= 28U);
}

TEST(batt_single_glitch_is_ignored)
{
  BatteryGauge g = woke(BATT_SAVED_UNKNOWN, 3900U, CHARGER_NONE);
  uint8_t p0 = batt_percent(&g);
  batt_update_loaded(&g, 3900U, 10U, CHARGER_NONE, 0U);
  batt_update_loaded(&g, 3100U, 10U, CHARGER_NONE, 1000U);   /* one bad sample */
  batt_update_loaded(&g, 0U, 10U, CHARGER_NONE, 2000U);      /* ADC failure */
  batt_update_loaded(&g, 3900U, 10U, CHARGER_NONE, 3000U);
  CHECK_EQ_INT(p0, batt_percent(&g));
  CHECK_EQ_INT(BATT_NORMAL, batt_state(&g));
}

/* ------------------------------------------------------------ thresholds */

TEST(batt_low_threshold_is_20_percent)
{
  BatteryGauge g;
  batt_init(&g, CFG_BATT_LOW_PCT);
  CHECK_EQ_INT(BATT_NORMAL, batt_state(&g));
  batt_init(&g, CFG_BATT_LOW_PCT - 1U);
  CHECK_EQ_INT(BATT_LOW, batt_state(&g));
  g = woke(25U, mv_for(15U), CHARGER_NONE);
  CHECK_EQ_INT(BATT_LOW, batt_state(&g));
}

TEST(batt_low_is_reached_while_awake)
{
  BatteryGauge g = woke(BATT_SAVED_UNKNOWN, mv_for(21U), CHARGER_NONE);
  CHECK_EQ_INT(BATT_NORMAL, batt_state(&g));
  uint16_t mv = mv_for(21U);
  for (uint32_t t = 0U; (t < 3600000U) && (batt_state(&g) == BATT_NORMAL); t += 1000U)
  {
    if ((t % 20000U) == 0U) { mv--; }
    batt_update_loaded(&g, mv, 10U, CHARGER_NONE, t);
  }
  CHECK_EQ_INT(BATT_LOW, batt_state(&g));
  CHECK(batt_percent(&g) < CFG_BATT_LOW_PCT);
  CHECK(batt_percent(&g) >= 14U);
}

TEST(batt_empty_at_rest)
{
  BatteryGauge g = woke(5U, CFG_BATT_EMPTY_MV, CHARGER_NONE);
  CHECK_EQ_INT(BATT_EMPTY, batt_state(&g));
  CHECK_EQ_INT(0, batt_percent(&g));
  CHECK_EQ_INT(0, batt_saved(&g));
  g = woke(5U, (uint16_t)(CFG_BATT_EMPTY_MV + 20U), CHARGER_NONE);
  CHECK(batt_state(&g) != BATT_EMPTY);
  CHECK(batt_percent(&g) >= 1U);                       /* not empty never shows 0 % */
}

TEST(batt_empty_while_awake_needs_a_streak)
{
  BatteryGauge g = woke(BATT_SAVED_UNKNOWN, 3420U, CHARGER_NONE);
  REQUIRE(batt_state(&g) == BATT_LOW);
  uint32_t t = 0U;
  uint16_t mv = 3420U;
  /* sliding down to the cut-off; the filter needs a few seconds */
  while ((batt_state(&g) != BATT_EMPTY) && (t < 600000U))
  {
    if (mv > 3280U) { mv -= 2U; }
    batt_update_loaded(&g, mv, 0U, CHARGER_NONE, t);
    if (batt_state(&g) != BATT_EMPTY) { CHECK(batt_percent(&g) >= 1U); }
    t += 1000U;
  }
  CHECK_EQ_INT(BATT_EMPTY, batt_state(&g));
  CHECK_EQ_INT(0, batt_percent(&g));
}

TEST(batt_empty_survives_the_rebound)
{
  /* After shutting down at 0 % the cell recovers a little. Still empty. */
  BatteryGauge g = woke(0U, 3360U, CHARGER_NONE);
  CHECK_EQ_INT(BATT_EMPTY, batt_state(&g));
  CHECK_EQ_INT(0, batt_percent(&g));
}

TEST(batt_empty_then_usb_charges)
{
  BatteryGauge g = woke(0U, 3330U, CHARGER_NONE);
  REQUIRE(batt_state(&g) == BATT_EMPTY);
  batt_update_rested(&g, (uint16_t)(3330U + sag(CFG_BATT_CHARGE_MA)), CHARGER_CHARGING);  /* poll wake */
  CHECK_EQ_INT(BATT_CHARGING, batt_state(&g));
  CHECK(batt_usb(&g));
}

/* ------------------------------------------------------------ charging */

TEST(batt_plug_in_does_not_jump)
{
  /* Plugging in lifts the terminal voltage by I*R at once; the % must not. */
  BatteryGauge g = woke(BATT_SAVED_UNKNOWN, mv_for(40U), CHARGER_NONE);
  uint8_t p0 = batt_percent(&g);
  uint32_t t = 0U;
  batt_update_loaded(&g, mv_for(40U), 0U, CHARGER_NONE, t);
  for (t = 1000U; t <= 10000U; t += 1000U)
  {
    batt_update_loaded(&g, (uint16_t)(mv_for(40U) + sag(CFG_BATT_CHARGE_MA)), 0U, CHARGER_CHARGING, t);
  }
  CHECK_EQ_INT(BATT_CHARGING, batt_state(&g));
  CHECK(batt_percent(&g) >= p0);
  CHECK(batt_percent(&g) <= p0 + 1U);
}

TEST(batt_charging_rise_is_limited_by_the_charge_current)
{
  /* Even a wildly high reading can't add charge faster than the charger
   * can push it in (with some slack). */
  BatteryGauge g = woke(BATT_SAVED_UNKNOWN, mv_for(40U), CHARGER_NONE);
  uint8_t p0 = batt_percent(&g);
  for (uint32_t t = 0U; t <= 60000U; t += 1000U)
  {
    batt_update_loaded(&g, 4200U, 0U, CHARGER_CHARGING, t);
  }
  /* 60 s at CHARGE_MA into CAPACITY_MAH, x2 slack, +1 for rounding */
  uint32_t max_rise = (2U * 60U * CFG_BATT_CHARGE_MA * 100U) / (CFG_BATT_CAPACITY_MAH * 3600U) + 1U;
  CHECK(batt_percent(&g) <= p0 + max_rise);
}

TEST(batt_charging_with_noise_only_goes_up_and_stops_at_99)
{
  uint32_t seed = 99U;
  BatteryGauge g = woke(BATT_SAVED_UNKNOWN, mv_for(30U), CHARGER_NONE);
  uint8_t prev = batt_percent(&g);
  uint16_t lo = mv_for(30U);
  uint32_t steps = 5U * 3600U;                         /* 5 h on the charger */
  for (uint32_t s = 0U; s < steps; s++)
  {
    uint32_t ocv = lo + ((uint32_t)(CFG_BATT_FULL_MV + 50U - lo) * s) / steps;
    uint16_t mv = (uint16_t)(ocv + sag(CFG_BATT_CHARGE_MA) + noise(&seed, 15));
    if (mv > 4200U) { mv = (uint16_t)(4200U + noise(&seed, 3)); }   /* CV phase */
    batt_update_loaded(&g, mv, (uint16_t)rng_below(&seed, 30U), CHARGER_CHARGING, s * 1000U);
    CHECK(batt_percent(&g) >= prev);
    CHECK(batt_percent(&g) <= 99U);
    prev = batt_percent(&g);
  }
  CHECK_EQ_INT(99, batt_percent(&g));
  CHECK_EQ_INT(BATT_CHARGING, batt_state(&g));
  CHECK_EQ_INT(99, batt_saved(&g));
}

TEST(batt_full_only_when_the_charger_says_done)
{
  BatteryGauge g = woke(BATT_SAVED_UNKNOWN, mv_for(97U), CHARGER_CHARGING);
  CHECK(batt_percent(&g) <= 99U);
  batt_update_loaded(&g, 4200U, 10U, CHARGER_DONE, 1000U);
  CHECK_EQ_INT(100, batt_percent(&g));
  CHECK_EQ_INT(BATT_FULL, batt_state(&g));
  CHECK_EQ_INT(100, batt_saved(&g));
  CHECK(batt_usb(&g));
  /* rested wake with the charger already done */
  g = woke(50U, 4180U, CHARGER_DONE);
  CHECK_EQ_INT(100, batt_percent(&g));
  CHECK_EQ_INT(BATT_FULL, batt_state(&g));
}

TEST(batt_unplug_after_full_starts_at_100_and_goes_down)
{
  BatteryGauge g = woke(BATT_SAVED_UNKNOWN, 4200U, CHARGER_DONE);
  uint8_t prev = 100U;
  for (uint32_t t = 0U; t < 600000U; t += 1000U)
  {
    /* surface charge relaxes from 4.18 V to 4.12 V over 10 minutes */
    uint16_t mv = (uint16_t)(4180U - (60U * t) / 600000U - sag(20U));
    batt_update_loaded(&g, mv, 20U, CHARGER_NONE, t);
    CHECK(!batt_usb(&g));
    CHECK(batt_percent(&g) <= prev);
    CHECK(batt_state(&g) == BATT_NORMAL);
    prev = batt_percent(&g);
  }
  CHECK(prev >= batt_ocv_to_percent(4120U));
  CHECK(prev <= batt_ocv_to_percent(4120U) + 3U);
}

TEST(batt_plug_unplug_replug_sequence)
{
  /* shown % is continuous across the transitions, in both directions */
  BatteryGauge g = woke(BATT_SAVED_UNKNOWN, mv_for(50U), CHARGER_NONE);
  uint8_t p = batt_percent(&g);
  uint32_t t = 0U;
  uint16_t ocv = mv_for(50U);
  for (int cycle = 0; cycle < 5; cycle++)
  {
    for (int i = 0; i < 120; i++, t += 1000U)           /* 2 min charging */
    {
      batt_update_loaded(&g, (uint16_t)(ocv + sag(CFG_BATT_CHARGE_MA)), 0U, CHARGER_CHARGING, t);
      CHECK(batt_percent(&g) >= p);
      CHECK(batt_percent(&g) <= p + 2U);
      p = batt_percent(&g);
      if ((i % 30) == 0) { ocv++; }
    }
    for (int i = 0; i < 120; i++, t += 1000U)           /* 2 min on battery */
    {
      batt_update_loaded(&g, (uint16_t)(ocv - sag(15U)), 15U, CHARGER_NONE, t);
      CHECK(batt_percent(&g) <= p);
      CHECK(batt_percent(&g) + 3U >= p);
      p = batt_percent(&g);
    }
  }
  CHECK(batt_state(&g) == BATT_NORMAL);
}

TEST(batt_charging_survives_sleep)
{
  /* Charging continues in Shutdown; the next wake picks up the higher
   * rested (charging) voltage and never goes below the saved value. */
  BatteryGauge g = woke(BATT_SAVED_UNKNOWN, (uint16_t)(mv_for(40U) + sag(CFG_BATT_CHARGE_MA)), CHARGER_CHARGING);
  uint8_t s1 = batt_saved(&g);
  g = woke(s1, (uint16_t)(mv_for(38U) + sag(CFG_BATT_CHARGE_MA)), CHARGER_CHARGING);   /* noisy, lower */
  CHECK_EQ_INT(s1, batt_percent(&g));
  g = woke(s1, (uint16_t)(mv_for(70U) + sag(CFG_BATT_CHARGE_MA)), CHARGER_CHARGING);
  CHECK(batt_percent(&g) >= 69U);
  CHECK(batt_percent(&g) <= 71U);
}
