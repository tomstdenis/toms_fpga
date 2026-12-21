#include <stdint.h>
#include "timmy65.h"

#define EVEN_MASK  0x55u
#define ODD_MASK   0xAAu

static void delay_cycles(uint16_t outer) {
    uint16_t i;
    volatile uint8_t j;
    for (i = 0; i < outer; ++i) {
        for (j = 0; j < 200u; ++j) {
            /* spin */
        }
    }
}

int main(void) {
    uint8_t phase = 0;

    GPIO_DIR0 = 0xFFu;
    GPIO_DATA0 = 0x00u;

    c_clear(' ');
    c_gotoxy(0, 0);
    c_puts("GPIO0 LED PARITY TEST (q to exit)\n");

    for (;;) {
        if (UART_STATUS & UART_STATUS_RX_READY) {
            uint8_t ch = UART_DATA;
            if (ch == 'q' || ch == 'Q') {
                break;
            }
        }

        if (phase == 0) {
            GPIO_DATA0 = EVEN_MASK;
            c_gotoxy(0, 2);
            c_puts("EVEN (0x55) ");
            phase = 1;
        } else {
            GPIO_DATA0 = ODD_MASK;
            c_gotoxy(0, 2);
            c_puts("ODD  (0xAA) ");
            phase = 0;
        }

        delay_cycles(400u);
    }

    GPIO_DATA0 = 0x00u;
    return 0;
}