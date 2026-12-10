#if !defined(DISPLAY_H) && defined(ENABLE)
#define DISPLAY_H

uint32_t display_micros;

void display_init(void)
{
#ifdef BOARD_APPLE2
	display_apple2_init();
#endif
}

void display_draw(void)
{
#ifdef BOARD_APPLE2
	display_apple2_draw();
#endif
}

#endif