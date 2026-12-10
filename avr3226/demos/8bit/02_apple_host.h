#if !defined(APPLE_HOST_H) && defined(ENABLE)
#define APPLE_HOST_H

#ifdef APPLE_PLATFORM_BASE

uint8_t read_platform(uint16_t addr)
{
	// dummy data now...
	return 0xFF;
}

void write_platform(uint16_t addr, uint8_t val)
{
	if (addr == 0) { // only respond to one byte address
		switch (val) {
			case 0x00:  // trigger a reset
				cpu_reset();
				break;
			case 0x01:  // jump to apple2 monitor
#ifdef  BOARD_APPLE2
				cpu_jump(0xFF69);
#elif defined(BOARD_APPLE1)
				cpu_jump(0xFF00);
#endif
				break;
		}
	}
}

#endif

#endif