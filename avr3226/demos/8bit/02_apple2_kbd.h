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

// Language Card & AUX memory latches
uint8_t apple2_kbd_langcard_last_access = 0xF;	// which latch was accessed last
uint8_t apple2_kbd_langcard_write_enabled = 0;	// are writes to D000.FFFF valid?
uint8_t apple2_kbd_lc_bank_latch = 0x03;		// remembers last $C08x latch selector

uint8_t apple2_aux_ramrd = 0;					// 0 = main ($C002), 1 = aux ($C003)
uint8_t apple2_aux_ramwrt = 0;					// 0 = main ($C004), 1 = aux ($C005)
uint8_t apple2_aux_altzp = 0;					// 0 = main ZP/LC ($C008), 1 = aux ZP/LC ($C009)

// Save/restore $0000-$00FF ZP in internal RAM and remap $0100-$01FF stack in SRAM
static void apple2_altzp_sync(uint8_t old_altzp, uint8_t new_altzp)
{
	if (old_altzp == new_altzp) {
		return;
	}
	uint32_t old_base = old_altzp ? AUX_MEM_BUF : 0x0000UL;
	uint32_t new_base = new_altzp ? AUX_MEM_BUF : 0x0000UL;

	// Only 256 bytes in cpu6502_zero_page ($0000..$00FF)
	mem_write_block(old_base, 0x0100, cpu6502_zero_page);
	mem_read_block(new_base, 0x0100, cpu6502_zero_page);

	// Remap stack page $0100..$01FF directly in SRAM
	mem_remap(0x0100, 0x01FF, new_base + 0x0100UL, new_base + 0x0100UL);
}

// Rebuild all active RAM/AUX/LC mappings from current latch state
void apple2_rebuild_mem_maps(void)
{
	uint32_t stk_main_aux = apple2_aux_altzp ? (AUX_MEM_BUF + 0x0100UL) : 0x0100UL;
	uint32_t rd_main_aux  = apple2_aux_ramrd  ? (AUX_MEM_BUF + 0x0200UL) : 0x0200UL;
	uint32_t wr_main_aux  = apple2_aux_ramwrt ? (AUX_MEM_BUF + 0x0200UL) : 0x0200UL;

	uint32_t d000_ram = apple2_aux_altzp
		? ((apple2_kbd_lc_bank_latch & 8) ? AUX_LC_D000_BANK1_BUF : AUX_LC_D000_BANK2_BUF)
		: ((apple2_kbd_lc_bank_latch & 8) ? LC_D000_BANK1_BUF : LC_D000_BANK2_BUF);

	uint32_t e000_ram = apple2_aux_altzp ? AUX_LC_E000_BANK_BUF : LC_E000_BANK_BUF;
	uint32_t wr_d000  = apple2_kbd_langcard_write_enabled ? d000_ram : 0;
	uint32_t wr_e000  = apple2_kbd_langcard_write_enabled ? e000_ram : 0;

	cache_invalidate();

	// Stack page $0100..$01FF follows ALTZP
	mem_remap(0x0100, 0x01FF, stk_main_aux, stk_main_aux);

	// Base $0200..$BFFF mapping (RAMRD / RAMWRT)
	mem_remap(0x0200, 0xBFFF, rd_main_aux, wr_main_aux);

	// Clear $D000..$FFFF before applying $C08x + ALTZP state
	mem_remap(0xD000, 0xDFFF, 0, 0);
	mem_remap(0xE000, 0xFFFF, 0, 0);

	switch (apple2_kbd_lc_bank_latch & 3) {
		case 0: // READ=RAM, WRITE=OFF
			mem_remap(0xD000, 0xDFFF, d000_ram, 0);
			mem_remap(0xE000, 0xFFFF, e000_ram, 0);
			break;
		case 2: // READ=ROM, WRITE=OFF
			// leave unmapped so ROM is read and writes are ignored
			break;
		case 1: // READ=ROM, WRITE=ON (when write_enabled)
			mem_remap(0xD000, 0xDFFF, 0xD000, wr_d000);
			mem_remap(0xE000, 0xFFFF, 0xE000, wr_e000);
			break;
		case 3: // READ=RAM, WRITE=ON (when write_enabled)
			mem_remap(0xD000, 0xDFFF, d000_ram, wr_d000);
			mem_remap(0xE000, 0xFFFF, e000_ram, wr_e000);
			break;
	}
}

// Handle accessing LC latch addr ($80..$8F)
void apple2_langcard_latch_access(uint8_t addr, uint8_t wr_en)
{
	uint8_t filtered = (addr & 3) | (addr & 8);

	if (wr_en) {
		apple2_kbd_langcard_last_access = 0xF;
		apple2_kbd_langcard_write_enabled = 0;
	} else {
		uint8_t mode = addr & 3;
		if (mode == 1 || mode == 3) {
			if (apple2_kbd_langcard_last_access == filtered) {
				apple2_kbd_langcard_write_enabled = 1;
			}
		} else {
			apple2_kbd_langcard_write_enabled = 0;
		}
		apple2_kbd_langcard_last_access = filtered;
	}

	apple2_kbd_lc_bank_latch = addr;
	apple2_rebuild_mem_maps();
}

// Handle $C002..$C009 AUX memory switches
void apple2_aux_latch_access(uint8_t addr)
{
	uint8_t prev_altzp = apple2_aux_altzp;

	switch (addr & 0xFF) {
		case 0x02: apple2_aux_ramrd = 0; break; // RAMRD OFF (main)
		case 0x03: apple2_aux_ramrd = 1; break; // RAMRD ON  (aux)
		case 0x04: apple2_aux_ramwrt = 0; break; // RAMWRT OFF (main)
		case 0x05: apple2_aux_ramwrt = 1; break; // RAMWRT ON  (aux)
		case 0x08: apple2_aux_altzp = 0; break; // ALTZP OFF (main ZP/stack/LC)
		case 0x09: apple2_aux_altzp = 1; break; // ALTZP ON  (aux ZP/stack/LC)
		default: return;
	}

	apple2_altzp_sync(prev_altzp, apple2_aux_altzp);
	apple2_rebuild_mem_maps();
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
		case 0x02:
		case 0x03:
		case 0x04:
		case 0x05:
		case 0x08:
		case 0x09:
			apple2_aux_latch_access(addr);
			return 0; // (or break; in write_apple2_kbd)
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
	if (!(kbd_latch & 0x80) && avr_kbd_ready()) {
		uint8_t ch = avr_kbd_read();
		if (ch >= 32) {
			ch = toupper(ch);
		}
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