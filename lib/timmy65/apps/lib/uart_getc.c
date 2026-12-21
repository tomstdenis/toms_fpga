#include "timmy65.h"

uint8_t uart_getc_blocking(void) {
    uint8_t ch;
    while (!(UART_STATUS & UART_STATUS_RX_READY)) {
        /* wait for latched RX byte */
    }
    ch = UART_DATA;
    return ch;
}
