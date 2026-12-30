#include "timmy65.h"

uint8_t  sd_is_init = 0;
uint32_t sd_sectors;

/* statics instead of parameters/locals: much smaller code on cc65 */
static uint8_t bk, r, n;
static uint16_t i;
static uint32_t arg;
static uint8_t *ptr;
static uint8_t csd[16];

static uint8_t rx(void)
{
    return spi_transfer(bk, 0xFF);
}

static void release(void)
{
    spi_cs(bk, 1);
    rx();
}

/* send cmd with 'arg'; returns R1, or 0xFF on timeout */
static uint8_t cmd(uint8_t c)
{
    spi_cs(bk, 0);
    rx();
    rx();
    spi_transfer(bk, 0x40 | c);
    for (n = 4; n; ) {
        spi_transfer(bk, ((uint8_t *)&arg)[--n]);   /* MSB first */
    }
    /* only CMD0 and CMD8 need a real CRC */
    spi_transfer(bk, c == 0 ? 0x95 : 0x87);
    i = 1024;
    do {
        r = rx();
    } while ((r & 0x80) && --i);
    return r;
}

/* wait for the 0xFE token, read len bytes into ptr, skip CRC */
static uint8_t read_data(uint16_t len)
{
    for (i = 16384; rx() != 0xFE; ) {
        if (!--i) return 1;
    }
    do {
        *ptr++ = rx();
    } while (--len);
    rx();
    rx();
    return 0;
}

static uint8_t try_init(void)
{
    static uint16_t t;

    spi_cs(bk, 1);                      /* 80 clocks with CS high */
    for (n = 10; n; --n) rx();

    arg = 0;
    if (cmd(0) != 0x01) return 0;
    arg = 0x1AA;
    if (cmd(8) != 0x01) return 0;       /* rejects v1 cards */
    if (rx() || rx() || rx() != 0x01 || rx() != 0xAA) return 0;

    for (t = 4096; ; --t) {             /* ACMD41 until ready */
        if (!t) return 0;
        arg = 0;
        if (cmd(55) != 0x01) return 0;
        arg = 0x40000000;
        if (cmd(41) == 0x00) break;
    }

    arg = 0;
    ptr = csd;
    if (cmd(9) || read_data(16)) return 0;

    /* CSD v2: sectors = (C_SIZE + 1) * 1024, C_SIZE = bits 69:48 */
    sd_sectors = ((((uint32_t)(csd[7] & 0x3F) << 16)
                 | ((uint16_t)csd[8] << 8)
                 | csd[9]) + 1) << 10;
    return 1;
}

static void sector_op(uint8_t wr)
{
    static uint8_t tries;
    static uint8_t *buf;

    if (!sd_is_init) return;
    buf = ptr;

    for (tries = 33; tries; --tries) {
        release();
        ptr = buf;
        r = 1;                          /* assume failure */
        if (cmd(wr ? 24 : 17) == 0) {
            if (wr) {
                spi_transfer(bk, 0xFE);
                i = 512;
                do {
                    spi_transfer(bk, *ptr++);
                } while (--i);
                rx();                   /* CRC */
                rx();
                if ((rx() & 0x1F) == 0x05) {
                    for (i = 32768u; i; --i) {
                        if (rx()) { r = 0; break; }   /* no longer busy */
                    }
                }
            } else {
                r = read_data(512);
            }
        }
        release();
        if (!r) return;
    }
}

void sd_init_card(uint8_t bank)
{
    static uint8_t tries;

    bk = bank;
    spi_init(bank);
    sd_is_init = 0;
    for (tries = 16; tries && !sd_is_init; --tries) {
        sd_is_init = try_init();
    }
    release();
}

void sd_read_sector(uint8_t bank, uint32_t sector, uint8_t *buf)
{
    bk = bank;
    arg = sector;
    ptr = buf;
    sector_op(0);
}

void sd_write_sector(uint8_t bank, uint32_t sector, uint8_t *buf)
{
    bk = bank;
    arg = sector;
    ptr = buf;
    sector_op(1);
}