#include "timmy65.h"

static void c_put_nibble(uint8_t n) {
    n &= 0x0Fu;
    c_putc((char)(n < 10 ? ('0' + n) : ('A' + (n - 10))));
}

void c_put_hex8(uint8_t v) {
    c_put_nibble((uint8_t)(v >> 4));
    c_put_nibble(v);
}

void c_put_hex16(uint16_t v) {
    c_put_hex8((uint8_t)(v >> 8));
    c_put_hex8((uint8_t)(v & 0xFFu));
}
