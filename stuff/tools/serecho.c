#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <termios.h>
#include <inttypes.h>
#include <sys/time.h>

// pcdemo net code
int fd;

static int set_interface_attribs(int speed)
{
    struct termios tty;
    if (tcgetattr(fd, &tty) != 0) return -1;

    // cfmakeraw sets the terminal to a state where bytes are
    // passed exactly as received: no echo, no translations, no signals.
    cfmakeraw(&tty);

    // Set baud rate
    cfsetospeed(&tty, speed);
    cfsetispeed(&tty, speed);

    // 8-bit chars, enable receiver, ignore modem control lines
    tty.c_cflag &= ~CSIZE & ~HUPCL;
    tty.c_cflag |= CS8 | CREAD | CLOCAL;

    // Setup timing: non-blocking read with 0.5s timeout
    tty.c_cc[VMIN]  = 0;
    tty.c_cc[VTIME] = 10;

    if (tcsetattr(fd, TCSANOW, &tty) != 0) return -1;
    return 0;
}

int main(int argc, char **argv)
{
    uint32_t baud;
    uint8_t ch;

    fd = open(argv[1], O_RDWR);
    if (fd < 0) {
        printf("Could not open %s\n", argv[1]);
        return 0;
    }
    sscanf(argv[2], "%u", &baud);
    set_interface_attribs(B9600); // doesn't matter for CDC devices

    for (;;) {
	int x =fgetc(stdin);
	if (x < 0) return 0;
	ch = x;
        write(fd, &ch, 1);
        usleep(1000000/(10*baud));
    }
}
