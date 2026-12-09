#if !defined(PLATFORM_H) && defined(ENABLE)
#define PLATFORM_H

#ifdef TRACE
#ifdef HOSTPC
#include <ncurses.h>
#endif
#endif

static uint16_t cycles = 0;

#ifdef HOSTPC
uint32_t platform_cycles = 0;
#endif

void platform_init()
{
	mem_init();
	flash_init();
	cache_init();
	display_init();
	cpu_init();

	// TODO: platform specific init here
}

#ifdef HOSTPC
// keyboard fifo
#include <ncurses.h>
#include <stdio.h>
#include <ctype.h>

int kbd_fifo[1024];
unsigned kbd_fifo_wptr, kbd_fifo_rptr;
#endif

void platform_step()
{
#ifdef HOSTPC
	++platform_cycles;
	// handle keyboard
    int ch = getch();
    if (ch != ERR) {
		if (((kbd_fifo_wptr + 1) & 1023) != (kbd_fifo_rptr & 1023)) {
			kbd_fifo[kbd_fifo_wptr++ & 1023] = ch;
		}
	}
#else
	avr_kbd_update();
#endif

#ifdef TRACE
#ifdef HOSTPC
	fprintf(stderr, "TRACE: ");
#endif
	cache_trace();
#endif

	// TODO: platform specific step here
	if (cycles++ == TICKS_PER_FPS) {
		uint32_t m = micros();
		cache_flush(); // flush the cache so SPI snoopers can see the video memory
		display_draw();
		display_micros += micros() - m;
		cycles = 0;
	}

	// Step the CPU
	uint32_t m = micros();
	cpu_step(32); // run 32 opcodes at a go
	cpu_micros += micros() - m;

#ifdef TRACE
#ifdef HOSTPC
	fprintf(stderr, "\n");
	refresh();
#endif
#endif
}


#endif