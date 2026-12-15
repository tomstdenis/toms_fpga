#if !defined(APPLE1_PIA_BASE_H) && defined(ENABLE)
#define APPLE1_PIA_BASE_H

#ifdef APPLE1_PIA_BASE

// The PIA as used by Apple 1

#if defined(TRACE) && defined(HOSTPC)
#include <stdio.h>
#define LOG printf
#else
#define LOG(...)
#endif

#ifdef HOSTPC
#include <stdio.h>
#include <ctype.h>
#include <ncurses.h>

uint8_t read_apple1_pia(cache_addr_t addr)
{
    int ch;
    switch (addr) {
        case 0x10: // KBD (Keyboard Data)
	        if ((kbd_fifo_rptr&1023) != (kbd_fifo_wptr&1023)) {
		        int ch = kbd_fifo[kbd_fifo_rptr++ & 1023];

                // Apple 1 expects CR (\r), ncurses usually returns \n for Enter
                if (ch == '\n' || ch == '\r') ch = '\r';

                // The Apple 1 KBD register returns ASCII with bit 7 high
                return (uint8_t)(toupper(ch) | 0x80);
            }
            return 0;        // no key
            
        case 0x11: // KBDCR (Control Register / Status)
	        if ((kbd_fifo_rptr&1023) != (kbd_fifo_wptr&1023)) {
                return 0x80;
            }
            return 0x00;     // No key pressed
    }
    return 0;
}

void write_apple1_pia(cache_addr_t addr, uint8_t data)
{
    switch (addr) {
        case 0x12: // DSP (Display Data)
            data &= 0x7F; // Apple 1 uses 7-bit ASCII
            if (data == '\r') {
                addch('\n');
            } else if (data != '\n') { // apple1 apps seem to send \r or \r\n either way let's just map both to a single \n
                addch(data);
            }
            refresh(); // Ensure the character appears on screen
            break;
    }
}

#else

uint8_t read_apple1_pia(cache_addr_t addr)
{
    int ch;
    switch (addr) {
        case 0x10: // KBD (Keyboard Data)
			if (avr_kbd_ready() == 0) return 0;
            ch = avr_kbd_read();
            
            // Apple 1 expects CR (\r), ncurses usually returns \n for Enter
            if (ch == '\n' || ch == '\r') ch = '\r';

            // The Apple 1 KBD register returns ASCII with bit 7 high
            return (uint8_t)(toupper(ch) | 0x80);
            
        case 0x11: // KBDCR (Control Register / Status)
			if (avr_kbd_ready() == 1) return 0x80;
			return 0x00;
    }
    return 0;
}

void write_apple1_pia(cache_addr_t addr, uint8_t data)
{
    switch (addr) {
        case 0x12: // DSP (Display Data)
            data &= 0x7F; // Apple 1 uses 7-bit ASCII
            if (data == '\r') {
                Serial1.write('\n');
            } else if (data != '\n') { // apple1 apps seem to send \r or \r\n either way let's just map both to a single \n
                Serial1.write(data);
            }
            break;
    }
}

#endif

#endif

#endif