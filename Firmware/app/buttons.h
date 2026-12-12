/**
 * @file    buttons.h
 * @brief   Buttons "class": debounce and gestures from the two raw levels.
 *
 * Owner: power, input and persistence workstream. Pure logic: the caller
 * samples the pins every frame and passes the levels and the time in.
 *
 * Gestures (UI/UX doc, Controls):
 *   BTN1 short  -> BTN_NEXT      (released before CFG_LONG_PRESS_MS)
 *   BTN1 long   -> BTN_BACK      (fires once at CFG_LONG_PRESS_MS, not on release)
 *   BTN2 short  -> BTN_OK
 *   BTN2 long   -> BTN_HOME      (fires once at CFG_LONG_PRESS_MS, not on release)
 *   both held   -> BTN_SECRET    (fires once after CFG_SECRET_HOLD_MS; nothing
 *                                 else fires for a press that is part of it)
 * The BTN1 press that woke the device is swallowed until it is released.
 *
 * Debounce: a level change counts once the raw level has stayed changed for
 * CFG_DEBOUNCE_MS (two frames at 30 fps). Gesture times run from the first
 * raw sample of the change, so a long press is 0.8 s of finger, not 0.8 s
 * plus the debounce.
 * A BTN1 long press (BACK) fires only while BTN2 is up; once both buttons
 * are down at the same time, nothing but SECRET fires until both are up.
 */
#ifndef APP_BUTTONS_H
#define APP_BUTTONS_H

#include <stdint.h>
#include <stdbool.h>

typedef enum
{
  BTN_NONE = 0,
  BTN_NEXT,
  BTN_BACK,
  BTN_OK,
  BTN_SECRET,
  BTN_HOME,         /* BTN2 long: menu -> home, home -> goodnight and Shutdown */
} ButtonEvent;

/* One debounced button. Private to buttons.c. */
typedef struct
{
  bool     stable;      /* debounced level, true = pressed */
  bool     changing;    /* raw level differs from `stable` since `change_ms` */
  uint32_t change_ms;   /* first sample of the pending change */
  uint32_t down_ms;     /* when the current press started (raw edge) */
} ButtonDebounce;

typedef struct
{
  struct
  {
    ButtonDebounce b1, b2;
    bool        b1_ignore;      /* the press that woke us, until released */
    bool        b1_long_fired;  /* BACK already sent for this press */
    bool        b2_long_fired;  /* HOME already sent for this press */
    bool        combo;          /* both were down: no NEXT/BACK/OK until both up */
    bool        secret_fired;
    uint32_t    both_ms;        /* when both became down */
    ButtonEvent pending;        /* second event of a frame, sent next call */
  } priv;
} Buttons;

/* btn1_held_at_wake: BTN1 is down at boot (it woke us): ignore that press. */
void        buttons_init(Buttons *b, bool btn1_held_at_wake, uint32_t now_ms);

/* Raw levels, true = pressed. Returns at most one event per call. */
ButtonEvent buttons_update(Buttons *b, bool btn1_down, bool btn2_down, uint32_t now_ms);

/* True while any button is down (keeps the idle timer from expiring). */
bool        buttons_any_down(const Buttons *b);
/* How long the oldest button still down has been held (0 when none),
 * the wake press included. The app stops counting a hold as activity after
 * CFG_BTN_STUCK_MS, so a button pressed in a bag cannot keep it awake. */
uint32_t    buttons_held_ms(const Buttons *b, uint32_t now_ms);

#endif /* APP_BUTTONS_H */
