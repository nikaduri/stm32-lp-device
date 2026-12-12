/**
 * @file    app_log.h
 * @brief   APP_LOG(): printf to the UART log (CON5, PA10, 115200 8N1) when
 *          CFG_UART_LOG is 1, nothing at all when it is 0 (make app LOG=0).
 *          A line costs about 90 us per character while it sends, so log
 *          events and once a second, never every frame.
 */
#ifndef APP_LOG_H
#define APP_LOG_H

#include "../config.h"

#if CFG_UART_LOG
#include "log.h"
#define APP_LOG(...) log_printf(__VA_ARGS__)
#else
#define APP_LOG(...) ((void)0)
#endif

#endif /* APP_LOG_H */
