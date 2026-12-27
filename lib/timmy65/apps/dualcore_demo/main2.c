#include <stdint.h>

int main(void)
{
    volatile uint8_t *gbl = (uint8_t*)0x7F00;
    for (;;) {
        (*gbl)++;
    }
}