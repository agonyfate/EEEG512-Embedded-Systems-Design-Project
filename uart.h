/* Text output: USART2 TX on PA2 (115200 8N1) and, at the same time,
 * the debugger's SWO trace (Keil Debug (printf) Viewer). */
#ifndef UART_H
#define UART_H

#include <stdint.h>

void uart_init(void);
void uart_putc(char c);
void uart_print(const char *s);
void uart_print_int(int32_t v);
void uart_print_hex8(uint8_t v);

#endif
