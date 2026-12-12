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
 *   both held   -> BTN_SECRET    (fires once after CFG_SECRET_HOLD_MS; nothing
 *                                 else fires for a press that is part of it)
 * The BTN1 press that woke the device is swallowed until it is released.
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
} ButtonEvent;

typedef struct
{
  uint32_t priv[8];   /* debounce and timing state, owned by buttons.c */
} Buttons;

/* btn1_held_at_wake: BTN1 is down at boot (it woke us): ignore that press. */
void        buttons_init(Buttons *b, bool btn1_held_at_wake, uint32_t now_ms);

/* Raw levels, true = pressed. Returns at most one event per call. */
ButtonEvent buttons_update(Buttons *b, bool btn1_down, bool btn2_down, uint32_t now_ms);

/* True while any button is down (keeps the idle timer from expiring). */
bool        buttons_any_down(const Buttons *b);

#endif /* APP_BUTTONS_H */
