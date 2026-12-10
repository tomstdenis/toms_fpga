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
    tty.c_cc[VTIME] = 1;

    if (tcsetattr(fd, TCSANOW, &tty) != 0) return -1;
    return 0;
}

// write to serial with delays to not overflow serial
void write_ser(uint8_t *buf, uint32_t len)
{
    while (len) {
        write(fd, &buf[0], 1);
        usleep(10000000/230400);
        ++buf;
        --len;
    }
}

int upload(char *fname, uint32_t addr)
{
    uint8_t buf[32];
    uint16_t len, plen;
    FILE *f;

    f = fopen(fname, "rb");
    if (!f) {
        printf("Could not open file %s to read\n", fname);
        return -1;
    }
    fseek(f, 0, SEEK_END);
    len = ftell(f);
    fseek(f, 0, SEEK_SET);

    buf[0] = 0xC0; // send EEPROM_WRITE command
    write_ser(buf, 1);
    write_ser((uint8_t*)&addr, 4);
    write_ser((uint8_t*)&len, 2);

    while (len) {
        if (len > 32) {
            plen = 32;
        } else {
            plen = len;
        }
        fread(buf, 1, plen, f);
        write_ser(buf, plen);
        usleep(10 * 1000UL); // wait for eeprom to finish to not overdo the serial port
        len -= plen;
    }
    fclose(f);

    if (read(fd, buf, 1) != 1 || buf[0] != 0xC0) {
        printf("Did not receive acknowledgement or correct byte back...\n");
        return -1;
    }

    return 0;
}

int download(char *fname, uint32_t addr, uint32_t len)
{
    uint8_t buf[32];
    uint16_t plen;
    FILE *f;

    f = fopen(fname, "wb");
    if (!f) {
        printf("Could not open file %s to read\n", fname);
        return -1;
    }

    buf[0] = 0xC1; // send EEPROM_READ command
    write_ser(buf, 1);
    write_ser((uint8_t*)&addr, 4);
    write_ser((uint8_t*)&len, 2);

    while (len) {
        if (len > 32) {
            plen = 32;
        } else {
            plen = len;
        }
        if (read(fd, buf, plen) != plen) {
            printf("Could not read EEPROM buffer\n");
            fclose(f);
            return -1;
        }
        fwrite(buf, 1, plen, f);
        len -= plen;
    }
    fclose(f);

    if (read(fd, buf, 1) != 1 || buf[0] != 0xC1) {
        printf("Did not receive acknowledgement or correct byte (%02x) back...\n", buf[0]);
        return -1;
    }

    return 0;
}

void enter_prog_mode(void)
{
    uint8_t b;
    // enter prog mode
    b = 0x80;
    write_ser(&b, 1);

    // empty input
    while (read(fd, &b, 1) == 1);
}

void autotype(char *fname)
{
    FILE *f;
    uint8_t b;

    f = fopen(fname, "rb");
    while (f && fread(&b, 1, 1, f) == 1) {
        write(fd, &b, 1);
        usleep(250 * 1000UL);
    }
    fclose(f);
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

    r = 0;
    if (!strcmp(argv[2], "upload")) { // upload addr fname
        sscanf(argv[3], "%"SCNx32, &addr);
        enter_prog_mode();
        r = upload(argv[4], addr);
    } else if (!strcmp(argv[2], "download")) { // download addr size fname
        sscanf(argv[3], "%"SCNx32, &addr);
        sscanf(argv[4], "%"SCNx32, &size);
        enter_prog_mode();
        r = download(argv[5], addr, size);
    } else if (!strcmp(argv[2], "mon")) { // reset system
        enter_prog_mode();
    } else if (!strcmp(argv[2], "reset")) { // reset system
        enter_prog_mode();
        b = 0x1B; // ESC
        write_ser(&b, 1);
    } else if (!strcmp(argv[2], "autotype")) { // auto type text slowly...
        autotype(argv[3]);
    } else {
        printf("Invalid command %s\n", argv[3]);
    }
    printf("exit code: %d\n", r);
    return r;
}
