// Configuration
#define CACHE_STATS			// Collect cache stats and display all stats
#define BENCHMARK			// Enable micros() timing of the CPU and display emulation
//#define TRACE 

#define BOARD_APPLE2		// Enable Apple 2 board emulation
//#define BOARD_RISCV

// handle programming mode
void prog_mode(void);
void warm_boot();

static uint8_t avr_kbd_buf[32];
static uint8_t avr_kbd_rptr = 0, avr_kbd_wptr = 0, avr_kbd_left = 32;

// UP    == 1B 5B 41
// DOWN  == 1B 5B 42
// RIGHT == 1B 5B 43
// LEFT  == 1B 5B 44

void avr_handle_esc(void)
{
	uint8_t ch;
	uint32_t tgt = millis();

	// looking for 3 char codes...
	while (!Serial.available() && ((uint32_t)(millis() - tgt) < 100));
	if (!Serial.available()) {
		// no follow on just add ESC to buffer
		return;
	}	
	ch = Serial.read();
	if (ch == 0x5B) {
		// 0x5B matched read the next byte
		tgt == millis();
		while (!Serial.available() && ((uint32_t)(millis() - tgt) < 100));
		if (!Serial.available()) {
			goto insert_ch;
		}
		ch = Serial.read();
		switch (ch) {
			case 0x41: avr_kbd_buf[avr_kbd_wptr] = 0x0B; break;
			case 0x42: avr_kbd_buf[avr_kbd_wptr] = 0x0A; break;
			case 0x43: avr_kbd_buf[avr_kbd_wptr] = 0x15; break;
			case 0x44: avr_kbd_buf[avr_kbd_wptr] = 0x08; break;
		}
	} else {
insert_ch:
		if (avr_kbd_left) {
			avr_kbd_wptr = (avr_kbd_wptr + 1) & 31;
			avr_kbd_buf[avr_kbd_wptr] = ch;
			--avr_kbd_left;
		}
	}
}

void avr_kbd_update(void)
{
	while (Serial.available() && avr_kbd_left) {
		avr_kbd_buf[avr_kbd_wptr] = Serial.read();
//Serial.println(avr_kbd_buf[avr_kbd_wptr], HEX);
		if (avr_kbd_buf[avr_kbd_wptr] == 0x80) {
			prog_mode();
			return;
		} else if (avr_kbd_buf[avr_kbd_wptr] == 0x1B) {
			avr_handle_esc();
		} else if (avr_kbd_buf[avr_kbd_wptr] == 0x12) { // ^R
			warm_boot();
		} else if (avr_kbd_buf[avr_kbd_wptr] == 0x7F) {
			// del to BS
			avr_kbd_buf[avr_kbd_wptr] = 0x08;
		}
		avr_kbd_wptr = (avr_kbd_wptr + 1) & 31;
		--avr_kbd_left;
	}
}

// return 1 if there's a byte available
int avr_kbd_ready(void)
{
	avr_kbd_update();
	return avr_kbd_left == 32 ? 0 : 1;
}

// return the byte read or -1 if none
int avr_kbd_read(void)
{
	int ch;
	avr_kbd_update();
	if (avr_kbd_left != 32) {
		ch = avr_kbd_buf[avr_kbd_rptr];
		avr_kbd_rptr = (avr_kbd_rptr + 1) & 31;
		++avr_kbd_left;
		if (ch == 0x80) {
			// enter prog mode
			prog_mode();
			return 0x00;
		} else {
			return ch;
		}
	}
	return -1;
}

#define ENABLE
#include "00_top.h"

void read_ser_bytes(uint8_t *buf, uint16_t len)
{
	while (len--) {
		while (!Serial.available());
		*buf++ = Serial.read();
	}
}

void write_ser_bytes(uint8_t *buf, uint16_t len)
{
	while (len--) {
		Serial.write(*buf++);
	}
}

void warm_boot(void)
{
	cpu_reset();
	cache_init();
}

void prog_mode(void)
{
	uint8_t ch;
	uint32_t addr, len;
	uint8_t *buf;

	buf = cache_reuse();
	Serial1.println("\r\nMonitor\n");

	for (;;) {
		while (!Serial.available());
		ch = Serial.read();

		switch (ch) {
			case 0x80: // enter program mode
				break;
			case 'r':
				cpu_reset();
				cache_init();
				return;
			case 0x1B: // (ESC) exit program mode
				Serial.write(ch);
				goto resume;
			case 0xC0: // SD write
				read_ser_bytes((uint8_t*)&addr, 4);
				read_ser_bytes((uint8_t*)&len, 4);
				len &= ~0x1FFUL;
				while (len) {
					uint32_t plen;

					Serial1.print("SD wr: addr:0x");
					Serial1.print(addr, HEX);
					Serial1.print(", left == ");
					Serial1.print(len, DEC);
					Serial1.print("   \r");

					// read programming data
					read_ser_bytes(buf, 512);

					// read flash first to see if it needs programming
					sd_read_sector(addr>>9, buf+512);
					if (memcmp(buf, buf+512, 512)) {
						// only program flash if it differs
						sd_write_sector(addr>>9, buf);
					}
					addr += 512;
					len  -= 512;
					Serial.write(0xAA);
				}
				Serial1.println("\n\rSD Write Done\r\n");
				Serial.write(0xC0);
				break;
			case 0xC1: // SD read
				read_ser_bytes((uint8_t*)&addr, 4);
				read_ser_bytes((uint8_t*)&len, 4);
				len &= ~0x1FFUL;  // multiple of 512 bytes
				while (len) {
					uint32_t plen;

					Serial1.print("SD rd: addr:0x");
					Serial1.print(addr, HEX);
					Serial1.print(", left == ");
					Serial1.print(len, DEC);
					Serial1.print("   \r");

					sd_read_sector(addr>>9, buf);
					for (plen = 0; plen < 512; plen += 32) {
						write_ser_bytes(buf + plen, 32);
						read_ser_bytes(buf, 1);
						if (buf[0] != 0x55) {
							Serial1.println("\n\rDid not get READ ACK\r\n");
							break;
						}
					}
					addr += 512;
					len  -= 512;
				}
				Serial.write(0xC1);
				Serial1.println("\n\rSD Read Done\r\n");
				break;
		}
	}

resume:
	Serial1.println("\x1b[7l\x1b[250h\x1b[251h\x1b[H\x1b[0;34;40m\x1b[2J");
#if defined(BOARD_APPLE1) || defined(BOARD_APPLE2)
	for (addr = 0; addr < 0x10000; addr += 512) {
		sd_read_sector(addr>>9, buf);
		mem_write_block(addr, 512, buf);
	}
#endif
	cpu_reset();
	cache_init();
	// reset keyboard handler
	avr_kbd_rptr = 0;
	avr_kbd_wptr = 0;
	avr_kbd_left = 32;
}

void setup(void)
{
	SPI.swap(1);
	SPI.begin();
	Serial.begin(230400);
	Serial1.begin(921600, SERIAL_8N1 | SERIAL_TX_ONLY);
	// switch into 40x25 mode with no line wrapping
	Serial1.println("\x1b[252h\x1b[7l\x1b[250h\x1b[251h\x1b[H\x1b[0;34;40m\x1b[2JTom's 8-bit emu: press ESC to boot");
	
	// init platform
	platform_init();

	// print out SD status
	Serial1.print("sd_card_active: "); Serial1.println(sd_card_active, DEC);

// API TESTs
#if 0
	{
		uint8_t buf[512];
		uint32_t x, y;

		// Test #1: simple mem write/read 
		Serial1.println("Test #1: mem_write_byte/mem_read_byte");

		// use mem_write_byte to fill memory
		for (x = 0; x < 0x40000; x++) {
			mem_write_byte(x, x >= 0x20000 ? 2 : 1);
		}

		// use mem_read_byte to verify it
		for (x = 0; x < 0x40000; x++) {
			buf[0] = (x < 0x20000) ? 1 : 2;
			if ((buf[1] = mem_read_byte(x)) != buf[0]) {
				Serial1.println("mem_write_byte failed at addr: ");
				Serial1.print(x, HEX);
				Serial1.print(" read value: ");
				Serial1.println(buf[1], HEX);
				for (;;);
			}
		}

		// Test #2: Should be able to cache_read_byte() it too
		Serial1.println("Test #2: cache_write_byte/cache_read_byte");

		// use mem_write_byte to fill memory (can only write 64KB address range)
		// in apple2 >= 0xC000 is latches/ROMS
		for (x = 0; x < 0xC000; x++) {
			cache_write_byte(x, (x >> 8) & 255);
		}

		// use mem_read_byte to verify it
		for (x = 0; x < 0xC000; x++) {
			buf[0] = (x >> 8) & 0xFF;
			if ((buf[1] = cache_read_byte(x)) != buf[0]) {
				Serial1.println("cache_write_byte failed at addr: ");
				Serial1.print(x, HEX);
				Serial1.print(" read value: ");
				Serial1.println(buf[1], HEX);
				for (;;);
			}
		}

		// Test #3 Copy first 16 sectors 
		Serial1.println("Test #3: SD read/compare");

		for (x = 0; x < 16; x++) {
			uint8_t *tmp = cache_reuse();
			sd_read_sector(x, tmp); // copy over where the cache would be
			memcpy(buf, tmp, 512);
			cache_init();
			// copy past the zero buffer...
			for (y = 0; y < 512; y++) { cache_write_byte(256 + y, buf[y]); };
			cache_reuse();
			cache_init();
			for (y = 0; y < 512; y++) {
				if (cache_read_byte(256 + y) != buf[y]) {
					Serial1.print("failed at sec/addr: ");
					Serial1.print(x, DEC);
					Serial1.print(" ");
					Serial1.println(y, DEC);
					for (;;);
				}
			}

		}
	}
#endif

	// Quick simple SRAM test
	{ 
		uint8_t buf[32], x;

		Serial1.print("SRAM test: ");
		// read straddling memory
		mem_read_block(0x1FFF8, 16, buf);
		// write out first 8 bytes to start of memory to check that stradle doesn't jump back
		mem_write_block(0, 8, buf);
		// modify
		for (x = 0; x < 16; x++) { buf[x] = ~buf[x]; }
		// write
		mem_write_block(0x1FFF8, 16, buf);
		// read back (buf[0..15] has the modified data)
		mem_read_block(0x1FFF8, 16, buf+16);
		// check stradle
		for (x = 0; x < 16; x++) {
			if (buf[x] != buf[x + 16]) {
				Serial1.println("FAILED STRADLE");
				for (;;);
			}
		}
		// check start (note this data is original)
		mem_read_block(0, 8, buf+16);
		for (x = 0; x < 8; x++) {
			if (buf[x] != (~buf[x + 16] & 0xFF)) {
				Serial1.println("FAILED ZERO");
				for (;;);
			}
		}
		Serial1.println("PASSED");
	}

	// default bring up into programming mode
	prog_mode();
}

void loop(void)
{
	platform_step();
#if defined(CACHE_STATS)
	static uint32_t cache_timer = millis();
	if (cache_timer + 1000 < millis()) {
		cache_timer = millis() - cache_timer;
		Serial.print("Elapsed: ");
		Serial.print(cache_timer, DEC);
		Serial.print(" ms, Cpu cycles: ");
		Serial.print(cpu_cycles, DEC);
		Serial.print(", Cpu micros: ");
		Serial.print(cpu_micros, DEC);
		Serial.print(", display micros: ");
		Serial.print(display_micros, DEC);
		Serial.print(", Cache Hit: ");
		Serial.print(cache_trace_hit, DEC);
		Serial.print(", Cache Miss: ");
		Serial.println(cache_trace_miss, DEC);
		display_micros = cpu_micros = cpu_cycles = cache_trace_hit = cache_trace_miss = 0;
		cache_timer = millis();
	}
#endif
}
