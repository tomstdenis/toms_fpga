#include "timmy65.h"

static uint8_t cur_x = 0;
static uint8_t cur_y = 0;

static uint8_t uart_getc_blocking(void) {
    uint8_t ch;
    while (!(UART_STATUS & UART_STATUS_RX_READY)) {
        /* wait for latched RX byte */
    }
    ch = UART_DATA;
    return ch;
}

static void uart_putc_blocking(char c) {
    while (UART_STATUS & UART_STATUS_TX_FULL) {
        /* wait for TX FIFO space */
    }
    UART_DATA = (uint8_t)c;
}

static volatile uint8_t *vga_cell_ptr(uint8_t x, uint8_t y) {
    return &VGA_MEM[(uint16_t)y * VGA_COLS + x];
}

void c_clear(uint8_t fill) {
    uint16_t i;
    volatile uint8_t *p = VGA_MEM;
    for (i = 0; i < (uint16_t)VGA_COLS * VGA_ROWS; ++i) {
        *p++ = fill;
    }
    cur_x = 0;
    cur_y = 0;
}

void c_gotoxy(uint8_t x, uint8_t y) {
    cur_x = (x < VGA_COLS) ? x : (uint8_t)(VGA_COLS - 1);
    cur_y = (y < VGA_ROWS) ? y : (uint8_t)(VGA_ROWS - 1);
}

uint8_t c_getx(void) {
    return cur_x;
}

uint8_t c_gety(void) {
    return cur_y;
}

void c_scroll(uint8_t lines, uint8_t fill) {
    uint16_t row_bytes = VGA_COLS;
    uint16_t move_bytes;
    uint16_t i;
    volatile uint8_t *dst;
    volatile uint8_t *src;

    if (lines == 0) {
        return;
    }
    if (lines >= VGA_ROWS) {
        c_clear(fill);
        return;
    }

    move_bytes = (uint16_t)(VGA_ROWS - lines) * row_bytes;
    dst = VGA_MEM;
    src = VGA_MEM + (uint16_t)lines * row_bytes;
    for (i = 0; i < move_bytes; ++i) {
        *dst++ = *src++;
    }

    for (i = 0; i < (uint16_t)lines * row_bytes; ++i) {
        *dst++ = fill;
    }

    if (cur_y >= lines) {
        cur_y = (uint8_t)(cur_y - lines);
    } else {
        cur_y = 0;
    }
}

void c_putc(char c) {
    if (c == '\r') {
        cur_x = 0;
        return;
    }
    if (c == '\n') {
        cur_x = 0;
        if (++cur_y >= VGA_ROWS) {
            c_scroll(1, ' ');
            cur_y = VGA_ROWS - 1;
        }
        return;
    }
    if (c == '\b') {
        if (cur_x > 0) {
            --cur_x;
            *vga_cell_ptr(cur_x, cur_y) = ' ';
        } else if (cur_y > 0) {
            --cur_y;
            cur_x = VGA_COLS - 1;
            *vga_cell_ptr(cur_x, cur_y) = ' ';
        }
        return;
    }

    *vga_cell_ptr(cur_x, cur_y) = (uint8_t)c;
    if (++cur_x >= VGA_COLS) {
        cur_x = 0;
        if (++cur_y >= VGA_ROWS) {
            c_scroll(1, ' ');
            cur_y = VGA_ROWS - 1;
        }
    }
}

void c_puts(const char *s) {
    while (*s) {
        c_putc(*s++);
    }
}

static void c_put_nibble(uint8_t n) {
    n &= 0x0Fu;
    c_putc((char)(n < 10 ? ('0' + n) : ('A' + (n - 10))));
}

void c_put_hex8(uint8_t v) {
    c_put_nibble((uint8_t)(v >> 4));
    c_put_nibble(v);
}

void c_put_hex16(uint16_t v) {
    c_put_hex8((uint8_t)(v >> 8));
    c_put_hex8((uint8_t)(v & 0xFFu));
}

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