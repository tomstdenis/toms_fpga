#ifndef QPI_H
#define QPI_H

#include <stdint.h>

// init the GPIO pins and enter quad IO mode from SPI mode
void qpi_enter_qio(uint8_t bank);

// write src[0..len-1] to SRAM[addr..addr+len-1]
void qpi_write_bytes(uint8_t bank, uint32_t addr, const uint8_t *src, uint16_t len);

// read SRAM[addr..addr+len-1] to ds[0..len-1]
void qpi_read_bytes(uint8_t bank, uint32_t addr, uint8_t *dst, uint16_t len, uint8_t dummy_nibbles);

// lower level functions for doing QPI using my form factor PMOD
#define QPI_SCK_BIT   0x01u
#define QPI_CS_BIT    0x02u
#define QPI_SIO_MASK  0xF0u
#define QPI_CTRL_MASK (QPI_SCK_BIT | QPI_CS_BIT)

/* Common QPI SRAM commands  */
#define QPI_CMD_WRITE   0x02u
#define QPI_CMD_READ    0x03u
#define QPI_CMD_EQIO    0x38u
#define QPI_CMD_RSTEN   0x66u
#define QPI_CMD_RST     0x99u

void qpi_init(uint8_t bank);
void qpi_cs_low(uint8_t bank);
void qpi_cs_high(uint8_t bank);

void qpi_set_tx(uint8_t bank);
void qpi_set_rx(uint8_t bank);

void qpi_tx_nibble(uint8_t bank, uint8_t nibble); /* nibble in low 4 bits */
uint8_t qpi_rx_nibble(uint8_t bank);             /* returns nibble in low 4 bits */

void qpi_tx_byte(uint8_t bank, uint8_t val);
uint8_t qpi_rx_byte(uint8_t bank);

/* SPI-over-QPI bootstrap: drives SIO3:SIO1 high (0xE0), bit 0 on SIO0 (0x10) */
void qpi_spi_tx_byte(uint8_t bank, uint8_t val);

void qpi_read_bytes_asm(uint8_t bank, uint8_t *dst, uint16_t len);
void qpi_write_bytes_asm(uint8_t bank, const uint8_t *src, uint16_t len);

#endif