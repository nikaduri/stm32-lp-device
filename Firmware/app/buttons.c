/**
 * @file    buttons.c
 * @brief   See buttons.h.
 */
#include "buttons.h"
#include "config.h"
#include <string.h>

/* Debounces one button. Returns +1 on a confirmed press, -1 on a confirmed
 * release, 0 otherwise. */
static int debounce(ButtonDebounce *d, bool raw, uint32_t now)
{
  if (raw == d->stable) { d->changing = false; return 0; }
  if (!d->changing)     { d->changing = true; d->change_ms = now; }
  if ((uint32_t)(now - d->change_ms) < CFG_DEBOUNCE_MS) { return 0; }
  d->changing = false;
  d->stable = raw;
  if (raw) { d->down_ms = d->change_ms; return 1; }
  return -1;
}

static void push(Buttons *b, ButtonEvent *out, ButtonEvent e)
{
  if (*out == BTN_NONE) { *out = e; }
  else                  { b->priv.pending = e; }
}

void buttons_init(Buttons *b, bool btn1_held_at_wake, uint32_t now_ms)
{
  memset(b, 0, sizeof(*b));
  b->priv.b1.stable  = btn1_held_at_wake;
  b->priv.b1.down_ms = now_ms;
  b->priv.b1_ignore  = btn1_held_at_wake;
  b->priv.pending    = BTN_NONE;
}

ButtonEvent buttons_update(Buttons *b, bool btn1_down, bool btn2_down, uint32_t now_ms)
{
  ButtonEvent out = b->priv.pending;
  int e1, e2;
  bool d1, d2;

  b->priv.pending = BTN_NONE;
  e1 = debounce(&b->priv.b1, btn1_down, now_ms);
  e2 = debounce(&b->priv.b2, btn2_down, now_ms);

  if (e1 > 0) { b->priv.b1_long_fired = false; }
  if (e2 > 0) { b->priv.b2_long_fired = false; }

  /* Levels as gestures see them: the wake press does not count. */
  d1 = b->priv.b1.stable && !b->priv.b1_ignore;
  d2 = b->priv.b2.stable;

  if (d1 && d2)
  {
    if (!b->priv.combo || (e1 > 0) || (e2 > 0))
    {
      /* both down from now: restart the secret timer from the later press */
      uint32_t t1 = b->priv.b1.down_ms, t2 = b->priv.b2.down_ms;
      b->priv.both_ms = ((int32_t)(t1 - t2) > 0) ? t1 : t2;
      b->priv.combo = true;
    }
    if (!b->priv.secret_fired && ((uint32_t)(now_ms - b->priv.both_ms) >= CFG_SECRET_HOLD_MS))
    {
      b->priv.secret_fired = true;
      push(b, &out, BTN_SECRET);
    }
  }

  /* BTN1 */
  if (e1 < 0)
  {
    if (b->priv.b1_ignore)                              { b->priv.b1_ignore = false; }
    else if (!b->priv.combo && !b->priv.b1_long_fired)  { push(b, &out, BTN_NEXT); }
  }
  else if (d1 && !d2 && !b->priv.combo && !b->priv.b1_long_fired
           && ((uint32_t)(now_ms - b->priv.b1.down_ms) >= CFG_LONG_PRESS_MS))
  {
    b->priv.b1_long_fired = true;
    push(b, &out, BTN_BACK);
  }

  /* BTN2: same shape as BTN1, long = HOME. A BTN2 that is already long when
   * BTN1 joins has sent HOME; the 10 s secret still works from there. */
  if (e2 < 0)
  {
    if (!b->priv.combo && !b->priv.b2_long_fired) { push(b, &out, BTN_OK); }
  }
  else if (d2 && !d1 && !b->priv.combo && !b->priv.b2_long_fired
           && ((uint32_t)(now_ms - b->priv.b2.down_ms) >= CFG_LONG_PRESS_MS))
  {
    b->priv.b2_long_fired = true;
    push(b, &out, BTN_HOME);
  }

  /* The combo ends when both are up. */
  if (b->priv.combo && !b->priv.b1.stable && !b->priv.b2.stable)
  {
    b->priv.combo = false;
    b->priv.secret_fired = false;
  }
  return out;
}

bool buttons_any_down(const Buttons *b)
{
  return b->priv.b1.stable || b->priv.b2.stable;
}

uint32_t buttons_held_ms(const Buttons *b, uint32_t now_ms)
{
  uint32_t h = 0U;
  if (b->priv.b1.stable) { h = (uint32_t)(now_ms - b->priv.b1.down_ms); }
  if (b->priv.b2.stable)
  {
    uint32_t h2 = (uint32_t)(now_ms - b->priv.b2.down_ms);
    if (h2 > h) { h = h2; }
  }
  return h;
}
