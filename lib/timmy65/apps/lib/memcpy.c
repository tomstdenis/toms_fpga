#include "timmy65.h"

void memcpy(void *dst, void *src, int len)
{
    uint8_t *a = dst, *b = src;
    while (len--) { *a++ = *b++; }
}