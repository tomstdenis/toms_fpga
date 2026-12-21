#include "timmy65.h"

void c_gotoxy(uint8_t x, uint8_t y) {
    cur_x = (x < VGA_COLS) ? x : (uint8_t)(VGA_COLS - 1);
    cur_y = (y < VGA_ROWS) ? y : (uint8_t)(VGA_ROWS - 1);
}
