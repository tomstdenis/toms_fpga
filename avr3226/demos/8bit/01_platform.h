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
FILE *logfile;

// keyboard fifo
#include <ncurses.h>
#include <stdio.h>
#include <ctype.h>

int kbd_fifo[1024];
unsigned kbd_fifo_wptr, kbd_fifo_rptr;
#endif

void platform_reset(void)
{
	cache_init();
	mem_init_remaps();
#ifdef BOARD_APPLE2
	apple2_kbd_langcard_last_access = 0xF;	// which latch was accessed last
	apple2_kbd_langcard_write_enabled = 0;	// are writes to D000.FFFF valid?
#endif
	display_init();
	cpu_init();
}

void platform_init()
{
	// TODO: platform specific init here
#ifdef HOSTPC
	logfile = fopen("/tmp/emu.log", "w");
#endif

	mem_init();
	flash_init();
	cache_init();
	display_init();
	cpu_init();
#ifdef BOARD_APPLE2
	sd_init_card();
	if (sd_card_active) {
		apple2_dsk_switch(0);
	}
#endif
}

void platform_step()
{
#ifdef HOSTPC
	++platform_cycles;
	// handle keyboard
    int ch = getch();
    while (ch != ERR) {
		if (ch == KEY_F(3)) {
			platform_reset();
			kbd_fifo_wptr = kbd_fifo_rptr = 0;
		} else if (((kbd_fifo_wptr + 1) & 1023) != (kbd_fifo_rptr & 1023)) {
			kbd_fifo[kbd_fifo_wptr++ & 1023] = ch;
		}
		ch = getch();
	}
#else
	avr_kbd_update();
#endif

#ifdef TRACE
#ifdef HOSTPC
	fprintf(logfile, "TRACE: ");
#endif
	cache_trace();
#endif

	// TODO: platform specific step here
#ifdef BOARD_APPLE2
	if (++cycles > TICKS_PER_FPS && apple2_display_dirty) {
#ifdef BENCHMARK
		uint32_t m = micros();
#endif
		cache_video_flush(); // flush the cache so SPI snoopers can see the video memory
		display_draw();
#ifdef BENCHMARK
		display_micros += micros() - m;
#endif
		cycles = 0;
	}
#else	
	if (cycles++ == TICKS_PER_FPS) {
#ifdef BENCHMARK
		uint32_t m = micros();
#endif
		cache_flush(); // flush the cache so SPI snoopers can see the video memory
		display_draw();
#ifdef BENCHMARK
		display_micros += micros() - m;
#endif
		cycles = 0;
	}
#endif

	// Step the CPU
#ifdef BENCHMARK
	uint32_t m = micros();
#endif
	cpu_step(32); // run 32 opcodes at a go
#ifdef BENCHMARK
	cpu_micros += micros() - m;
#endif
}


#endif