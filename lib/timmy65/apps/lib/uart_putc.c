#include "timmy65.h"
void uart_putc_blocking(char c) {
    while (UART_STATUS & UART_STATUS_TX_FULL) {
        /* wait for TX FIFO space */
    }
    UART_DATA = (uint8_t)c;
}
