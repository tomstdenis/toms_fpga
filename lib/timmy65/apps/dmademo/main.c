#include "timmy65.h"

uint8_t buf0[16];
uint8_t buf1[16];

void present(void)
{
    uint8_t x;
    for (x = 0; x < 16; x++) {
        c_put_hex8(buf1[x]); c_puts(" ");
    }
    c_puts("\n");
}

int main(void)
{
    uint8_t x;
    uint16_t y;
    uint16_t timeout=0xFFFF;

    INT_ENABLE = 0x00;

    c_clear(' ');

    for (x = 0; x < 16; x++) { buf0[x] = x; buf1[x] = 0; }

    y = (uint16_t)&buf0;
    DMA_SRC_ADDR_HI = y>>8;
    DMA_SRC_ADDR_LO = y&255;
    y = (uint16_t)&buf1;
    DMA_DST_ADDR_HI = y>>8;
    DMA_DST_ADDR_LO = y&255;
    DMA_CMD_LEN_HI  = 0;
    DMA_CMD_LEN_LO  = 16;
    DMA_CTRL        = DMA_CTRL_WR_SRCINC | DMA_CTRL_WR_DSTINC;

    c_puts("Waiting on dma to copy...\n");
    while (--timeout && !(INT_PENDING & INT_DMA_MASK));
    c_puts("INT_PENDING: 0x"); c_put_hex8(INT_PENDING); c_puts("\n");
    INT_PENDING |= INT_DMA_MASK;
    if (!timeout) { 
        c_puts("Timed out...\n");
    }
    present();


    return 0;
}