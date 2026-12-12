/**
 * @file    hw_rtc.c
 * @brief   RtcPort on the RV-3028 driver, and the settime mailbox.
 *          STUB: RTC and calendar workstream. Every port function must be
 *          called with VDD_SW on (I2C pull-ups).
 */
#include "hw.h"
#include "rv3028.h"

static int get_time(void *ctx, DateTime *t)               { (void)ctx; (void)t; return -1; }
static int set_time(void *ctx, const DateTime *t)         { (void)ctx; (void)t; return -1; }
static int get_flags(void *ctx, uint8_t *f)               { (void)ctx; (void)f; return -1; }
static int clear_flags(void *ctx, uint8_t f)              { (void)ctx; (void)f; return -1; }
static int set_alarm(void *ctx, const AlarmPlan *p)       { (void)ctx; (void)p; return -1; }
static int disable_alarm(void *ctx)                       { (void)ctx; return -1; }
static int start_countdown(void *ctx, uint16_t s)         { (void)ctx; (void)s; return -1; }
static int stop_countdown(void *ctx)                      { (void)ctx; return -1; }

static const RtcPort s_port = { 0, get_time, set_time, get_flags, clear_flags,
                                set_alarm, disable_alarm, start_countdown, stop_countdown };

/* TODO(rtc): put this in a .noinit section at a fixed, documented address. */
static SetTimeMailbox s_mailbox;

const RtcPort  *hw_rtc_port(void)         { return &s_port; }
SetTimeMailbox *hw_settime_mailbox(void)  { return &s_mailbox; }
