#include "timmy65.h"

void memset(void *dst, int v, int n)
{
    uint8_t *a = dst;
    while (n--) { *a++ = v; }
}