#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <termios.h>
#include <inttypes.h>
#include <sys/time.h>

static unsigned LEDS;
static unsigned dev_ver;
#define LED_MAX              32

#define NET_CMD_VERSION      0x80       // reply with 1 byte paylen containing APP_VERSION
#define NET_CMD_WRITE_EEPROM 0x81       // [3 + buf_sz] packet: write a paylen-3 block to the 24-bit address at the start of the payload.  Must return with what was read from eeprom to verify
#define NET_CMD_READ_EEPROM  0x82       // [3 + 1] packet: read from the 24-bit address at the start of the packet of the length stored in the next byte respond with 3 + data as response
#define NET_CMD_RESUME       0x20       // switch back to show mode
#define NET_CMD_RESET        0x21       // reset the show and resume
#define NET_CMD_OFF          0x22       // turn LEDs off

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

int net_read_available(void)
{
    return 1;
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
    f.cmd    = cmd;

    printf("Sending command 0x%02x to client 0x%02x", cmd, net_dst);
    while (tries < 200) {
        printf("."); fflush(stdout);
        if (net_send_frame(&f, net_dst, 10) == 0) {
            printf("\nReceived ack %02x.\n", f.cmd);
            return 0;
        }
        ++tries;
    }
    printf("\nFailed to send command.\n");
    return -1;
}

static int read_version(unsigned net_dst)
{
    struct net_frame f;
    int tries = 0;

    // send version query
    memset(&f, 0, sizeof f);
    f.paylen = 1;
    f.cmd    = NET_CMD_VERSION;

    printf("Querying version from client 0x%02x", net_dst);
    while (tries < 10) {
        printf("."); fflush(stdout);
        if (net_send_frame(&f, net_dst, 10) == 0) {
            // parse reply
            if (net_recv_frame(&f, 100) == 0) {
                dev_ver = f.payload[0];
                LEDS    = ((uint16_t)f.payload[1] << 8) | f.payload[2];
                printf("\nVersion 0x%02x, LEDS = %u\n", dev_ver, LEDS);
                return 0;
            }
        }
        ++tries;
    }
    return -1;
}

static int write_eeprom(unsigned net_dst, uint32_t addr, const unsigned char *buf, unsigned len)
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
        if (plen > (NET_PAYLOAD_SZ - 3)) {
            plen = NET_PAYLOAD_SZ - 3;
        }

        f.paylen     = 3 + plen;
        f.payload[0] = (addr >> 16) & 0xFF;
        f.payload[1] = (addr >> 8) & 0xFF;
        f.payload[2] = addr & 0xFF;
        memcpy(&f.payload[3], buf, plen);
        printf("Writing %u bytes to EEPROM address 0x%x", plen, addr);
        while (tries < 10) {
            printf("."); fflush(stdout);
            if (net_send_frame(&f, net_dst, 100) == 0) {
                struct net_frame af;
                memset(&af, 0, sizeof af);
                // try to receive ack
                if (net_recv_frame(&af, 100) == 0) {
                    // compare contents
                    if ((af.paylen != (plen + 3)) || memcmp(&af.payload[3], buf, plen)) {
                        printf("\nReadback contents (%d vs %d) failed\n", af.paylen, plen + 3);
                        return -1;
                    }
                    printf("Done\n");
                    break;
                }
            }
            ++tries;
        }
        if (tries == 10) {
            printf("Failed\n");
            return -1;
        }

        len  -= plen;
        buf  += plen;
        addr += plen;
    }
    return 0;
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
        if (plen > (NET_PAYLOAD_SZ - 3)) {
            plen = NET_PAYLOAD_SZ - 3;
        }

        f.paylen     = 4;
        f.payload[0] = (addr >> 16) & 0xFF;
        f.payload[1] = (addr >> 8) & 0xFF;
        f.payload[2] = addr & 0xFF;
        f.payload[3] = plen;
        printf("Reading %u bytes from EEPROM address 0x%x", plen, addr);
        while (tries < 10) {
            printf("."); fflush(stdout);
            if (net_send_frame(&f, net_dst, 100) == 0) {
                struct net_frame af;
                memset(&af, 0, sizeof af);
                // try to receive ack
                if (net_recv_frame(&af, 100) == 0 && af.cmd == NET_CMD_READ_EEPROM) {
                    memcpy(buf, &af.payload[3], plen);
                    printf("Done\n");
                    break;
                }
            }
            ++tries;
        }
        if (tries == 10) {
            printf("Failed\n");
            return -1;
        }

        len  -= plen;
        buf  += plen;
        addr += plen;
    }
    return 0;
}

// read a 300 line hex file of RGB and blast it out to the frame
// slot of a given index.
int write_frame(char *frame_file, unsigned net_dst, unsigned index)
{
    uint32_t x, data;
    uint8_t frame[LEDS * 3];
    FILE *f;

    // cap index
    if (index > 127) {
        index = 127;
    }

    f = fopen(frame_file, "r");
    if (!f) {
        printf("Could not open frame file: %s\n", frame_file);
        return -1;
    }

    // read data in hex RGB format and store in GRB format for the LED string
    for (x = 0; x < LEDS; x++) {
		char buf[512];
		memset(buf, 0, sizeof buf);
		fgets(buf, sizeof(buf)-1, f);
        sscanf(buf, "%"SCNx32, &data);
        frame[3*x+0] = (data >> 8) & 0xFF;
        frame[3*x+1] = (data >> 16) & 0xFF;
        frame[3*x+2] = data & 0xFF;
    }
    fclose(f);

    // cap it
    for (x = 0; x < 3 * LEDS; x++) {
		frame[x] /= (256 / LED_MAX);
    }

    // write it 
    return write_eeprom(net_dst, index * LEDS * 3, frame, LEDS * 3);
}

// read the formatted data from a frame slot and return it to a RGB hex file
int read_frame(char *frame_file, unsigned net_dst, unsigned index)
{
    uint32_t x, data;
    uint8_t frame[LEDS * 3];
    FILE *f;

    // cap index
    if (index > 127) {
        index = 127;
    }

    if (read_eeprom(net_dst, index * LEDS * 3, frame, LEDS * 3) < 0) {
        return -1;
    }

    f = fopen(frame_file, "w");
    if (!f) {
        printf("Could not open frame file to write: %s\n", frame_file);
        return -1;
    }

    for (x = 0; x < LEDS; x++) {
        data = ((uint32_t)frame[3*x+0] << 8) | ((uint32_t)frame[3*x+1] << 16) | frame[3*x+2];
        fprintf(f, "%08x\n", data);
    }
    fclose(f);
    return 0;
}

// write the entire 1024 64-bit hex word sequence to sequence memory
int write_sequence(char *seq_file, unsigned net_dst)
{
    int y;
    uint32_t x, data;
    uint8_t seq_data[2048 * 4];
    FILE *f;

    f = fopen(seq_file, "r");
    if (!f) {
        printf("Could not open sequence file: %s\n", seq_file);
        return -1;
    }

    // read sequence data in
    for (x = 0; x < 2048; x++) {
		char buf[512];
		memset(buf, 0, sizeof buf);
		fgets(buf, sizeof(buf)-1, f);
        sscanf(buf, "%"SCNx32, &data);
        for (y = 0; y < 4; y++) {
            seq_data[x * 4 + y] = (data >> 24) & 0xFF;
            data              <<= 8;
        }
    }
    fclose(f);

    // write it 
    return write_eeprom(net_dst, 128 * LEDS * 3, seq_data, 2048 * 4);
}

int read_sequence(char *seq_file, unsigned net_dst)
{
    int y;
    uint32_t x, data;
    uint8_t seq_data[2048 * 4];
    FILE *f;

    // read sequence
    if (read_eeprom(net_dst, 128 * LEDS * 3, seq_data, 2048 * 4) < 0) {
        return -1;
    }

    f = fopen(seq_file, "w");
    if (!f) {
        printf("Could not open sequence file: %s\n", seq_file);
        return -1;
    }

    // write out sequence memory
    for (x = 0; x < 2048; x++) {
        fprintf(f, "%02x%02x%02x%02x\n", seq_data[x * 4 + 0], seq_data[x * 4 + 1], seq_data[x * 4 + 2], seq_data[x * 4 + 3]);
    }
    fclose(f);
}

int backup(char *fname, unsigned net_dst)
{
    int y;
    uint8_t data[128 * 1024];
    FILE *f;

    // read eeprom entirely
    if (read_eeprom(net_dst, 0, data, 128 * 1024) < 0) {
        return -1;
    }

    f = fopen(fname, "wb");
    if (!f) {
        printf("Could not open backup file: %s\n", fname );
        return -1;
    }

    // write out backup
    fwrite(data, 1024, 128, f);
    fclose(f);
    return 0;
}

int restore(char *fname, unsigned net_dst)
{
    int y;
    uint8_t data[128 * 1024];
    FILE *f;

    f = fopen(fname, "rb");
    if (!f) {
        printf("Could not open backup file: %s\n", fname );
        return -1;
    }

    // read backup data
    fread(data, 1024, 128, f);
    fclose(f);

    // write backup data to eeprom
    if (write_eeprom(net_dst, 0, data, 128 * 1024) < 0) {
        return -1;
    }

    return 0;
}


// loader /dev/tty${SERIAL} client_addr cmd [params]
int main(int argc, char **argv)
{
    uint32_t net_dst, index;
    int r;

    if (argc < 4) {
        printf("loader /dev/tty${SERIAL} client_addr cmd [params]\n");
        return -1;
    }

    fd = open(argv[1], O_RDWR);
    if (fd < 0) {
        printf("Could not open %s\n", argv[1]);
        return 0;
    }
    set_interface_attribs(B9600);
    sscanf(argv[2], "0x%02x", &net_dst);

    // try to get into prog mode
    if (interrupt(net_dst, NET_CMD_PING) != 0) {
        return -1;
    }

    // query verison
    if (read_version(net_dst) != 0) {
        return -1;
    }

    r = 0;
    if (!strcmp(argv[3], "write_frame")) { // write_frame fname index
        sscanf(argv[5], "%"SCNx32, &index);
        r = write_frame(argv[4], net_dst, index);
    } else if (!strcmp(argv[3], "read_frame")) { // read_frame fname index
        sscanf(argv[5], "%"SCNx32, &index);
        r = read_frame(argv[4], net_dst, index);
    } else if (!strcmp(argv[3], "write_sequence")) { // write_sequence fname
        r = write_sequence(argv[4], net_dst);
    } else if (!strcmp(argv[3], "read_sequence")) { // read_sequence fname
        r = read_sequence(argv[4], net_dst);
    } else if (!strcmp(argv[3], "backup")) { // backup fname
        r = backup(argv[4], net_dst);
    } else if (!strcmp(argv[3], "restore")) { // restore fname
        r = restore(argv[4], net_dst);
    } else if (!strcmp(argv[3], "reset")) { // reset
        r = interrupt(net_dst, NET_CMD_RESET);
    } else if (!strcmp(argv[3], "resume")) { // resume
        r = interrupt(net_dst, NET_CMD_RESUME);
    } else if (!strcmp(argv[3], "off")) { // off
        r = interrupt(net_dst, NET_CMD_OFF);
    } else {
        printf("Invalid command %s\n", argv[3]);
    }
    printf("exit code: %d\n", r);
    return r;
}
