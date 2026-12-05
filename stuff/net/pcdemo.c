#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <termios.h>
#include <inttypes.h>
#include <sys/time.h>

// include network code
//#define NET_DEBUG
#define NET_PAYLOAD_SZ 64
#include "network.src"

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

void random_payload(struct net_frame *f)
{
    uint8_t x;
    for (x = 0; x < f->paylen; x++) {
        f->payload[x] = rand() & 255;
    }
}

// we're running as the host side of things
void run_host(void)
{
    struct net_frame f;
    uint32_t x;

    fd = open("/dev/ttyUSB0", O_RDWR);
    if (fd < 0) {
        printf("Could not open ttyUSB0\n");
        return;
    }
    set_interface_attribs(B9600);

    printf("Host ready.\n");

    // run test/demo
//goto pingrun;
        // #1. send a ping to device 0x01
        memset(&f, 0, sizeof f);
        f.paylen = 8;
        random_payload(&f);
        f.cmd = NET_CMD_PING;
        printf("#1. HOST: net_send_frame(PING) == %d\n", net_send_frame(&f, 0x01, 500));
        print_frame("HOST: Sending ping: ", &f);

        // #2. send a ping but the other side should wait and we expect a failure
        random_payload(&f);
        f.cmd = NET_CMD_PING;
        printf("#2. HOST: net_send_frame(PING) (expect timeout) == %d\n", net_send_frame(&f, 0x01, 500));
        print_frame("HOST: Sending ping: ", &f);

        // we should get an ACK (the command timed out above)
        while (net_recv_frame(&f, 100) < 0);
        print_frame("HOST: Received ack: ", &f);

        // #3. Send a broadcast
        random_payload(&f);
        f.cmd = 0x12; // random app command 
        printf("#3. HOST: net_send_frame(bcast) == %d\n", net_send_frame(&f, NET_ADDR_BROADCAST, 500));
        print_frame("HOST: Sending bcast: ", &f);
        
        usleep(30000); // wait for frame to be sent since we're not waiting on an ACK

        // #4. Send a turbo command
        random_payload(&f);
        f.cmd = 0x87; // turbo command
        printf("#4. HOST: net_send_frame(turbo) == %d\n", net_send_frame(&f, 0x01, 500));
        print_frame("HOST: Sending turbo: ", &f);

        if (net_recv_frame(&f, 500) == 0 && f.cmd == 0x88) {
			print_frame("HOST: Received turbo command reply: ", &f);
		} else {
			printf("HOST: Did not receive turbo reply...\n");
			return;
		}
        
        // #5. Send 100 pings back to back
        for (x = 0; x < 100; x++) {
			uint64_t t;
			int y;
			random_payload(&f);
			f.payload[0] = x;
			f.cmd = NET_CMD_PING;
			t = net_millis();
			printf("#5. HOST: net_send_frame(PING #%d) == %d, ", x, y = net_send_frame(&f, 0x01, 500));
			printf("%u ms\n", (unsigned)(net_millis() - t));
			//usleep(50000); // 50ms wait
			
			if (y < 0) {
				printf("HOST: sending ping failed...\n");
				return;
			}
		}
		
		// #6. Send 10,000 pings with less output...
pingrun:		
		int fails = 0;
        for (x = 0; x < 10000; x++) {
			int y;
            f.paylen     = 2 + (rand() % (NET_PAYLOAD_SZ-2)); // random length payload... at least 2 bytes
			random_payload(&f);
			f.payload[0] = x;
			f.payload[1] = x >> 8;
			f.cmd        = NET_CMD_PING;
			y = net_send_frame(&f, 0x01, 500);
			if (y < 0 || (f.payload[0] != (x & 255)) || (f.payload[1] != (x >> 8))) {
				print_frame("HOST: sending ping failed...", &f);
				++fails;
			}
			printf("#6. Ping %5u / 10000 (last size=%2d, failed=%5d)\r", x+1, f.paylen, fails); fflush(stdout);
		}
		printf("\n");
		
		
}

// we're running as device side of things
void run_device(void)
{
    struct net_frame f;
    uint32_t x;
    
    net_addr = 0x01; // we're a device
    fd = open("/dev/ttyUSB1", O_RDWR);
    if (fd < 0) {
        printf("Could not open ttyUSB1\n");
        return;
    }
    set_interface_attribs(B9600);

    printf("Device ready.\n");
//goto pingrun;

    // run test/demo
        // #1. we should get a ping first
        if (net_recv_frame(&f, 500) == 0) {
            print_frame("#1. DEV: Got ping packet: ", &f);
        } else {
            print_frame("#1. DEV: did not receive ping: ", &f);
            return;
        }

        // #2. next we wait before receiving the next frame to trigger a timeout
        sleep(4);
        if (net_recv_frame(&f, 500) == 0) {
            print_frame("#2. DEV: Got ping packet: ", &f);
        } else {
            print_frame("#2. DEV: did not receive ping: ", &f);
            return;
        }

        // #3. Receive broadcast
        if (net_recv_frame(&f, 500) == 0) {
            print_frame("#3. DEV: Got bcast packet: ", &f);
        } else {
            print_frame("#3. DEV: did not receive bcast: ", &f);
            return;
        }

        // #4. Should be turbo code
        if (net_recv_frame(&f, 500) == 0 && f.cmd == 0x87) {
            print_frame("#4. DEV: Got turbo command packet: ", &f);
            // reply, in this case we just echo back
            f.cmd = 0x88;
            net_send_frame(&f, f.src_addr, 500);
        } else {
            print_frame("#4. DEV: did not receive turbo: ", &f);
            return;
        }

        // #5. 100 pings please
        for (x = 0; x < 100; x++) {
			if (net_recv_frame(&f, 500) == 0 && f.payload[0] == x) {
				print_frame("#5. DEV: Got ping packet: ", &f);
			} else {
				print_frame("#5. DEV: did not receive valid ping: ", &f);
				printf("#5. DEV: expected a packet numbered: %02x\n", x);
				return;
			}
		}

pingrun:
        // #6. 10000 pings please
        for (x = 0; x < 10000; x++) {
			int y;
			if (!((y = net_recv_frame(&f, 500)) == 0 && f.payload[0] == (x&255) && f.payload[1] == (x>>8))) {
				print_frame("#6. DEV: did not receive valid ping: ", &f);
				printf("#6. DEV: expected a packet numbered: %02x\n", x);
				if (!y) {
					// we received a correct ping it's just out of order?
					x = f.payload[0] | ((uint16_t)f.payload[1] << 8);
				}
			}
		}
}

int main(void)
{
    if (fork()) {
        uint64_t t = net_millis();
        run_host();
        printf("Took %lu ms to run host side of demo\n", (unsigned long)(net_millis() - t));
        printf("HOST: done.\n");
        sleep(1);
    } else {
        run_device();
        printf("DEV: done.\n");
        sleep(1);
    }
    return 0;
}
