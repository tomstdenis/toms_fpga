#if !defined(APPLE2_KBD_H) && defined(ENABLE)
#define APPLE2_KBD_H

#ifdef APPLE2_KBD_BASE

// Language Card bank switching flags
uint8_t apple2_kbd_langcard_last_access = 0xF;	// which latch was accessed last
uint8_t apple2_kbd_langcard_write_enabled = 0;	// are writes to D000.FFFF valid?

// The KBD as used by Apple 2
extern uint16_t apple2_textmode_addr;
extern uint8_t apple2_textmode, apple2_mixedmode;

#if defined(TRACE) && defined(HOSTPC)
#include <stdio.h>
#define LOG printf
#else
#define LOG(...)
#endif

// handle accessing latch addr (e.g. $8x), with write enabled or read enable
void apple2_langcard_latch_access(uint8_t addr, uint8_t wr_en)
{
	// the latches are aliased so this reduces them to the truth
	uint8_t filtered = (addr & 3) | (addr & 8);
	//Serial.print("lc latch: addr="); Serial.println(addr, HEX);

	if (wr_en) {
		// writes disable write mode
		apple2_kbd_langcard_last_access = 0xF;
	}
	apple2_kbd_langcard_write_enabled = 0;

	// invalidate cache
	cache_invalidate();

	// delete all lang card related bank mappings
	mem_remap(0xD000, 0xDFFF, 0, 0);
	mem_remap(0xE000, 0xFFFF, 0, 0);

	// remap based on addr
	switch (addr & 3) {
		case 0: // READ=RAM, WRITE=OFF
			// 0xD000 bounces depending on bit 4 of addr
			mem_remap(0xD000, 0xDFFF, (addr & 8) ? LC_D000_BANK1_BUF : LC_D000_BANK2_BUF, 0);
			// 0xE000 bank is constant
			mem_remap(0xE000, 0xFFFF, LC_E000_BANK_BUF, 0);
			break;
		case 2: // READ=ROM, WRITE=OFF
			// we already unmapped the banks
			break;
		case 1: // READ=ROM, WRITE=ON (if read twice)
			// 0xD000 bounces depending on bit 4 of addr
			mem_remap(0xD000, 0xDFFF, 0xD000, (addr & 8) ? LC_D000_BANK1_BUF : LC_D000_BANK2_BUF);
			// 0xE000 bank is constant
			mem_remap(0xE000, 0xFFFF, 0xE000, LC_E000_BANK_BUF);
			if (apple2_kbd_langcard_last_access == filtered) {
				apple2_kbd_langcard_write_enabled = 1;
			}
			break;
		case 3: // READ=RAM, WRITE=ON (if read twice)
			// 0xD000 bounces depending on bit 4 of addr
			mem_remap(0xD000, 0xDFFF, (addr & 8) ? LC_D000_BANK1_BUF : LC_D000_BANK2_BUF, (addr & 8) ? LC_D000_BANK1_BUF : LC_D000_BANK2_BUF);
			// 0xE000 bank is constant
			mem_remap(0xE000, 0xFFFF, LC_E000_BANK_BUF, LC_E000_BANK_BUF);
			if (apple2_kbd_langcard_last_access == filtered) {
				apple2_kbd_langcard_write_enabled = 1;
			}
			break;
	}

	apple2_kbd_langcard_last_access = wr_en ? 0xF : filtered;
	/*	
	* **`0` (`$C080` / `$C088`)**: Read from **RAM**, writes **off** (write-protected).
	* **`2` (`$C082` / `$C08A`)**: Read from **ROM**, writes **off** (write-protected).
	* **`1` (`$C081` / `$C089`)**: Read from **ROM**, and a **2nd consecutive read** turns **on** writes to the RAM backing `$D000–$FFFF`.
	* **`3` (`$C083` / `$C08B`)**: Read from **RAM**, and a **2nd consecutive read** turns **on** writes to the RAM backing `$D000–$FFFF`.
	*/

}

#ifdef HOSTPC
#include <ncurses.h>
#include <stdio.h>
#include <ctype.h>

static uint8_t kbd_latch = 0x00; // Stores (ASCII | 0x80)

// Call this in your main loop once per frame
void update_host_input() {
	if (!(kbd_latch & 0x80) && (kbd_fifo_rptr&1023) != (kbd_fifo_wptr&1023)) {
		int ch = kbd_fifo[kbd_fifo_rptr++ & 1023];

        if (ch == '\n' || ch == '\r') ch = 0x0D; // CR
        else if (ch == KEY_F(1)) ch = 3; // BREAK 
        else if (ch == KEY_F(2)) ch = 2; // WARM START
        else if (ch == KEY_F(3)) { platform_reset(); ch = ' '; }
        else if (ch == KEY_F(4)) { apple2_dsk_switch(sd_card_cur_disk = (sd_card_cur_disk + 1) % sd_card_no_disks); ch = ' '; }
		else if (ch == KEY_LEFT)  ch = 0x08;
		else if (ch == KEY_RIGHT) ch = 0x15;
		else if (ch == KEY_UP)    ch = 0x0B;
		else if (ch == KEY_DOWN ) ch = 0x0A;
		else if (ch == KEY_BACKSPACE) ch = 0x08;
        else ch = toupper(ch);
        kbd_latch = ch | 0x80; // Set high bit (Strobe)
    }
}

uint8_t read_apple2_kbd(cache_addr_t addr) {
	update_host_input();
	addr &= 0xFF;
	// reads from video latches
	if (addr >= 0x50 && addr <= 0x55) {
		mem_read_byte(APPLE2_KBD_BASE + addr);
	}
    switch (addr) { // Masking for 0xC0xx
        case 0x00: 
            return kbd_latch; // Bit 7 stays high until $C010 accessed
        case 0x10: 
            kbd_latch &= 0x7F; // Clear Bit 7 (The "Strobe")
            return 0x00;       // Data returned doesn't matter much
		case 0x30: // SPK
			return 0xFF;
		case 0x50: apple2_textmode = 0; apple2_display_dirty = 1; break; //TEXTOFF
		case 0x51: apple2_textmode = 1; apple2_display_dirty = 1; break; //TEXTON
		case 0x52: apple2_mixedmode = 0; apple2_display_dirty = 1; break; //MIXEDOFF
		case 0x53: apple2_mixedmode = 1; apple2_display_dirty = 1; break; //MIXEDON
		case 0x54: apple2_textmode_addr = 0x400; apple2_display_dirty = 1; break;
		case 0x55: apple2_textmode_addr = 0x800; apple2_display_dirty = 1; break;
		default:
			// language card latches
			if (addr >= 0x80 && addr <= 0x8F) {
				apple2_langcard_latch_access(addr, 0);
				return 0;
			}
    }
#if defined(HOSTPC) && defined(TRACE)
	fprintf(logfile, "LATCH: Unhandled read at $%x\n", addr); return 0;
#endif
    return 0;
}

void write_apple2_kbd(cache_addr_t addr, uint8_t data)
{
	addr &= 0xFF;
	// writes to video latches
	if (addr >= 0x50 && addr <= 0x55) {
		mem_write_byte(APPLE2_KBD_BASE + addr, data);
	}
    switch (addr) {
		// strobe signal
        case 0x10:
			kbd_latch &= 0x7F; // clear bit 7 of the strobe
            break;
		case 0x50: apple2_textmode = 0; break; //TEXTOFF
		case 0x51: apple2_textmode = 1; break; //TEXTON
		case 0x52: apple2_mixedmode = 0; break; //MIXEDOFF
		case 0x53: apple2_mixedmode = 1; break; //MIXEDON
		case 0x54: apple2_textmode_addr = 0x400; break;
		case 0x55: apple2_textmode_addr = 0x800; break;
		default:
			// language card latches
			if (addr >= 0x80 && addr <= 0x8F) {
				apple2_langcard_latch_access(addr, 1);
				return;
			}
    }
#if defined(HOSTPC) && defined(TRACE)
	fprintf(logfile, "LATCH: Unhandled write of #$%x at $%x\n", data, addr);
#endif
}

#else

static uint8_t kbd_latch = 0x00; // Stores (ASCII | 0x80)

void update_host_input() {
	if (avr_kbd_ready()) {
		int ch = avr_kbd_read();
		if (ch == 0x12) { cpu_reset(); cache_init(); } // ^R
		if (ch == '\n' || ch == '\r') ch = 0x0D; // CR
		else ch = toupper(ch);
		kbd_latch = ch | 0x80; // Set high bit (Strobe)
	}
}

uint8_t read_apple2_kbd(cache_addr_t addr) {
	addr &= 0xFF;
	update_host_input();
    switch (addr) { // Masking for 0xC0xx
        case 0x00: 
            return kbd_latch; // Bit 7 stays high until $C010 accessed
        case 0x10: 
            kbd_latch &= 0x7F; // Clear Bit 7 (The "Strobe")
            return 0x00;       // Data returned doesn't matter much
		case 0x30: // SPK
			return 0xFF;
		case 0x50: apple2_textmode = 0; apple2_display_dirty = 1; break; //TEXTOFF
		case 0x51: apple2_textmode = 1; apple2_display_dirty = 1; break; //TEXTON
		case 0x52: apple2_mixedmode = 0; apple2_display_dirty = 1; break; //MIXEDOFF
		case 0x53: apple2_mixedmode = 1; apple2_display_dirty = 1; break; //MIXEDON
		case 0x54: apple2_textmode_addr = 0x400; apple2_display_dirty = 1; break;
		case 0x55: apple2_textmode_addr = 0x800; apple2_display_dirty = 1; break;
		default:
			// language card latches
			if (addr >= 0x80 && addr <= 0x8F) {
				apple2_langcard_latch_access(addr, 0);
				return 0;
			}
    }
    return 0;
}

void write_apple2_kbd(cache_addr_t addr, uint8_t data)
{
	addr &= 0xFF;
	switch (addr) {
		// strobe signal
        case 0x10:
			kbd_latch &= 0x7F; // clear bit 7 of the strobe
            break;
		case 0x50: apple2_textmode = 0; break; //TEXTOFF
		case 0x51: apple2_textmode = 1; break; //TEXTON
		case 0x52: apple2_mixedmode = 0; break; //MIXEDOFF
		case 0x53: apple2_mixedmode = 1; break; //MIXEDON
		case 0x54: apple2_textmode_addr = 0x400; break;
		case 0x55: apple2_textmode_addr = 0x800; break;
		default:
			// language card latches
			if (addr >= 0x80 && addr <= 0x8F) {
				apple2_langcard_latch_access(addr, 1);
				return;
			}
    }
}

#endif

#endif

#endif