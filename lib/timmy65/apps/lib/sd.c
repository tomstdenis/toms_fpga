#include "timmy65.h"

// send a SD CMD
static uint16_t sd_cmd(uint8_t bank, uint8_t cmd, uint32_t param, uint8_t crc)
{
	uint16_t r1, tries;
	
	// clock out 16 bits
    spi_cs(bank, 0);
	spi_transfer(bank, 0xFF);
	spi_transfer(bank, 0xFF);

	// transfer cmd, then param, then crc
	spi_transfer(bank, 0x40 + cmd);
	spi_transfer(bank, (param>>24)&0xFF);
	spi_transfer(bank, (param>>16)&0xFF);
	spi_transfer(bank, (param>>8)&0xFF);
	spi_transfer(bank, param&0xFF);
	spi_transfer(bank, crc);
	
	// try to read R1 byte
	for (tries = 0; tries < 1024; tries++) {
		r1 = spi_transfer(bank, 0xFF);
		if (!(r1 & 0x80)) {
			return r1 & 0xFF;
		}
	}
	return 0xFFFF;
}

// read a block, when called we're expecting a read token 0xFE coming up at some point
static int sd_read_block(uint8_t bank, uint8_t *dst, uint16_t len)
{
	uint16_t x, t;
	
	for (x = 0; x < 16384; x++) {
		t = spi_transfer(bank, 0xFF);
		if (t == 0xFE) {
			// ready
			for (x = 0; x < len; x++) {
				*dst++ = spi_transfer(bank, 0xFF);
			}
			// skip CRC
			spi_transfer(bank, 0xFF);
			spi_transfer(bank, 0xFF);
			
			return 0;
		}
	}
	return 1;
}

// initialize an SD card
uint8_t  sd_is_init = 0;
uint32_t sd_sectors;
static int sd_init(uint8_t bank)
{
	uint32_t tries, x, y;
	uint8_t csd[16];
	tries = 0;
top:	
	for (; tries < 16; tries++) {
		// toggle SCK 80 times while CS is high (exit with CS low)
        spi_cs(bank, 1);
		for (x = 0; x < 10; x++) {
			spi_transfer(bank, 0xFF);
		}
        spi_cs(bank, 0);

		// send CMD0
		if (sd_cmd(bank, 0, 0x00000000, 0x95) != 0x01) {
			continue;
		}
		
		// send CMD8 (rejects v1 cards)
		if (sd_cmd(bank, 8, 0x000001AA, 0x87) != 0x01) {
			continue;
		}
		
		// receive CMD8 payload
		if (spi_transfer(bank, 0xFF) != 0x00) { continue; }
		if (spi_transfer(bank, 0xFF) != 0x00) { continue; }
		if (spi_transfer(bank, 0xFF) != 0x01) { continue; }
		if (spi_transfer(bank, 0xFF) != 0xAA) { continue; }
		
		// loop on ACMD41
		for (x = 0; x < 256; x++) {
			if (sd_cmd(bank, 55, 0x00000000, 0x00) != 0x01) {
				++tries;
				goto top;
			}
			if (sd_cmd(bank, 41, 0x40000000, 0x00) == 0x00) {
				break;
			}
		}
		if (x == 256) {
			continue;
		}

		for (x = 0; x < 256; x++) {
			if (sd_cmd(bank, 58, 0x00000000, 0x00) != 0) {
				++tries;
				goto top;
			}
			y = spi_transfer(bank, 0xFF);
			spi_transfer(bank, 0xFF);
			spi_transfer(bank, 0xFF);
			spi_transfer(bank, 0xFF);
			if (y & 0x80) {
				// TODO: 0x40 is HC flag
				break;
			}
		}
		if (x == 256) {
			continue;
		}

		// read CSD
		if (sd_cmd(bank, 9, 0x00000000, 0x00) != 0) {
			continue;
		}
		if (sd_read_block(bank, csd, 16) != 0) {
			continue;
		}
		
		// # of sectors is bits 69:48 shifted left 10 bits (the data is transmitted big endian...)
		sd_sectors = (((uint32_t)csd[15-6])                     | // bits 55:48
		             ((uint32_t)csd[15-7] << 8)                 | // bits 63:56
		             ((uint32_t)(csd[15-8] & 0x1F) << 16)) << 10; // bits 69:64

		// raise CS and clock out
        spi_cs(bank, 1);
		spi_transfer(bank, 0xFF);
		spi_transfer(bank, 0xFF);
		sd_is_init = 1;
		return 1;
	}
	return 0;
}

static int sd_sector_op(uint8_t bank, uint32_t sector, unsigned char *dst, int wr_en)
{
	uint32_t r, x;
	int ret;
	
	if (!sd_is_init) {
		if (!sd_init(bank)) {
			return -1;
		}
	}
	
	ret = -1;
	r = 0;

retry:
	spi_cs(bank, 1);
	spi_transfer(bank, 0xFF); // lower CS after clocking a byte
	spi_cs(bank, 0);
	if (sd_cmd(bank, wr_en ? 24 : 17, sector, 0) != 0) { goto error; }

	if (wr_en) {
		spi_transfer(bank, 0xFE);
		for (x = 0; x < 512; x++) {
			spi_transfer(bank, dst[x]);
		}
		
		spi_transfer(bank, 0xFF); // CRC
		spi_transfer(bank, 0xFF);
		if ((spi_transfer(bank, 0xFF) & 0x1F) != 0x05) { goto error; }
		for (x = 8193; --x;) {
			if (spi_transfer(bank, 0xFF)) { break; }
		}
		if (x == 0) { goto error; }
	} else {
		if (sd_read_block(bank, dst, 512) != 0) { goto error; }
		
	}

	ret = 0;
error:
    spi_cs(bank, 1);
	spi_transfer(bank, 0xFF);
	spi_transfer(bank, 0xFF);

	// retry command upto 32 times before bailing
	if (ret != 0 && r++ < 32) {
		// wait_ms(250);								// wait 250ms between tries
		goto retry;
	}
	return ret;
}

void sd_init_card(uint8_t bank)
{
    spi_init(bank);
    sd_init(bank);
}

void sd_read_sector(uint8_t bank, uint32_t sector, uint8_t *buf)
{
    if (sd_is_init) {
        sd_sector_op(bank, sector, buf, 0);
    }
}

void sd_write_sector(uint8_t bank, uint32_t sector, uint8_t *buf)
{
    if (sd_is_init) {
        sd_sector_op(bank, sector, buf, 1);
    }
}
