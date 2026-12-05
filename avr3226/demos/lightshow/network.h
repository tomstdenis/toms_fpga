/*
Small frame network code --

This small bit of code is for providing simple point to point communications
between a host and a controller over a serial like link.  It uses a variable sized
payload upto a fixed allocated limit, 8-bit addressing, 8-bit packet type, and CRC8's.
The small frame size is meant to work well with those HC-12 devices which have a 16 byte
FIFO (bursts longer than 16 bytes can result in dropped bytes).

The protocol uses a non-streaming algorithm where at most the host sends one packet
at a time while waiting for an ack.  This is meant to enforce the small FIFO limit.
It also means that if net_send_frame() worked then your packet definitely made it 
to the other side.

When you call net_recv_frame() if it returns 0 then the 'cmd' byte is the packet command.
Values above NET_CMD_STATUS can be application defined.

Since the net_send_frame() routine automatically looks for an ACK (for commands below 0x80), the
application really only has to call net_recv_frame() to get the response payload if any back
from the application.

If you expect the device app to reply to each frame you send it, then you can use "turbo commands"
which are cmd bytes with the 7th bit set (0x80).  When you net_send_frame() these it won't expect an
ACK back.

You should never transmit two frames in a row back to back if you're using an HC-12.

*/

#ifndef NETWORK_H
#define NETWORK_H

// support functions y'all gotta provide
int net_read_available(void);           // return 1 if available, 0 otherwise
int net_read_byte(void);                // read byte (-1 on error)
int net_write_byte(const int x);        // write a byte (-1 on error)
unsigned long net_millis(void);         // millisecond counter

// network code

// standard command bytes
enum {
    NET_CMD_ACK=0,                    // all packets are ack'ed unless they're an ACK
    NET_CMD_NAK,                      // NAK because the packet is not valid
    NET_CMD_PING,                     // ping packet 
    NET_CMD_STATUS,                   // device specific "status" reply
    // commands after this are app specific
};

#define NET_SYNC_VALUE     0x55
#define NET_ADDR_BROADCAST 0xFF

// Resizable payload, for HC-12's you want to keep NET_PAYLOAD_SZ + 5 <= 16 for reliable comms 
#ifndef NET_PAYLOAD_SZ
#define NET_PAYLOAD_SZ 8
#endif

struct net_frame {
    uint8_t
        sync,
        src_addr,
        dst_addr,
        cmd,                        // command to write (app fills this in)
        paylen,                     // length of payload (1..NET_PAYLOAD_SZ in len), app fills this in
        hdrcrc8,
        payload[NET_PAYLOAD_SZ],    // payload contents
        paycrc8;
};

// address of this device
uint8_t net_addr;

uint8_t net_compute_crc8(uint8_t *p, uint8_t len)
{
    uint8_t crc = 0;

    /* Process everything except crc8 */
    for (uint8_t i = 0; i < len; i++) {
        crc ^= p[i];

        for (uint8_t bit = 0; bit < 8; bit++) {
            if (crc & 0x80) {
                crc = (crc << 1) ^ 0x07;
            } else {
                crc <<= 1;
            }
        }
    }

    return crc;
}

uint8_t net_compute_hdr_crc8(struct net_frame *f)
{
    uint8_t *p = (uint8_t *)f;
    return net_compute_crc8(p, 5);
}

uint8_t net_compute_payload_crc8(struct net_frame *f)
{
    return net_compute_crc8(f->payload, f->paylen);
}

int net_recv_frame(struct net_frame *f, unsigned long timeout);

// send a frame
int net_send_frame(struct net_frame *f, uint8_t dst_addr, unsigned long timeout)
{
    uint8_t *p, x;
    struct net_frame tf;

    // clamp payload length
    if (f->paylen == 0 || f->paylen > NET_PAYLOAD_SZ) {
        return -1;
    }

    f->sync     = NET_SYNC_VALUE;
    f->src_addr = net_addr;
    f->dst_addr = dst_addr;
    f->hdrcrc8  = net_compute_hdr_crc8(f);
    f->paycrc8  = net_compute_payload_crc8(f);

    // transmit header + crc8
    p = (uint8_t *)f;
    for (x = 0; x < 6; x++) {
        if (net_write_byte(p[x]) < 0) {
            return -1;
        }
    }

    // transmit payload
    p = (uint8_t *)&f->payload[0];
    for (x = 0; x < f->paylen; x++) {
        if (net_write_byte(p[x]) < 0) {
            return -1;
        }
    }

    // transmit payload crc8
    if (net_write_byte(f->paycrc8) < 0) {
        return -1;
    }

    // if the cmd doesn't have the 7th bit set AND if it's not ACK/NAK or broadcast we expect an ACK
    if (f->cmd < 0x80 && dst_addr != NET_ADDR_BROADCAST && f->cmd > NET_CMD_NAK) {
        // we should get an ack back
        tf.paylen = f->paylen;
		if (net_recv_frame(&tf, timeout) == 0) {
			if (tf.cmd == NET_CMD_ACK && tf.paylen == f->paylen && !memcmp(tf.payload, f->payload, f->paylen)) {
#ifdef NET_DEBUG
				printf("DEBUG: send() got ACK back\n");
#endif            
				return 0;
			} else {
#ifdef NET_DEBUG
				printf("DEBUG: send() got %02x back\n", tf.cmd);
#endif            
				return -1;
			}
		}
#ifdef NET_DEBUG
    printf("DEBUG: send() timed out waiting on ACK\n");
#endif            
        return -1;
    }
    return 0;
}

int net_send_ack(struct net_frame *f)
{
    struct net_frame tf = *f;  
    tf.cmd = NET_CMD_ACK;
    return net_send_frame(&tf, tf.src_addr, 0);
}

int net_send_nak(struct net_frame *f)
{
    struct net_frame tf = *f;
    tf.cmd = NET_CMD_NAK;
    return net_send_frame(&tf, tf.src_addr, 0);
}

// receive a frame (no timeout/retry), 0 on ok
int net_recv_frame_immediate(struct net_frame *f)
{
    uint8_t *p, x;
    int ch;

    // if nothing available return early
    if (net_read_available() != 1) {
        return -1;
    }

    p = (uint8_t *)f;

    // read sync byte
    if (net_read_byte() != NET_SYNC_VALUE) {
#ifdef NET_DEBUG
    printf("DEBUG: did not read sync byte\n");
#endif            
        return -1;
    }
    p[0] = NET_SYNC_VALUE;

    // read header + crc8, return if timed out
    for (x = 1; x < 6; x++) {
        ch = net_read_byte();
        if (ch < 0) {
#ifdef NET_DEBUG
    printf("DEBUG: read byte is below 0, ch == %d\n", ch);
#endif            
            return ch;
        }
        p[x] = ch;
    }

    // verify header CRC
    if (net_compute_hdr_crc8(f) != f->hdrcrc8) {
#ifdef NET_DEBUG
    printf("DEBUG: header CRC8 failed to compare\n");
#endif            
        return -1;
    }

    // clamp payload length
    if (f->paylen == 0 || f->paylen > NET_PAYLOAD_SZ) {
#ifdef NET_DEBUG
    printf("DEBUG: payload length is invalid\n");
#endif            
        // read payload/crc8 but don't store to sync stream
        // this allows devices with less memory to be on the same
        // network 
        if (f->paylen) {
            for (x = 0; x < f->paylen; x++) {
                if (net_read_byte() < 0) {
                    return -1;
                }
            }
            net_read_byte(); // crc8
        }
        return -1;
    }

    // read payload
    p = (uint8_t *)&f->payload[0];
    for (x = 0; x < f->paylen; x++) {
        ch = net_read_byte();
        if (ch < 0) {
#ifdef NET_DEBUG
    printf("DEBUG: read byte is below 0, ch == %d\n", ch);
#endif            
            return ch;
        }
        p[x] = ch;
    }

    // read CRC8
    ch = net_read_byte();
    if (ch < 0) {
#ifdef NET_DEBUG
printf("DEBUG: read byte is below 0, ch == %d\n", ch);
#endif            
        return ch;
    }
    f->paycrc8 = ch;

    // verify CRC8
    if (net_compute_payload_crc8(f) != f->paycrc8) {
#ifdef NET_DEBUG
    printf("DEBUG: CRC check failed got %02x exp %02x\n", f->paycrc8, net_compute_payload_crc8(f));
#endif            
        return -1;
    } else {
        // skip if not to us (or broadcast)
        if (f->dst_addr != NET_ADDR_BROADCAST && f->dst_addr != net_addr) {
    #ifdef NET_DEBUG
        printf("DEBUG: Packet is not a broadcast or addressed to us: %02x\n", f->dst_addr);
    #endif            
            return -1;
        }

        if (f->cmd > NET_CMD_NAK && f->cmd < 0x80 && net_addr == f->dst_addr) {
            // only ACK commands that aren't ACK/NAK or turbo commands, and addressed to us specifically
            net_send_ack(f);
        }
    }
#ifdef NET_DEBUG
    printf("DEBUG: received packet correctly\n");
#endif            
    return 0;
}

// try to receive a frame within timeout ms (0 == indefinitely)
int net_recv_frame(struct net_frame *f, unsigned long timeout)
{
	unsigned long tgt_ms;
	tgt_ms = net_millis() + timeout;
	
	do {
		if (net_recv_frame_immediate(f) == 0) {
			return 0;
		}
	} while (timeout == 0 || (net_millis() < tgt_ms));
	return -1;
}

#endif