/**
 * @file    hw_tone.c
 * @brief   TonePort on the buzzer driver. Music workstream (may replace the
 *          blocking-free calls below with a better TIM2 setup).
 */
#include "hw.h"
#include "buzzer.h"

static void tone(void *ctx, uint16_t hz) { (void)ctx; if (hz == 0U) { buzzer_off(); } else { buzzer_on(hz); } }
static void silence(void *ctx)           { (void)ctx; buzzer_off(); }

static const TonePort s_port = { 0, tone, silence };

const TonePort *hw_tone_port(void) { return &s_port; }
