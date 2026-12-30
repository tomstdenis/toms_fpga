#ifndef TIMMY65_SPI_H
#define TIMMY65_SPI_H

#include <stdint.h>

/* SPI mode 0, MSB first, on GPIO bank 0..3 */
#define SPI_SCK_MASK   0x01u
#define SPI_MISO_MASK  0x02u
#define SPI_MOSI_MASK  0x04u
#define SPI_CS_MASK    0x08u

void spi_init(uint8_t bank);                        /* CS high, SCK/MOSI low */
void spi_cs(uint8_t bank, uint8_t level);           /* 0 = assert, nonzero = release */
uint8_t spi_transfer(uint8_t bank, uint8_t val);    /* send val, return byte read */

#endif