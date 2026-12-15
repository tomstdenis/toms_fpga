#if !defined(RISCV_HOST_H) && defined(ENABLE)
#define RISCV_HOST_H

#ifdef RISCV_PLATFORM_BASE

// 0x00 - Serial out
// 0x01 - Serial in (blocking)
// 0x02 - poll Serial in
// 0x03 - refresh the display
// 0x04 - move cursor x
// 0x05 - move cursor y

#if defined(HOSTPC)
#include <ncurses.h>
#include <unistd.h>

uint8_t read_platform(cache_addr_t addr)
{
	switch (addr) {
		case 0x01: // read serial in (wait if not avail)
			if ((kbd_fifo_rptr&1023) != (kbd_fifo_wptr&1023)) {
				int ch = kbd_fifo[kbd_fifo_rptr++ & 1023];
				addch(ch);
				refresh();
				return ch;
			} else {
				return 0;
			}
		case 0x02: // return non-zero if char avail
			if ((kbd_fifo_rptr&1023) != (kbd_fifo_wptr&1023)) {
				return 1;
			} else {
				return 0;
			}
	}
	return 0xFF;
}

void write_platform(cache_addr_t addr, uint8_t val)
{
	int x, y;
	switch (addr) {
		case 0x00: // write serial out
			addch(val);
			break;
		case 0x03: // refresh()
			refresh();
			break;
		case 0x04: // move x
			getyx(stdscr, y, x);
			move(y, val);
			break;
		case 0x05: // move y
			getyx(stdscr, y, x);
			move(val, x);
			break;
	}
}

#else

// 0x00 - Serial out
// 0x01 - Serial in (blocking)
// 0x02 - poll Serial in
// 0x03 - refresh the display
// 0x04 - move cursor x
// 0x05 - move cursor y

uint8_t riscv_cursor_x=0, riscv_cursor_y=0,riscv_display_init=0;

void riscv_setcursor(void)
{
	Serial1.print("\x1b[");
	Serial1.print(riscv_cursor_x + 1, DEC);
	Serial1.print(";");
	Serial1.print(riscv_cursor_y + 1, DEC);
	Serial1.print("H");
}

uint8_t read_platform(cache_addr_t addr)
{
	switch (addr) {
		case 0x01: // read serial in (wait if not avail)
			return Serial.read();
		case 0x02: // return non-zero if char avail
			return Serial.available() ? 1 : 0;
		case 0x04: return riscv_cursor_x;
		case 0x05: return riscv_cursor_y;
	}
	return 0xFF;
}

void write_platform(cache_addr_t addr, uint8_t val)
{
	if (!riscv_display_init) {
		riscv_display_init = 1;
		Serial1.print("\x1b[250l\x1b[7l\x1b[251h\x1b[0m\x1b[H\x1b[2JRISC-V IS ALIVE\n");
	}
	switch (addr) {
		case 0x00: // write serial out
			Serial1.write(val);
			break;
		case 0x04:
			riscv_cursor_x = val;
			riscv_setcursor();
			break;
		case 0x05:
			riscv_cursor_y = val;
			riscv_setcursor();
			break;

	}
}

#endif

#endif

#endif