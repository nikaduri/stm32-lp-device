/**
 * @file    log.h
 * @brief   Debug log on the UART_LOG header CON5 (pin 1 = PA10, pin 2 = GND).
 *
 * PA10 is only USART1_RX in the AF table, so USART1 runs with the TX/RX pin
 * swap (CR2.SWAP) to transmit on PA10. 115200 8N1, TX only, 3.0 V logic.
 * Connect the RX pin of a USB-UART adapter to CON5 pin 1.
 */
#ifndef LOG_H
#define LOG_H

#define LOG_BAUD 115200UL

void log_init(void);
void log_write(const char *s);
void log_printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void log_flush(void);

#endif /* LOG_H */
