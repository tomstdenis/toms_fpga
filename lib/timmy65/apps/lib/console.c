#include "timmy65.h"

uint8_t cur_x = 0;
uint8_t cur_y = 0;

volatile uint8_t *vga_cell_ptr(uint8_t x, uint8_t y) {
    return &VGA_MEM[(uint16_t)y * VGA_COLS + x];
}
