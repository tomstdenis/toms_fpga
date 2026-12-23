/* plasma.c - Timmy65 text-mode demo
 *
 * Press q or Q on the UART to exit.
 */

#include <stdint.h>
#include "timmy65.h"

static const char ramp[] = " .,:;irsXA253hMH";

/* Convert an 8-bit phase into a 0..254 triangle wave. */
static uint8_t tri(uint8_t p)
{
    if (p & 0x80u) {
        p = (uint8_t)(0xFFu - p);
    }
    return (uint8_t)(p << 1);
}

/* Nonblocking UART input. */
static uint8_t quit_pressed(void)
{
    while (UART_STATUS & UART_STATUS_RX_READY) {
        uint8_t c = UART_DATA;  /* Reading pops the RX byte. */

        if (c == (uint8_t)'q' || c == (uint8_t)'Q') {
            return 1u;
        }
    }

    return 0u;
}

static void render_plasma(uint8_t phase)
{
    uint8_t x;
    uint8_t y;

    for (y = 0; y < VGA_ROWS; ++y) {
        uint8_t y3 = (uint8_t)((y << 1) + y);       /* y * 3 */
        uint8_t y5 = (uint8_t)((y << 2) + y);       /* y * 5 */

        for (x = 0; x < VGA_COLS; ++x) {
            uint8_t x3 = (uint8_t)((x << 1) + x);   /* x * 3 */
            uint16_t value =
                (uint16_t)tri((uint8_t)(x3 + phase)) +
                (uint16_t)tri((uint8_t)(y5 + phase)) +
                (uint16_t)tri((uint8_t)((x3 + y3) +
                                        (phase << 1))) +
                (uint16_t)tri((uint8_t)(x3 - y3 - phase));
            uint8_t level = (uint8_t)(value >> 6);  /* 0..15 */

            VGA_MEM[(uint16_t)y * VGA_COLS + x] =
                (uint8_t)ramp[level];
        }
    }
}

int main(void)
{
    uint8_t phase = 0;

    c_clear(' ');

    while (!quit_pressed()) {
        render_plasma(phase);
        ++phase;
    }

    c_clear(' ');
    c_gotoxy(0, 0);
    c_puts("Goodbye from Timmy65!");
    return 0;
}
