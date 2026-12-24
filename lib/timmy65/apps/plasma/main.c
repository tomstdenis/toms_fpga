/* plasma.c - Timmy65 text-mode demo
 *
 * Press q or Q on the UART to exit.
 */

#include <stdint.h>
#include "timmy65.h"

static uint8_t tri_lut[256];
static const char ramp[] = " .,:;irsXA253hMH";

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

/* Generate once at startup. Values are quantized to 0..63. */
static void init_lut(void)
{
    uint16_t i;

    for (i = 0; i < 256u; ++i) {
        uint8_t p = (uint8_t)i;

        if (p & 0x80u) {
            p = (uint8_t)(0xFFu - p);
        }

        tri_lut[i] = (uint8_t)(p >> 1);
    }
}

static void render_plasma(uint8_t phase)
{
    volatile uint8_t *dst = VGA_MEM;

    /* Row-dependent phase indices. */
    uint8_t row_b = phase;
    uint8_t row_c = (uint8_t)(phase << 1);
    uint8_t row_d = (uint8_t)(0u - phase);

    uint8_t x;
    uint8_t y;

    for (y = 0; y < VGA_ROWS; ++y) {
        uint8_t ia = phase;
        uint8_t ic = row_c;
        uint8_t id = row_d;
        uint8_t b = tri_lut[row_b];

        for (x = 0; x < VGA_COLS; ++x) {
            /* Maximum sum is 252, so this stays 8-bit. */
            uint8_t value =
                (uint8_t)(tri_lut[ia] + b +
                          tri_lut[ic] + tri_lut[id]);

            *dst++ = (uint8_t)ramp[value >> 4];

            /* x advances by 3 in each phase index. */
            ia = (uint8_t)(ia + 3u);
            ic = (uint8_t)(ic + 3u);
            id = (uint8_t)(id + 3u);
        }

        /* y advances the row phase indices. */
        row_b = (uint8_t)(row_b + 5u);
        row_c = (uint8_t)(row_c + 3u);
        row_d = (uint8_t)(row_d - 3u);
    }
}
int main(void)
{
    uint8_t phase = 0;

    c_clear(' ');

    init_lut();
    while (!quit_pressed()) {
        render_plasma(phase);
        ++phase;
    }

    c_clear(' ');
    c_gotoxy(0, 0);
    c_puts("Goodbye from Timmy65!");
    return 0;
}
