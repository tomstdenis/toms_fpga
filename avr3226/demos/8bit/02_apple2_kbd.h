#if !defined(APPLE2_KBD_H) && defined(ENABLE)
#define APPLE2_KBD_H

#ifdef APPLE2_KBD_BASE

// The KBD as used by Apple 2
extern uint16_t apple2_textmode_addr;
extern uint8_t apple2_textmode, apple2_mixedmode;

#if defined(TRACE) && defined(HOSTPC)
#include <stdio.h>
#define LOG printf
#else
#define LOG(...)
#endif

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
        else if (ch == KEY_F(3)) cpu_int(CPU_SIG_RESET);
        else ch = toupper(ch);
        kbd_latch = ch | 0x80; // Set high bit (Strobe)
    }
}

uint8_t read_apple2_kbd(uint16_t addr) {
	update_host_input();
	// reads from video latches
	if (addr >= 0x50 && addr <= 0x55) {
		mem_read_byte(APPLE2_KBD_BASE + addr);
	}
    switch (addr & 0xFF) { // Masking for 0xC0xx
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
		default: fprintf(logfile, "LATCH: Unhandled read at $%x\n", addr); return 0;
    }
    return 0;
}

void write_apple2_kbd(uint16_t addr, uint8_t data)
{
	// writes to video latches
	if (addr >= 0x50 && addr <= 0x55) {
		mem_write_byte(APPLE2_KBD_BASE + addr, data);
	}
    switch (addr & 0xFF) {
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
		default: fprintf(logfile, "LATCH: Unhandled write of #$%x at $%x\n", data, addr);
    }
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

uint8_t read_apple2_kbd(uint16_t addr) {
	update_host_input();
    switch (addr & 0xFF) { // Masking for 0xC0xx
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
    }
    return 0;
}

void write_apple2_kbd(uint16_t addr, uint8_t data)
{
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
    }
}

#endif

#endif

#endif