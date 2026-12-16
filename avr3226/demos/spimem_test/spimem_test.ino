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

#if 1
#define CS_PIN 0
#define STRIDE 64
#define test_write sram_write
#define test_read  sram_read
#else
#define CS_PIN 13
#define STRIDE 256
#define test_write eeprom_write
#define test_read  eeprom_read
#endif


#include <avr/io.h>

bool is_using_external_clock(void) {
    // Check the main clock control select bits in MCLKCTRLA
    // CLKCTRL_CLKSEL_EXTCLK_gc indicates the external clock option is selected
    uint8_t clock_sel = CLKCTRL.MCLKCTRLA & CLKCTRL_CLKSEL_gm;
    
    // Check the status register to ensure the system has switched over and is stable
    // MCLKSTATUS.SEL0 / status bits show if the source is active
    bool ext_active = (clock_sel == CLKCTRL_CLKSEL_EXTCLK_gc);
    
    return ext_active;
}

uint8_t buf[STRIDE], buf2[STRIDE];
void setup() {
  uint32_t x, y, m;

  // enable 2nd serial to test voltage divider 
  Serial1.begin(230400, SERIAL_8N1 | SERIAL_TX_ONLY);

  Serial.begin(9600);
  SPI.swap(1);
  SPI.begin();

  pinMode(0, OUTPUT);
  digitalWrite(0, HIGH);
  pinMode(1, OUTPUT);
  digitalWrite(1, HIGH);
  pinMode(13, OUTPUT);
  digitalWrite(13, HIGH);

  // set CS pin high
  pinMode(CS_PIN, OUTPUT);
  digitalWrite(CS_PIN, HIGH);
  delay(100);

  Serial.println();
  Serial.print("Using EXT clock: ");
  Serial.println(is_using_external_clock() ? "true" : "false");

  // fill buffer
  for (x = 0; x < STRIDE; x++) {
    buf[x] = x;
  }
  // write it to sram
  m = micros();
  test_write(CS_PIN, 0x1200, buf, STRIDE/2);
  test_write(CS_PIN, 0x1200+(STRIDE/2), buf+(STRIDE/2), STRIDE/2);
  m = micros() - m;
  sprintf(buf2, "\n\rWrote %d bytes in %d us\n\r", STRIDE, m);
  Serial.write(buf2, strlen(buf2));
  //clear local copy
  for (x = 0; x < STRIDE; x++) {
    buf[x] = 0;
  }
  // read it
  m = micros();
  test_read(CS_PIN, 0x1200, buf, STRIDE);
  m = micros() - m;
  sprintf(buf2, "Read %d bytes in %d us\n\r", STRIDE, m);
  Serial.write(buf2, strlen(buf2));
  Serial.print("buf read back as [ ");
  for (x = 0; x < STRIDE; x++) {
    Serial.print(buf[x], DEC);
    if (x < STRIDE - 1) {
      Serial.print(", ");
    }
  }
  Serial.println("]");

  // run abuse test on this 1Mbit part
  for (y = 0; y < STRIDE; y++) {
    buf[y] = y;
  }
  for (;;) {
    Serial.print("Writing out 128KB of 0x");
    Serial.print(buf[0], HEX);
    Serial.print(" in ");
    m = millis();
    for (x = 0; x < (1UL<<17); x += STRIDE) {
      test_write(CS_PIN, x, buf, STRIDE);
    }
    m = millis() - m;
    Serial.print(m, DEC);
    Serial.println(" ms");
    Serial.print("Reading out 128KB of 0x");
    Serial.print(buf[0], HEX);
    Serial.print(" in ");
    m = millis();
    for (x = 0; x < (1UL<<17); x += STRIDE) {
      for (y = 0; y < STRIDE; y++) {
        buf2[y] = ~buf[y];
      }
      test_read(CS_PIN, x, buf2, STRIDE);
      for (y = 0; y < STRIDE; y++) {
        if (buf[y] != buf2[y]) {
          Serial.print("Differed at address: ");
          Serial.println(x + y, HEX);
        }
      }
    }
    m = millis() - m;
    Serial.print(m, DEC);
    Serial.println(" ms");

    for (x = 0; x < STRIDE; x++) {
      buf[x]++;
    }
    if (&test_write == &eeprom_write && buf[0] == 0x04) {
      // loop forever to avoid wearing out memory
      Serial.println("Halting test to avoid murdering my poor EEPROM");
      return; // jump to loop();
    }
  }
}
