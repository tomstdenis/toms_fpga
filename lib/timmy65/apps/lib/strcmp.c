#include "timmy65.h"

int strcmp(char *a, char *b)
{
    while (*a) {
        if (*a++ != *b++) {
            return 1;
        }
    }
    if (*b) return 1;
    return 0;
}