#include <stdint.h>

#define UART_DATA     (*(volatile uint8_t *)0xF000)
#define UART_STATUS   (*(volatile uint8_t *)0xF001)

#define UART_TX_FULL  0x40
#define UART_RX_READY 0x01

static void uart_putc(char c) {
    while (UART_STATUS & UART_TX_FULL) {
        /* wait for space in TX FIFO */
    }
    UART_DATA = (uint8_t)c;
}

static void uart_puts(const char *s) {
    while (*s) {
        if (*s == '\n') {
            uart_putc('\r');
        }
        uart_putc(*s++);
    }
}

int main(void) {
    for (;;) {
        uart_puts("Hello, world!\n");
    }
    return 0;
}
