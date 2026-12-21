#include "timmy65.h"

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
