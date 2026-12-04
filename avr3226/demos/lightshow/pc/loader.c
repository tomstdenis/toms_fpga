#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <termios.h>
#include <inttypes.h>
#include <sys/time.h>

#define NET_CMD_VERSION      0x80       // reply with 1 byte paylen containing APP_VERSION
#define NET_CMD_WRITE_EEPROM 0x81       // [3 + buf_sz] packet: write a paylen-3 block to the 24-bit address at the start of the payload.  Must return with what was read from eeprom to verify
#define NET_CMD_READ_EEPROM  0x82       // [3 + 1] packet: read from the 24-bit address at the start of the packet of the length stored in the next byte respond with 3 + data as response
#define NET_CMD_RESUME       0x20       // switch back to show mode
#define NET_CMD_RESET        0x21       // reset the show and resume 

// include network code
//#define NET_DEBUG
#define NET_PAYLOAD_SZ 64
#include "../network.h"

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

int net_read_byte(void)                // read byte (-1 on error)
{
    unsigned char b;
    if (read(fd, &b, 1) == 1) {
        return b;
    } else {
        return -1;
    }
}

int net_write_byte(const int x)        // write a byte (-1 on error)
{
    unsigned char b = x;
    if (write(fd, &b, 1) == 1){ 
        return 0;
    } else {
        return -1;
    }
}

uint64_t millis_cnt = 0;
unsigned long net_millis(void)         // millisecond counter
{
    struct timeval tv;
    uint64_t ms;

    gettimeofday(&tv, NULL);
    ms = (tv.tv_sec * 1000ULL) + (tv.tv_usec / 1000UL);
    if (millis_cnt == 0) {
        millis_cnt = ms;
        return 0;
    }
    return ms - millis_cnt;
}

void print_frame(char *msg, struct net_frame *f)
{
    uint8_t x;
    printf("%sframe: sync=%02x src_addr=%02x dst_addr=%02x cmd=%02x paylen=%02x hdrcrc8=%02x payload=[",
        msg, f->sync, f->src_addr, f->dst_addr, f->cmd, f->paylen, f->hdrcrc8);
    for (x = 0; x < f->paylen; x++) {
        printf("%02x", f->payload[x]);
        if (x < (f->paylen-1)) {
            printf(" ");
        }
    }
    printf("] paycrc8=%02x\n", f->paycrc8);
}

static int interrupt(unsigned net_dst, unsigned cmd)
{
    struct net_frame f;
    int tries = 0;

    // send pings until we get a response
    memset(&f, 0, sizeof f);
    f.paylen = 1;
    f.cmd = cmd;

    printf("Pinging client 0x%02x", net_dst);
    while (tries < 100) {
        printf("."); fflush(stdout);
        if (net_send_frame(&f, net_dst, 100) == 0) {
            printf("\nReceived PING ack.\n");
            return 0;
        }
        ++tries;
    }
    return -1;
}

static int send_eeprom(unsigned net_dst, uint32_t addr, const unsigned char *buf, unsigned len)
{
    struct net_frame f;
    int tries;
    unsigned x;
    
    memset(&f, 0, sizeof f);
    f.cmd = NET_CMD_WRITE_EEPROM;
    while (len) {
        // cap to network payload max
        unsigned plen = len;
        tries = 0;
        if (len > (NET_PAYLOAD_SZ - 3)) {
            plen = NET_PAYLOAD_SZ - 3;
        }

        f.paylen     = 3 + plen;
        f.payload[0] = (addr >> 16);
        f.payload[1] = (addr >> 8) & 0xFF;
        f.payload[2] = addr & 0xFF;
        memcpy(&f.payload[3], buf, plen);
        printf("Writing to EEPROM address 0x%x", addr);
        while (tries < 10) {
            printf("."); fflush(stdout);
            if (net_send_frame(&f, net_dst, 100) == 0) {
                struct net_frame af;
                // try to receive ack
                if (net_recv_frame(&af, 100) == 0) {
                    printf("\nDone\n");
                }
            }
            ++tries;
        }
        if (tries == 10) {
            printf("Failed\n");
            return -1;
        }

        len -= plen;
        buf += plen;
        addr += plen;
    }
}

static int read_eeprom(unsigned net_dst, uint32_t addr, unsigned char *buf, unsigned len)
{   
    struct net_frame f;
    int tries;
    unsigned x;
    
    memset(&f, 0, sizeof f);
    f.cmd = NET_CMD_READ_EEPROM;
    while (len) {
        // cap to network payload max
        unsigned plen = len;
        tries = 0;
        if (len > (NET_PAYLOAD_SZ - 3)) {
            plen = NET_PAYLOAD_SZ - 3;
        }

        f.paylen     = 4;
        f.payload[0] = (addr >> 16);
        f.payload[1] = (addr >> 8) & 0xFF;
        f.payload[2] = addr & 0xFF;
        f.payload[3] = plen;
        printf("Reading EEPROM address 0x%x", addr);
        while (tries < 10) {
            printf("."); fflush(stdout);
            if (net_send_frame(&f, net_dst, 100) == 0) {
                struct net_frame af;
                // try to receive ack
                if (net_recv_frame(&af, 100) == 0) {
                    memcpy(buf, &f.payload[3], plen);
                    printf("\nDone\n");
                }
            }
            ++tries;
        }
        if (tries == 10) {
            printf("Failed\n");
            return -1;
        }

        len -= plen;
        buf += plen;
        addr += plen;
    }
}

// loader /dev/tty${SERIAL} client_addr 
int main(int argc, char **argv)
{
    fd = open("/dev/ttyUSB1", O_RDWR);
    if (fd < 0) {
        printf("Could not open ttyUSB1\n");
        return 0;
    }
    set_interface_attribs(B9600);
}
