/**
 * @file    test_power_policy.c
 * @brief   PowerPolicy: idle timeouts, busy, USB, empty battery.
 */
#include "test.h"
#include "power_policy.h"
#include "config.h"

/* Runs pp_update every 33 ms from t0 to t1; returns the first non-STAY
 * action (and when), or PP_STAY. Counts all non-STAY actions in *count. */
static PowerAction run(PowerPolicy *p, uint32_t t0, uint32_t t1, BattState s, bool busy,
                       uint32_t *when, int *count)
{
  PowerAction first = PP_STAY;
  int n = 0;
  for (uint32_t t = t0; t < t1; t += 33U)
  {
    PowerAction a = pp_update(p, t, s, busy);
    if (a != PP_STAY) { if (n == 0) { first = a; if (when) { *when = t; } } n++; }
  }
  if (count) { *count = n; }
  return first;
}

TEST(pp_timeouts)
{
  CHECK_EQ_INT(CFG_IDLE_SLEEP_MS, pp_timeout_ms(BATT_NORMAL));
  CHECK_EQ_INT(CFG_IDLE_SLEEP_LOW_MS, pp_timeout_ms(BATT_LOW));
  CHECK_EQ_INT(30000, CFG_IDLE_SLEEP_MS);
  CHECK_EQ_INT(10000, CFG_IDLE_SLEEP_LOW_MS);
}

TEST(pp_goodnight_after_30s_idle_once)
{
  PowerPolicy p; uint32_t when = 0; int n;
  pp_init(&p, 0);
  CHECK_EQ_INT(PP_GOODNIGHT, run(&p, 0, 60000, BATT_NORMAL, false, &when, &n));
  CHECK_EQ_INT(1, n);
  CHECK(when >= 30000 && when < 30033);
}

TEST(pp_goodnight_after_10s_when_low)
{
  PowerPolicy p; uint32_t when = 0;
  pp_init(&p, 0);
  CHECK_EQ_INT(PP_GOODNIGHT, run(&p, 0, 20000, BATT_LOW, false, &when, 0));
  CHECK(when >= 10000 && when < 10033);
}

TEST(pp_activity_restarts_the_timer_and_rearms)
{
  PowerPolicy p; uint32_t when = 0; int n;
  pp_init(&p, 0);
  CHECK_EQ_INT(PP_STAY, run(&p, 0, 20000, BATT_NORMAL, false, 0, 0));
  pp_activity(&p, 20000);
  CHECK_EQ_INT(PP_STAY, run(&p, 20000, 49000, BATT_NORMAL, false, 0, 0));
  CHECK_EQ_INT(PP_GOODNIGHT, run(&p, 49000, 52000, BATT_NORMAL, false, &when, &n));
  CHECK(when >= 50000);
  /* a press during the yawn cancels it, and the next idle stretch fires again */
  pp_activity(&p, 52000);
  CHECK_EQ_INT(PP_GOODNIGHT, run(&p, 52000, 90000, BATT_NORMAL, false, &when, &n));
  CHECK_EQ_INT(1, n);
  CHECK(when >= 82000);
}

TEST(pp_never_sleeps_while_busy_and_gives_a_full_timeout_after)
{
  PowerPolicy p; uint32_t when = 0;
  pp_init(&p, 0);
  CHECK_EQ_INT(PP_STAY, run(&p, 0, 120000, BATT_NORMAL, true, 0, 0));
  CHECK_EQ_INT(PP_GOODNIGHT, run(&p, 120000, 200000, BATT_NORMAL, false, &when, 0));
  CHECK(when >= 150000 - 33 && when < 150033);
}

TEST(pp_on_usb_never_sleeps_and_asks_for_charge_screen_once)
{
  PowerPolicy p; uint32_t when = 0; int n;
  pp_init(&p, 0);
  CHECK_EQ_INT(PP_CHARGE_SCREEN, run(&p, 0, 600000, BATT_CHARGING, false, &when, &n));
  CHECK_EQ_INT(1, n);
  CHECK(when >= CFG_CHARGE_SCREEN_MS && when < CFG_CHARGE_SCREEN_MS + 33);
  pp_activity(&p, 600000);
  CHECK_EQ_INT(PP_CHARGE_SCREEN, run(&p, 600000, 700000, BATT_FULL, false, 0, &n));
  CHECK_EQ_INT(1, n);
}

TEST(pp_on_usb_busy_holds_the_charge_screen)
{
  PowerPolicy p;
  pp_init(&p, 0);
  CHECK_EQ_INT(PP_STAY, run(&p, 0, 100000, BATT_CHARGING, true, 0, 0));
}

TEST(pp_unplugged_after_charge_screen_goes_to_sleep)
{
  PowerPolicy p; uint32_t when = 0;
  pp_init(&p, 0);
  CHECK_EQ_INT(PP_CHARGE_SCREEN, run(&p, 0, 40000, BATT_CHARGING, false, 0, 0));
  /* Bug seen on the board: the goodnight came in the unplug frame, while the
   * UI still showed the charging screen, so the UI dropped it and the frog
   * never slept. Now the unplug starts a fresh idle stretch. */
  CHECK_EQ_INT(PP_STAY, run(&p, 40000, 69990, BATT_NORMAL, false, 0, 0));
  CHECK_EQ_INT(PP_GOODNIGHT, run(&p, 69990, 75000, BATT_NORMAL, false, &when, 0));
  CHECK(when >= 70000 && when < 70100);
}

TEST(pp_plugging_in_restarts_the_idle_time)
{
  PowerPolicy p; uint32_t when = 0;
  pp_init(&p, 0);
  CHECK_EQ_INT(PP_STAY, run(&p, 0, 20000, BATT_NORMAL, false, 0, 0));
  CHECK_EQ_INT(PP_STAY, run(&p, 20000, 49990, BATT_CHARGING, false, 0, 0));
  CHECK_EQ_INT(PP_CHARGE_SCREEN, run(&p, 49990, 60000, BATT_CHARGING, false, &when, 0));
  CHECK(when >= 50000 && when < 50100);
  /* charging -> full is still USB: nothing restarts */
  CHECK_EQ_INT(PP_STAY, run(&p, 60000, 90000, BATT_FULL, false, 0, 0));
}

TEST(pp_refused_action_comes_again)
{
  PowerPolicy p; int n = 0;
  pp_init(&p, 0);
  CHECK_EQ_INT(PP_GOODNIGHT, pp_update(&p, 30000, BATT_NORMAL, false));
  pp_refused(&p, PP_GOODNIGHT);
  CHECK_EQ_INT(PP_GOODNIGHT, pp_update(&p, 30033, BATT_NORMAL, false));
  (void)run(&p, 30066, 60000, BATT_NORMAL, false, 0, &n);
  CHECK_EQ_INT(0, n);                          /* taken: once only */
}

TEST(pp_empty_shuts_down_at_once_even_busy)
{
  PowerPolicy p; uint32_t when = 1; int n;
  pp_init(&p, 0);
  CHECK_EQ_INT(PP_EMPTY_SHUTDOWN, run(&p, 0, 5000, BATT_EMPTY, true, &when, &n));
  CHECK_EQ_INT(0, when);
  CHECK_EQ_INT(1, n);
  pp_activity(&p, 5000);
  CHECK_EQ_INT(PP_EMPTY_SHUTDOWN, run(&p, 5000, 6000, BATT_EMPTY, false, 0, &n));
}

TEST(pp_survives_millis_wrap)
{
  PowerPolicy p;
  uint32_t t0 = 0xFFFFF000U;
  pp_init(&p, t0);
  CHECK_EQ_INT(PP_STAY, pp_update(&p, t0 + 29000U, BATT_NORMAL, false));
  CHECK_EQ_INT(PP_GOODNIGHT, pp_update(&p, t0 + 30000U, BATT_NORMAL, false));
}

TEST(pp_busy_after_goodnight_starts_a_fresh_stretch)
{
  /* Goodnight was sent, then something made the device busy without a
   * press (midnight began a show during the yawn). After the show the
   * device must still go to sleep after a full timeout. */
  PowerPolicy p; uint32_t when = 0; int n;
  pp_init(&p, 0);
  CHECK_EQ_INT(PP_GOODNIGHT, run(&p, 0, 31000, BATT_NORMAL, false, &when, &n));
  CHECK_EQ_INT(PP_STAY, run(&p, 31000, 90000, BATT_NORMAL, true, &when, &n));
  CHECK_EQ_INT(PP_GOODNIGHT, run(&p, 90000, 130000, BATT_NORMAL, false, &when, &n));
  CHECK_EQ_INT(1, n);
  CHECK(when >= 90000 + 30000 - 33 && when < 90000 + 30000 + 33);
}

TEST(pp_busy_after_charge_screen_starts_a_fresh_stretch)
{
  PowerPolicy p; uint32_t when = 0; int n;
  pp_init(&p, 0);
  CHECK_EQ_INT(PP_CHARGE_SCREEN, run(&p, 0, 31000, BATT_CHARGING, false, &when, &n));
  CHECK_EQ_INT(PP_STAY, run(&p, 31000, 40000, BATT_CHARGING, true, &when, &n));
  CHECK_EQ_INT(PP_CHARGE_SCREEN, run(&p, 40000, 80000, BATT_CHARGING, false, &when, &n));
  CHECK_EQ_INT(1, n);
}
