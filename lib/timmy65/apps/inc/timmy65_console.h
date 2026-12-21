#ifndef TIMMY65_CONSOLE_H
#define TIMMY65_CONSOLE_H

#include <stddef.h>
#include <stdint.h>

extern uint8_t cur_x;
extern uint8_t cur_y;

volatile uint8_t *vga_cell_ptr(uint8_t x, uint8_t y);

void c_clear(uint8_t fill);
void c_gotoxy(uint8_t x, uint8_t y);
uint8_t c_getx(void);
uint8_t c_gety(void);
void c_scroll(uint8_t lines, uint8_t fill);
void c_putc(char c);
void c_puts(const char *s);
void c_put_hex8(uint8_t v);
void c_put_hex16(uint16_t v);
size_t c_gets(char *buf, size_t max_len, uint8_t echo_uart);

#endif /* TIMMY65_CONSOLE_H */