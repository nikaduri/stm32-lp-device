/**
 * @file    test_harness.c
 * @brief   Checks the test framework and the shared helpers themselves.
 */
#include "test.h"
#include "rng.h"
#include "config.h"

TEST(harness_runs)
{
  CHECK(1 + 1 == 2);
  CHECK_EQ_INT(4, 2 + 2);
  CHECK_EQ_STR("frog", "frog");
}

TEST(rng_is_deterministic_and_in_range)
{
  uint32_t a = 42U, b = 42U;
  for (int i = 0; i < 1000; i++)
  {
    CHECK_EQ_INT(rng_next(&a), rng_next(&b));
    CHECK(rng_below(&a, 7U) < 7U);
    (void)rng_next(&b);          /* keep b in step with a */
  }
  b = 0U;                      /* a zero seed must not get stuck at zero */
  CHECK(rng_next(&b) != 0U);
}

TEST(config_is_consistent)
{
  CHECK(CFG_BATT_EMPTY_MV < CFG_BATT_FULL_MV);
  CHECK(CFG_IDLE_SLEEP_LOW_MS < CFG_IDLE_SLEEP_MS);
  CHECK(CFG_LONG_PRESS_MS < CFG_SECRET_HOLD_MS);
  CHECK_EQ_INT(CFG_MIN_AGE, CFG_MIN_VALID_YEAR - CFG_BIRTH_YEAR);
}
