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

    c_puts("Waiting on dma to copy 16 bytes (inc=dec=1)...\n");
    while (--timeout && !(INT_PENDING & INT_DMA_MASK));
    c_puts("INT_PENDING: 0x"); c_put_hex8(INT_PENDING); c_puts("\n");
    INT_PENDING |= INT_DMA_MASK;
    if (!timeout) { 
        c_puts("Timed out...\n");
    }
    present();

    // copy but don't advance src
    buf0[0]  = 0x10;
    timeout  = 0xFFFF;
    DMA_CTRL = DMA_CTRL_WR_DSTINC;
    c_puts("Waiting on dma to copy 16 bytes (inc=0,dec=1)...\n");
    while (--timeout && !(INT_PENDING & INT_DMA_MASK));
    c_puts("INT_PENDING: 0x"); c_put_hex8(INT_PENDING); c_puts("\n");
    INT_PENDING |= INT_DMA_MASK;
    if (!timeout) { 
        c_puts("Timed out...\n");
    }
    present();

    // copy but don't advance dst
    for (x = 0; x < 16; x++) { buf0[x] = 0x20 + x; buf1[x] = 0; }
    timeout  = 0xFFFF;
    DMA_CTRL = DMA_CTRL_WR_SRCINC;
    c_puts("Waiting on dma to copy 16 bytes (inc=1,dec=0)...\n");
    while (--timeout && !(INT_PENDING & INT_DMA_MASK));
    c_puts("INT_PENDING: 0x"); c_put_hex8(INT_PENDING); c_puts("\n");
    INT_PENDING |= INT_DMA_MASK;
    if (!timeout) { 
        c_puts("Timed out...\n");
    }
    present();

    // try MMIO 
    DMA_DST_ADDR_HI = 0xF0;
    DMA_DST_ADDR_LO = 0x00; // UART_DATA
    buf0[0] = 'H';
    buf0[1] = 'e';
    buf0[2] = 'l';
    buf0[3] = 'l';
    buf0[4] = 'o';
    DMA_CMD_LEN_LO  = 5;

    // copy but don't advance dst
    timeout  = 0xFFFF;
    DMA_CTRL = DMA_CTRL_WR_SRCINC;
    c_puts("Waiting on dma to copy 5 bytes to UART_DATA (inc=1,dec=0)...\n");
    while (--timeout && !(INT_PENDING & INT_DMA_MASK));
    c_puts("INT_PENDING: 0x"); c_put_hex8(INT_PENDING); c_puts("\n");
    INT_PENDING |= INT_DMA_MASK;
    if (!timeout) { 
        c_puts("Timed out...\n");
    }

    return 0;
}