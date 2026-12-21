#include "timmy65.h"

void c_clear(uint8_t fill) {
    uint16_t i;
    volatile uint8_t *p = VGA_MEM;
    for (i = 0; i < (uint16_t)VGA_COLS * VGA_ROWS; ++i) {
        *p++ = fill;
    }
    cur_x = 0;
    cur_y = 0;
}
