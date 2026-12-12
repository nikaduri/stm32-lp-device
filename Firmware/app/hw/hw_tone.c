/**
 * @file    hw_tone.c
 * @brief   TonePort on the buzzer driver (TIM2_CH4 PWM on PA3, src/buzzer.c;
 *          hw_boot calls buzzer_init). The UI click is a hardware-timed
 *          burst, so it lasts 2 ms whatever the frame loop does.
 *          VDD_SW must be on (hw_rails_on).
 */
#include "hw.h"
#include "buzzer.h"

static void tone(void *ctx, uint16_t hz)             { (void)ctx; if (hz == 0U) { buzzer_off(); } else { buzzer_on(hz); } }
static void silence(void *ctx)                       { (void)ctx; buzzer_off(); }
static void click(void *ctx, uint16_t hz, uint16_t ms) { (void)ctx; buzzer_burst(hz, ms); }

static const TonePort s_port = { 0, tone, silence, click };

const TonePort *hw_tone_port(void) { return &s_port; }
