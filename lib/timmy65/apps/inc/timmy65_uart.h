#ifndef TIMMY65_UART_H
#define TIMMY65_UART_H

uint8_t uart_getc_blocking(void);
void uart_putc_blocking(char c);

#endif