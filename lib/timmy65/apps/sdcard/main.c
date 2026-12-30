#include "timmy65.h"

#define BANK 2

uint8_t buf[512];

static void display(void)
{
    uint16_t x;
    for (x = 0; x < 512; x++) {
        if (!(x&15)) {
            c_put_hex16(x); c_puts(": ");
        }
        c_put_hex8(buf[x]); c_puts(" ");
        if ((x & 15) == 15) {
            c_puts("\n");
        }
    }
}

int main(void)
{
    uint16_t x;

    c_clear(' ');
    sd_init_card(BANK);
    if (sd_is_init == 1) {
        c_puts("SD card is initialized: 0x");
        c_put_hex8((sd_sectors >> 24) & 0xFF);
        c_put_hex8((sd_sectors >> 16) & 0xFF);
        c_put_hex8((sd_sectors >> 8) & 0xFF);
        c_put_hex8((sd_sectors) & 0xFF);
        c_puts("\n");

        // read sector
        sd_read_sector(BANK, 0, buf);
        c_puts("Sector #0: \n");
        display();

        // let's change it 
        for (x = 0; x < 512; x++) { buf[x] += 1; };
        sd_write_sector(BANK, 0, buf);

        // clear it and re read
        for (x = 0; x < 512; x++) { buf[x] = 0; };
        sd_read_sector(BANK, 0, buf);
        c_puts("Sector #0 (after mod): \n");
        display();

    } else {
        c_puts("SD card failed to initialize...\n");
    }
    return 0;
}