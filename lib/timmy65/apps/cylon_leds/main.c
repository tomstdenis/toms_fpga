#include <stdint.h>
#include "timmy65.h"

#define STEP_DELAY_OUTER  900u
#define STEP_DELAY_INNER  255u

static volatile uint8_t * const gpio_dir[4] = {
    &GPIO_DIR0, &GPIO_DIR1, &GPIO_DIR2, &GPIO_DIR3
};

static volatile uint8_t * const gpio_data[4] = {
    &GPIO_DATA0, &GPIO_DATA1, &GPIO_DATA2, &GPIO_DATA3
};

static int poll_quit(void) {
    if (UART_STATUS & UART_STATUS_RX_READY) {
        uint8_t ch = UART_DATA;
        if (ch == 'q' || ch == 'Q') {
            return 1;
        }
    }
    return 0;
}

static int wait_step(void) {
    uint16_t i;
    volatile uint8_t j;
    for (i = 0; i < STEP_DELAY_OUTER; ++i) {
        if (poll_quit()) {
            return 1;
        }
        for (j = 0; j < STEP_DELAY_INNER; ++j) {
            /* ~10 MHz spin for clearly visible LED dwell */
        }
    }
    return 0;
}

static void clear_all_gpios(void) {
    uint8_t b;
    for (b = 0; b < 4u; ++b) {
        *gpio_data[b] = 0x00u;
    }
}

static void show_pin(uint8_t pin) {
    uint8_t bank = (uint8_t)(pin >> 3);
    uint8_t bit  = (uint8_t)(1u << (pin & 7u));
    uint8_t b;

    for (b = 0; b < 4u; ++b) {
        *gpio_dir[b]  = 0xFFu;
        *gpio_data[b] = (b == bank) ? bit : 0x00u;
    }

    c_gotoxy(0, 2);
    c_puts("PIN: ");
    c_put_hex16(pin);
    c_puts("  BANK(PMOD): ");
    c_put_hex16((uint8_t)(bank + 1u));
    c_puts("  MASK: ");
    c_put_hex16(bit);
    c_puts("  ");
}

int main(void) {
    int8_t pin = 0;
    int8_t dir = 1;

    c_clear(' ');
    c_gotoxy(0, 0);
    c_puts("TIMMY65 CYLON GPIO 0..31 (q to exit)");

    for (;;) {
        show_pin((uint8_t)pin);

        if (wait_step()) {
            break;
        }

        if (pin == 31) {
            dir = -1;
        } else if (pin == 0) {
            dir = 1;
        }
        pin = (int8_t)(pin + dir);
    }

    clear_all_gpios();
    c_clear(' ');
    return 0;
}
