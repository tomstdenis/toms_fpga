#include "timmy65.h"

void c_puts(const char *s) {
    while (*s) {
        c_putc(*s++);
    }
}
