#ifndef MEMORY_H
#define MEMORY_H

// EEPROM programming page size
#define EEPROM_PAGE 256

#include "SPI.h"

// start a SPI transaction
void spi_mem_start_trans(int cs_pin)
{
  digitalWrite(cs_pin, LOW);
  SPI.beginTransaction(SPISettings(10000000, MSBFIRST, SPI_MODE0)); // adjust clock speed per your SRAM specs
}

void spi_mem_end_trans(int cs_pin)
{
  SPI.endTransaction();
  digitalWrite(cs_pin, HIGH);
}

// start a memory command
void spi_mem_start_cmd(int cs_pin, uint32_t address, uint8_t cmd)
{
  spi_mem_start_trans(cs_pin);
  SPI.transfer(cmd);
  SPI.transfer((address>>16)&0xFF);
  SPI.transfer((address>>8)&0xFF);
  SPI.transfer(address&0xFF);
}

// send single byte command
void spi_mem_single_pulse(int cs_pin, uint8_t cmd)
{
  spi_mem_start_trans(cs_pin);
  SPI.transfer(cmd); // WREN write enable
  spi_mem_end_trans(cs_pin);
}

// send a single byte command and return the next byte read
uint8_t spi_mem_single_cmd(int cs_pin, uint8_t cmd)
{
  uint8_t res;
  spi_mem_start_trans(cs_pin);
  SPI.transfer(cmd); // WREN write enable
  res = SPI.transfer(0xFF);
  spi_mem_end_trans(cs_pin);
  return res;
}

// also works as eeprom_read()
// 23A1024 SRAM
// read a block of memory into CPU memory
void sram_read(int cs_pin, uint32_t address, uint8_t *dst, uint16_t len)
{
  spi_mem_start_cmd(cs_pin, address, 0x03);
  while (len--) {
    *dst++ = SPI.transfer(0xFF);
  }
  spi_mem_end_trans(cs_pin);
}
#define eeprom_read sram_read

// write CPU memory out to SPI SRAM memory 
void sram_write(int cs_pin, uint32_t address, const uint8_t *src, uint16_t len)
{
  spi_mem_start_cmd(cs_pin, address, 0x02);
  while (len--) {
    SPI.transfer(*src++);
  }
  spi_mem_end_trans(cs_pin);
}

// 23CSM01 EEPROM
// Wait for Write-in-progress
void eeprom_wait_wip(int cs_pin)
{
  // wait while writing
  uint8_t status;
  do {
    status = spi_mem_single_cmd(cs_pin, 0x05); // RDSR read status reg
  } while (status & 1);
}

// Write from CPU memory to EEPROM memory across page boundaries
void eeprom_write(int cs_pin, uint32_t address, const uint8_t *src, uint16_t len)
{
  eeprom_wait_wip(cs_pin);

  while (len > 0) {
    uint16_t page_offset = (address & (EEPROM_PAGE - 1));
    uint16_t page_space  = (EEPROM_PAGE - page_offset);
    uint16_t plen        = (len < page_space) ? len : page_space;

    // Enable write latch
    spi_mem_single_pulse(cs_pin, 0x06); // WREN

    // Write up to the end of the current EEPROM page
    sram_write(cs_pin, address, src, plen);

    // Wait for EEPROM to commit page to non-volatile memory
    eeprom_wait_wip(cs_pin);

    address += plen;
    src     += plen;
    len     -= plen;
  }
}

#endif
