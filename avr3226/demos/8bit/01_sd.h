#if !defined(SD_H) && defined(ENABLE)
#define SD_H

uint8_t sd_card_active = 0;

#ifdef HOSTPC

FILE *sd_host_file = NULL;
int sd_card_no_disks = 0, sd_card_cur_disk = 0;
void sd_init_card(void)
{
    sd_host_file = fopen("disk.img", "rb");
    if (sd_host_file) {
        uint32_t size;
        fseek(sd_host_file, 0, SEEK_END);
        sd_card_no_disks = ftell(sd_host_file) / (35 * 16 * 512);
        fseek(sd_host_file, 0, SEEK_SET);
    }
    sd_card_active = sd_host_file ? 1 : 0;
}

void sd_read_sector(uint32_t sector, uint8_t *buf)
{
    memset(buf, 0, 512);
    if (sd_host_file) {
#ifdef TRACE
        fprintf(logfile, "\nSeeking to sector %u\n", sector);
#endif        
        fseek(sd_host_file, sector * 512, SEEK_SET);
        fread(buf, 1, 512, sd_host_file);
    }
}

void sd_write_sector(uint32_t sector, uint8_t *buf)
{
    if (sd_host_file) {
#ifdef TRACE
        fprintf(logfile, "\nSeeking to sector %u\n", sector);
#endif        
        fseek(sd_host_file, sector * 512, SEEK_SET);
        fwrite(buf, 1, 512, sd_host_file);
    }
}

#elif defined(ESP32)

#include <Arduino.h>
#include "FS.h"
#include "FFat.h"

File emu_fd;

void esp32_createfile(fs::FS &fs)
{
		// create memory file
	  emu_fd = fs.open("/mem", FILE_WRITE);
		uint8_t buf[32];
		uint32_t x;
		memset(buf, 0, sizeof buf);
		for (x = 0; x < ((512UL*1024)/sizeof(buf)); x += sizeof(buf)) {
			emu_fd.write(buf, sizeof buf);
		}
}

void esp32_openfile(fs::FS &fs)
{
	  emu_fd = fs.open("/mem", FILE_WRITE);
}

// ESP32C3 storage code
void sd_init_card(void)
{
  if (!FFat.begin()) {
    Serial.println("FFat Mount Failed...formatting...");
    FFat.format();
		esp32_createfile(FFat);
  } else {
		esp32_openfile(FFat);
	}
}

void sd_read_sector(uint32_t sector, uint8_t *buf)
{
}

void sd_write_sector(uint32_t sector, uint8_t *buf)
{
}

#else // AVR

// pin 1 on my AVR 3226
#define SD_PIN 1

// shift a byte in/out
static uint8_t spi_transfer(uint8_t mosi_byte, uint8_t cs_start, uint8_t cs_end, uint8_t cs_sel)
{
	uint8_t v;
	
  digitalWrite(cs_sel, cs_start);
  v = SPI.transfer(mosi_byte);
  if (cs_start != cs_end) {
    digitalWrite(cs_sel, cs_end);
  }
  return v;
}

// send a SD CMD
static uint32_t sd_cmd(uint8_t cs_sel, uint8_t cmd, uint32_t param, uint8_t crc)
{
	uint32_t r1, tries;
	
	// clock out 16 bits
	spi_transfer(0xFF, 0, 0, cs_sel);
	spi_transfer(0xFF, 0, 0, cs_sel);

	// transfer cmd, then param, then crc
	spi_transfer(0x40 + cmd, 0, 0, cs_sel);
	spi_transfer((param>>24)&0xFF, 0, 0, cs_sel);
	spi_transfer((param>>16)&0xFF, 0, 0, cs_sel);
	spi_transfer((param>>8)&0xFF, 0, 0, cs_sel);
	spi_transfer(param&0xFF, 0, 0, cs_sel);
	spi_transfer(crc, 0, 0, cs_sel);
	
	// try to read R1 byte
	for (tries = 0; tries < 1024; tries++) {
		r1 = spi_transfer(0xFF, 0, 0, cs_sel);
		if (!(r1 & 0x80)) {
			return r1 & 0xFF;
		}
	}
	return 0xFFFFFFFF;
}

// read a block, when called we're expecting a read token 0xFE coming up at some point
static int sd_read_block(uint8_t cs_sel, uint8_t *dst, uint16_t len)
{
	uint16_t x, t;
	
	for (x = 0; x < 16384; x++) {
		t = spi_transfer(0xFF, 0, 0, cs_sel);
		if (t == 0xFE) {
			// ready
			for (x = 0; x < len; x++) {
				*dst++ = spi_transfer(0xFF, 0, 0, cs_sel);
			}
			// skip CRC
			spi_transfer(0xFF, 0, 0, cs_sel);
			spi_transfer(0xFF, 0, 0, cs_sel);
			
			return 0;
		}
	}
	return 1;
}

// initialize an SD card
uint8_t sd_is_init = 0;
uint32_t sd_sectors;
int sd_init(uint8_t cs_sel)
{
	uint32_t tries, x, y, t;
	uint8_t csd[16];
	tries = 0;
top:	
	for (; tries < 16; tries++) {
		

		// toggle SCK 80 times while CS is high (exit with CS low)
		for (x = 0; x < 10; x++) {
			spi_transfer(0xFF, 1, (x == 9) ? 0 : 1, cs_sel);
		}

		// send CMD0
		if (sd_cmd(cs_sel, 0, 0x00000000, 0x95) != 0x01) {
			continue;
		}
		
		// send CMD8 (rejects v1 cards)
		if (sd_cmd(cs_sel, 8, 0x000001AA, 0x87) != 0x01) {
			continue;
		}
		
		// receive CMD8 payload
		if (spi_transfer(0xFF, 0, 0, cs_sel) != 0x00) { continue; }
		if (spi_transfer(0xFF, 0, 0, cs_sel) != 0x00) { continue; }
		if (spi_transfer(0xFF, 0, 0, cs_sel) != 0x01) { continue; }
		if (spi_transfer(0xFF, 0, 0, cs_sel) != 0xAA) { continue; }
		
		// loop on ACMD41
		for (x = 0; x < 256; x++) {
			
			if (sd_cmd(cs_sel, 55, 0x00000000, 0x00) != 0x01) {
				++tries;
				goto top;
			}
			if (sd_cmd(cs_sel, 41, 0x40000000, 0x00) == 0x00) {
				break;
			}
		}
		if (x == 256) {
			continue;
		}

		for (x = 0; x < 256; x++) {
			
			if (sd_cmd(cs_sel, 58, 0x00000000, 0x00) != 0) {
				++tries;
				goto top;
			}
			y = spi_transfer(0xFF, 0, 0, cs_sel);
			spi_transfer(0xFF, 0, 0, cs_sel);
			spi_transfer(0xFF, 0, 0, cs_sel);
			spi_transfer(0xFF, 0, 0, cs_sel);
			if (y & 0x80) {
				// TODO: 0x40 is HC flag
				break;
			}
		}
		if (x == 256) {
			continue;
		}

		// read CSD
		if (sd_cmd(cs_sel, 9, 0x00000000, 0x00) != 0) {
			continue;
		}
		if (sd_read_block(cs_sel, csd, 16) != 0) {
			continue;
		}
		
		// # of sectors is bits 69:48 shifted left 10 bits (the data is transmitted big endian...)
		sd_sectors = (((uint32_t)csd[15-6])                     | // bits 55:48
		             ((uint32_t)csd[15-7] << 8)                 | // bits 63:56
		             ((uint32_t)(csd[15-8] & 0x1F) << 16)) << 10; // bits 69:64

		// raise CS and clock out
		spi_transfer(0xFF, 1, 1, cs_sel);
		spi_transfer(0xFF, 1, 1, cs_sel);
		sd_is_init = 1;
		return 1;
	}
	return 0;
}

int sd_sector_op(uint8_t cs_sel, uint32_t sector, unsigned char *dst, int wr_en)
{
	uint32_t r, x;
	int ret;
	
	if (!sd_is_init) {
		if (!sd_init(cs_sel)) {
			return -1;
		}
	}
	
	ret = -1;
	r = 0;

retry:
	
	spi_transfer(0xFF, 1, 0, cs_sel); // lower CS after clocking a byte
	if (sd_cmd(cs_sel, wr_en ? 24 : 17, sector, 0) != 0) { goto error; }

	if (wr_en) {
		spi_transfer(0xFE, 0, 0, cs_sel);
		for (x = 0; x < 512; x++) {
			spi_transfer(dst[x], 0, 0, cs_sel);
		}
		
		spi_transfer(0xFF, 0, 0, cs_sel); // CRC
		spi_transfer(0xFF, 0, 0, cs_sel);
		if ((spi_transfer(0xFF, 0, 0, cs_sel) & 0x1F) != 0x05) { goto error; }
		for (x = 8193; --x;) {
			
			if (spi_transfer(0xFF, 0, 0, cs_sel)) { break; }
		}
		if (x == 0) { goto error; }
	} else {
		if (sd_read_block(cs_sel, dst, 512) != 0) { goto error; }
		
	}

	ret = 0;
error:
	spi_transfer(0xFF, 1, 1, cs_sel);
	spi_transfer(0xFF, 1, 1, cs_sel);

	// retry command upto 32 times before bailing
	if (ret != 0 && r++ < 32) {
		// wait_ms(250);								// wait 250ms between tries
		goto retry;
	}
	return ret;
}

void sd_init_card(void)
{
    // CS pin is output and default high
    pinMode(SD_PIN, OUTPUT);
    digitalWrite(SD_PIN, HIGH);

    if (sd_init(SD_PIN) == 1) {
        sd_card_active = sd_is_init;
    } else {
        sd_card_active = 0;
    }
    
}

void sd_read_sector(uint32_t sector, uint8_t *buf)
{
    if (sd_is_init) {
        //Serial.print("DSK: read sector: "); Serial.println(sector, DEC);
        sd_sector_op(SD_PIN, sector, buf, 0);
    }
}

void sd_write_sector(uint32_t sector, uint8_t *buf)
{
    if (sd_is_init) {
        //Serial.print("DSK: write sector: "); Serial.println(sector, DEC);
        sd_sector_op(SD_PIN, sector, buf, 1);
    }
}

#endif

#endif
