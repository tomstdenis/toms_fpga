#include "timmy65.h"

size_t c_gets(char *buf, size_t max_len, uint8_t echo_uart) {
    size_t len = 0;

    if (max_len == 0) {
        return 0;
    }

    for (;;) {
        uint8_t ch = uart_getc_blocking();

        if (ch == '\r' || ch == '\n') {
            c_putc('\n');
            if (echo_uart) {
                uart_putc_blocking('\r');
                uart_putc_blocking('\n');
            }
            break;
        }

        if (ch == '\b' || ch == 0x7Fu) {
            if (len > 0) {
                --len;
                c_putc('\b');
                if (echo_uart) {
                    uart_putc_blocking('\b');
                    uart_putc_blocking(' ');
                    uart_putc_blocking('\b');
                }
            }
            continue;
        }

        if (ch >= 0x20u && ch < 0x7Fu && (len + 1) < max_len) {
            buf[len++] = (char)ch;
            c_putc((char)ch);
            if (echo_uart) {
                uart_putc_blocking((char)ch);
            }
        }
    }

    buf[len] = '\0';
    return len;
}