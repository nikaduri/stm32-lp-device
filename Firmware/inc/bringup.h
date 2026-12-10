/**
 * @file    app_bringup.h
 * @brief   Board bring-up test sequence for the birthday device.
 *
 * Called from main() after the clock and the board GPIOs are set up.
 */
#ifndef BRINGUP_H
#define BRINGUP_H

/* Seconds the RTC countdown waits before waking the board from Standby. */
#ifndef BRINGUP_STANDBY_WAKE_S
#define BRINGUP_STANDBY_WAKE_S 15U
#endif

/* Timeout for each "press a button" prompt. */
/* Time awake after a Standby wake before sleeping again until BTN1. */
#ifndef BRINGUP_AWAKE_MS
#define BRINGUP_AWAKE_MS 10000U
#endif

#ifndef BRINGUP_PROMPT_TIMEOUT_MS
#define BRINGUP_PROMPT_TIMEOUT_MS 20000U
#endif

void bringup_run(void) __attribute__((noreturn));

#endif /* BRINGUP_H */
