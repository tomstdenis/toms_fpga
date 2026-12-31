#ifndef TIMMY65_H
#define TIMMY65_H

#include "timmy65_regs.h"
#include "timmy65_console.h"
#include "timmy65_qpi.h"
#include "timmy65_spi.h"
#include "timmy65_uart.h"
#include "timmy65_controller.h"
#include "timmy65_tile.h"
#include "timmy65_sd.h"
#include "timmy65_disk.h"

// some C lib helpers
int strcmp(char *a, char *b);
void memcpy(void *dst, void *src, int len);
void memset(void *dst, int v, int n);

#endif