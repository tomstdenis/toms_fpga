#include "timmy65.h"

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
