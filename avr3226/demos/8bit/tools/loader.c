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

// write to serial with delays to not overflow serial
void write_ser(uint8_t *buf, uint32_t len)
{
    while (len) {
        write(fd, &buf[0], 1);
        usleep(1000000/(10*230400));
        ++buf;
        --len;
    }
}

int upload(char *fname, uint32_t addr)
{
}

int download(char *fname, uint32_t addr, uint32_t len)
{
}

// loader /dev/tty${SERIAL} cmd [params]
int main(int argc, char **argv)
{
    uint32_t addr, size;
    uint8_t b;
    int r;

    if (argc < 3) {
        printf("loader /dev/tty${SERIAL} cmd [params]\n");
        return -1;
    }

    fd = open(argv[1], O_RDWR);
    if (fd < 0) {
        printf("Could not open %s\n", argv[1]);
        return 0;
    }
    set_interface_attribs(B230400);

    // enter prog mode
    b = 0x80;
    write_ser(&b, 1);

    r = 0;
    if (!strcmp(argv[2], "upload")) { // upload addr fname
        sscanf(argv[3], "%"SCNx32, &addr);
        r = upload(argv[4], addr);
    } else if (!strcmp(argv[2], "download")) { // download addr size fname
        sscanf(argv[3], "%"SCNx32, &addr);
        sscanf(argv[4], "%"SCNx32, &size);
        r = download(argv[5], addr, size);
    } else {
        printf("Invalid command %s\n", argv[3]);
    }
    printf("exit code: %d\n", r);
    return r;
}
