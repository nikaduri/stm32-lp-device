/**
 * @file    test_buttons.c
 * @brief   Buttons: debounce, NEXT/BACK/OK, SECRET, the wake press.
 */
#include "test.h"
#include "buttons.h"
#include "config.h"

#define FRAME 33U

/* Feeds constant levels from t0 (inclusive) to t1 (exclusive) every FRAME ms.
 * Returns the number of events seen; the events go into ev[] (up to 8). */
static int feed(Buttons *b, bool b1, bool b2, uint32_t t0, uint32_t t1, ButtonEvent *ev, uint32_t *ev_t)
{
  int n = 0;
  for (uint32_t t = t0; t < t1; t += FRAME)
  {
    ButtonEvent e = buttons_update(b, b1, b2, t);
    if (e != BTN_NONE)
    {
      if (n < 8) { ev[n] = e; if (ev_t) { ev_t[n] = t; } }
      n++;
    }
  }
  return n;
}

TEST(buttons_idle_gives_nothing)
{
  Buttons b; ButtonEvent ev[8];
  buttons_init(&b, false, 0);
  CHECK_EQ_INT(0, feed(&b, false, false, 0, 5000, ev, 0));
  CHECK(!buttons_any_down(&b));
}

TEST(buttons_btn1_short_is_next_on_release)
{
  Buttons b; ButtonEvent ev[8];
  buttons_init(&b, false, 0);
  CHECK_EQ_INT(0, feed(&b, true, false, 0, 300, ev, 0));
  CHECK(buttons_any_down(&b));
  REQUIRE(feed(&b, false, false, 300, 500, ev, 0) == 1);
  CHECK_EQ_INT(BTN_NEXT, ev[0]);
  CHECK(!buttons_any_down(&b));
}

TEST(buttons_btn2_short_is_ok)
{
  Buttons b; ButtonEvent ev[8];
  buttons_init(&b, false, 0);
  CHECK_EQ_INT(0, feed(&b, false, true, 0, 700, ev, 0));
  REQUIRE(feed(&b, false, false, 700, 900, ev, 0) == 1);
  CHECK_EQ_INT(BTN_OK, ev[0]);
}

TEST(buttons_btn2_long_is_home_once_at_800ms_not_on_release)
{
  Buttons b; ButtonEvent ev[8]; uint32_t t[8];
  buttons_init(&b, false, 1000);
  REQUIRE(feed(&b, false, true, 1000, 4000, ev, t) == 1);
  CHECK_EQ_INT(BTN_HOME, ev[0]);
  CHECK(t[0] >= 1000 + CFG_LONG_PRESS_MS && t[0] < 1000 + CFG_LONG_PRESS_MS + FRAME);
  CHECK_EQ_INT(0, feed(&b, false, false, 4000, 4300, ev, 0));   /* no OK after it */
  CHECK_EQ_INT(0, feed(&b, false, true, 4300, 4600, ev, 0));    /* next press is fresh */
  REQUIRE(feed(&b, false, false, 4600, 4800, ev, 0) == 1);
  CHECK_EQ_INT(BTN_OK, ev[0]);
}

TEST(buttons_btn2_long_does_not_get_in_the_way_of_the_secret)
{
  Buttons b; ButtonEvent ev[8];
  buttons_init(&b, false, 0);
  /* both pressed together: only the secret, no HOME, BACK or OK */
  REQUIRE(feed(&b, true, true, 0, CFG_SECRET_HOLD_MS + 500U, ev, 0) == 1);
  CHECK_EQ_INT(BTN_SECRET, ev[0]);
  CHECK_EQ_INT(0, feed(&b, false, false, CFG_SECRET_HOLD_MS + 500U, CFG_SECRET_HOLD_MS + 800U, ev, 0));
  /* BTN1 a little after BTN2 (under 0.8 s): still only the secret */
  buttons_init(&b, false, 0);
  CHECK_EQ_INT(0, feed(&b, false, true, 0, 400, ev, 0));
  REQUIRE(feed(&b, true, true, 400, 400 + CFG_SECRET_HOLD_MS + 300U, ev, 0) == 1);
  CHECK_EQ_INT(BTN_SECRET, ev[0]);
}

TEST(buttons_btn1_long_fires_once_at_800ms_not_on_release)
{
  Buttons b; ButtonEvent ev[8]; uint32_t t[8];
  buttons_init(&b, false, 1000);
  REQUIRE(feed(&b, true, false, 1000, 4000, ev, t) == 1);
  CHECK_EQ_INT(BTN_BACK, ev[0]);
  CHECK(t[0] >= 1000 + CFG_LONG_PRESS_MS);
  CHECK(t[0] <  1000 + CFG_LONG_PRESS_MS + FRAME);
  CHECK_EQ_INT(0, feed(&b, false, false, 4000, 4500, ev, 0));   /* no NEXT after it */
}

TEST(buttons_press_just_under_long_is_next)
{
  Buttons b; ButtonEvent ev[8];
  buttons_init(&b, false, 0);
  CHECK_EQ_INT(0, feed(&b, true, false, 0, 760, ev, 0));
  REQUIRE(feed(&b, false, false, 760, 1000, ev, 0) == 1);
  CHECK_EQ_INT(BTN_NEXT, ev[0]);
}

TEST(buttons_bounce_shorter_than_debounce_is_ignored)
{
  Buttons b;
  buttons_init(&b, false, 0);
  /* 1 ms glitches, sampled fast: never 30 ms in a row */
  for (uint32_t t = 0; t < 500; t += 10)
  {
    CHECK_EQ_INT(BTN_NONE, buttons_update(&b, (t % 40) == 0, (t % 40) == 20, t));
  }
  CHECK(!buttons_any_down(&b));
}

TEST(buttons_contact_bounce_on_press_gives_one_next)
{
  Buttons b; ButtonEvent ev[8]; int n = 0;
  buttons_init(&b, false, 0);
  bool pattern[] = { true, false, true, false, true, true, true, true, true, true };
  for (unsigned i = 0; i < sizeof(pattern); i++)
  {
    ButtonEvent e = buttons_update(&b, pattern[i], false, i * 5U);
    if (e != BTN_NONE) { ev[n++] = e; }
  }
  n += feed(&b, true, false, 50, 200, ev + n, 0);
  n += feed(&b, false, false, 200, 400, ev + n, 0);
  REQUIRE(n == 1);
  CHECK_EQ_INT(BTN_NEXT, ev[0]);
}

TEST(buttons_wake_press_is_swallowed_until_release)
{
  Buttons b; ButtonEvent ev[8];
  buttons_init(&b, true, 0);
  CHECK(buttons_any_down(&b));
  CHECK_EQ_INT(0, feed(&b, true, false, 0, 3000, ev, 0));    /* no BACK either */
  CHECK_EQ_INT(0, feed(&b, false, false, 3000, 3500, ev, 0)); /* no NEXT */
  /* the next press works normally */
  CHECK_EQ_INT(0, feed(&b, true, false, 3500, 3700, ev, 0));
  REQUIRE(feed(&b, false, false, 3700, 3900, ev, 0) == 1);
  CHECK_EQ_INT(BTN_NEXT, ev[0]);
}

TEST(buttons_wake_press_already_released_at_init)
{
  Buttons b; ButtonEvent ev[8];
  buttons_init(&b, true, 0);
  CHECK_EQ_INT(0, feed(&b, false, false, 0, 300, ev, 0));
  CHECK_EQ_INT(0, feed(&b, true, false, 300, 500, ev, 0));
  REQUIRE(feed(&b, false, false, 500, 700, ev, 0) == 1);
  CHECK_EQ_INT(BTN_NEXT, ev[0]);
}

TEST(buttons_ok_works_while_wake_press_is_held)
{
  Buttons b; ButtonEvent ev[8];
  buttons_init(&b, true, 0);
  CHECK_EQ_INT(0, feed(&b, true, true, 0, 300, ev, 0));
  REQUIRE(feed(&b, true, false, 300, 500, ev, 0) == 1);
  CHECK_EQ_INT(BTN_OK, ev[0]);
}

TEST(buttons_both_held_10s_is_secret_and_nothing_else)
{
  Buttons b; ButtonEvent ev[8]; uint32_t t[8];
  buttons_init(&b, false, 0);
  REQUIRE(feed(&b, true, true, 0, 15000, ev, t) == 1);
  CHECK_EQ_INT(BTN_SECRET, ev[0]);
  CHECK(t[0] >= CFG_SECRET_HOLD_MS);
  CHECK(t[0] <  CFG_SECRET_HOLD_MS + FRAME);
  /* release one, then the other: no NEXT, no OK */
  CHECK_EQ_INT(0, feed(&b, true, false, 15000, 16000, ev, 0));
  CHECK_EQ_INT(0, feed(&b, false, false, 16000, 16500, ev, 0));
  /* and the buttons work again afterwards */
  CHECK_EQ_INT(0, feed(&b, false, true, 16500, 16700, ev, 0));
  REQUIRE(feed(&b, false, false, 16700, 16900, ev, 0) == 1);
  CHECK_EQ_INT(BTN_OK, ev[0]);
}

TEST(buttons_both_released_before_10s_gives_nothing)
{
  Buttons b; ButtonEvent ev[8];
  buttons_init(&b, false, 0);
  CHECK_EQ_INT(0, feed(&b, true, true, 0, 5000, ev, 0));
  CHECK_EQ_INT(0, feed(&b, false, false, 5000, 6000, ev, 0));
}

TEST(buttons_secret_timer_restarts_if_one_is_let_go)
{
  Buttons b; ButtonEvent ev[8]; uint32_t t[8];
  buttons_init(&b, false, 0);
  CHECK_EQ_INT(0, feed(&b, true, true, 0, 6000, ev, 0));
  CHECK_EQ_INT(0, feed(&b, true, false, 6000, 6300, ev, 0));
  REQUIRE(feed(&b, true, true, 6300, 20000, ev, t) == 1);
  CHECK_EQ_INT(BTN_SECRET, ev[0]);
  CHECK(t[0] >= 6300 + CFG_SECRET_HOLD_MS);
}

TEST(buttons_btn2_during_btn1_short_cancels_both)
{
  Buttons b; ButtonEvent ev[8];
  buttons_init(&b, false, 0);
  CHECK_EQ_INT(0, feed(&b, true, false, 0, 200, ev, 0));
  CHECK_EQ_INT(0, feed(&b, true, true, 200, 500, ev, 0));    /* no BACK at 0.8 s */
  CHECK_EQ_INT(0, feed(&b, true, true, 500, 1500, ev, 0));
  CHECK_EQ_INT(0, feed(&b, false, false, 1500, 2000, ev, 0));
}

TEST(buttons_two_releases_in_one_frame_both_arrive)
{
  Buttons b; ButtonEvent ev[8]; int n;
  buttons_init(&b, false, 0);
  /* BTN1 tapped, BTN2 tapped while BTN1 is already up but both released
   * within the same sample: the second event is delivered next call. */
  CHECK_EQ_INT(BTN_NONE, buttons_update(&b, true, false, 0));
  CHECK_EQ_INT(BTN_NONE, buttons_update(&b, true, false, 40));
  CHECK_EQ_INT(BTN_NONE, buttons_update(&b, false, false, 80));
  CHECK_EQ_INT(BTN_NONE, buttons_update(&b, false, true, 85));
  n = 0;
  {
    ButtonEvent e = buttons_update(&b, false, true, 115);   /* NEXT confirmed, OK pressed */
    if (e != BTN_NONE) { ev[n++] = e; }
  }
  n += feed(&b, false, false, 200, 400, ev + n, 0);
  REQUIRE(n == 2);
  CHECK_EQ_INT(BTN_NEXT, ev[0]);
  CHECK_EQ_INT(BTN_OK, ev[1]);
}

TEST(buttons_survive_millis_wrap)
{
  Buttons b; ButtonEvent ev[8];
  uint32_t t0 = 0xFFFFFF00U;
  int n = 0;
  buttons_init(&b, false, t0);   /* feed() can't cross the wrap: by hand */
  for (uint32_t i = 0; i < 40; i++)
  {
    ButtonEvent e = buttons_update(&b, true, false, t0 + i * FRAME);
    if (e != BTN_NONE) { ev[n++] = e; }
  }
  REQUIRE(n == 1);
  CHECK_EQ_INT(BTN_BACK, ev[0]);
}

/* ------------------------------------------------------------ held time */
TEST(buttons_held_ms_measures_the_longest_current_press)
{
  Buttons b; ButtonEvent ev[8];
  buttons_init(&b, false, 0);
  CHECK_EQ_INT(0, buttons_held_ms(&b, 0));
  (void)feed(&b, true, false, 0, 990, ev, 0);              /* BTN1 down from t = 0 */
  CHECK(buttons_held_ms(&b, 1000) >= 990U);
  CHECK(buttons_held_ms(&b, 1000) <= 1000U);
  (void)feed(&b, true, true, 990, 2000, ev, 0);            /* BTN2 joins later */
  CHECK(buttons_held_ms(&b, 2000) >= 1990U);               /* the older press counts */
  (void)feed(&b, false, true, 2000, 3000, ev, 0);          /* BTN1 up */
  CHECK(buttons_held_ms(&b, 3000) <= 2010U);
  CHECK(buttons_held_ms(&b, 3000) >= 1990U);
  (void)feed(&b, false, false, 3000, 3200, ev, 0);
  CHECK_EQ_INT(0, buttons_held_ms(&b, 3200));
}

TEST(buttons_held_ms_counts_the_wake_press_too)
{
  /* A BTN1 that woke us and never lets go (stuck in a bag) must count, or
   * the device would never sleep. */
  Buttons b; ButtonEvent ev[8];
  buttons_init(&b, true, 100);
  (void)feed(&b, true, false, 100, 60100, ev, 0);
  CHECK(buttons_held_ms(&b, 60100) >= 60000U);
}
