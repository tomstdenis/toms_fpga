// handle upto 64 byte packets
#define NET_PAYLOAD_SZ 64

#include "network.h"
#include "memory.h"
#include "ws2812pb0.h"

// our hc-12 network addr
#define OUR_NET_ADDR 0x01

// EEPROM CS pin
#define EEPROM_PIN 13 // PC3

// LEDs
#define LEDS    300
#define LED_MAX 4

#define SHOW_CMD_BLAST       0x00       // blast out the indicated frame (arg1 == 0 or 1, arg2 == 0 (load) / 1 (use existing buffer))

// sequence size (8 bytes per entry)
#define SEQ_SZ 8

#define NET_CMD_WRITE_EEPROM 0x80       // [3 + buf_sz] packet: write a paylen-3 block to the 24-bit address at the start of the payload.  Must return with what was read from eeprom to verify
#define NET_CMD_READ_EEPROM  0x81       // [3 + 1] packet: read from the 24-bit address at the start of the packet of the length stored in the next byte respond with 3 + data as response
#define NET_CMD_RESUME       0x20       // switch back to show mode
#define NET_CMD_RESET        0x21       // reset the show and resume 

// support functions y'all gotta provide
int net_read_byte(void)                 // read byte (-1 on error)
{
  uint32_t tgt = (uint32_t)millis() + 10;   // wait upto 10ms to read a serial byte
  while (millis() < tgt) {
    if (Serial.available()) {
      return Serial.read();
    }
  }
  return -1;
}

int net_write_byte(const int x)         // write a byte (-1 on error)
{
  return Serial.write((uint8_t)x);
}

unsigned long net_millis(void)          // millisecond counter
{
  return millis();
}

static uint8_t progmode = 0;
static struct net_frame nf;
static uint8_t led_data[2][LEDS * 3];

// which frame and sequence point are we on
static uint16_t prog_frame;
static uint16_t prog_sequence;
static struct {
  uint8_t
    cmd,
    arg1,
    arg2,
    frame_lo,
    frame_hi,
    seqnext_lo,
    seqnext_hi,
    delay_ms;
} seq_data;

void reset_show(void)
{
  progmode = prog_frame = prog_sequence = 0;
  memset(led_data, 0, sizeof led_data);
  memset(&seq_data, 0, sizeof seq_data);
}

void setup() {
  // init EEPROM CS pin to output and high (idle)
  pinMode(EEPROM_PIN, OUTPUT);
  digitalWrite(EEPROM_PIN, HIGH);

  // init the WS2812b library on pin PB0
  setup_Ws2812Pb0();

  // init networking
  Serial.begin(9600);
  net_addr = OUR_NET_ADDR;

  // setup show
  reset_show();
}

// sanity the frame to prevent overloads
void sanity_frame(uint8_t i)
{
  uint16_t x;
  for (x = 0; x < (LEDS * 3); x++) {
    if (led_data[i][x] > LED_MAX) {
      led_data[i][x] = LED_MAX;
    }
  }
}

void load_frame(uint8_t i, uint16_t frame) {
  // cap to 127 frames
  if (frame > 127) {
    frame = 127;
  }

  // address in eeprom
  uint32_t addr = (uint32_t)frame * (LEDS * 3);

  eeprom_read(EEPROM_PIN, addr, &led_data[i][0], LEDS * 3);
  sanity_frame(i);
}

void load_sequence(uint16_t seq)
{
  // cap to 1023 sequence entries
  if (seq > 1023) {
    seq = 1023;
  }
  uint32_t addr = (128UL * LEDS * 3) + (uint32_t)seq * sizeof(seq_data);
  eeprom_read(EEPROM_PIN, addr, (uint8_t *)&seq_data, sizeof seq_data);
}

void handle_programming(void)
{
  uint32_t addr;
  uint8_t len;
  uint8_t tmpbuf[NET_PAYLOAD_SZ];

  if (net_recv_frame(&nf, 100) == 0) {
    switch (nf.cmd) {
      case NET_CMD_RESET:
        reset_show();
        break;
      case NET_CMD_RESUME:
        progmode = 0;
        break;
      case NET_CMD_WRITE_EEPROM:
        // read the addr/len from the payload
        addr = nf.payload[0];
        addr = (addr << 8) | nf.payload[1];
        addr = (addr << 16) | nf.payload[2];
        len  = nf.paylen - 3;

        // compare it first
        eeprom_read(EEPROM_PIN, addr, tmpbuf, len);
        if (memcmp(tmpbuf, &nf.payload[3], len)) {
          // they differ so write and read back
          eeprom_write(EEPROM_PIN, addr, &nf.payload[3], len);
          eeprom_read(EEPROM_PIN, addr, tmpbuf, len);
        }

        // send back the read data
        net_send_frame(&nf, nf.src_addr, 100);
        break;
      case NET_CMD_READ_EEPROM:
        // read the addr/len from the payload
        addr = nf.payload[0];
        addr = (addr << 8) | nf.payload[1];
        addr = (addr << 16) | nf.payload[2];
        len  = nf.payload[3];

        // sanity check len <= NET_PAYLOAD_SZ - 3
        if (len > (NET_PAYLOAD_SZ - 3)) {
          len = NET_PAYLOAD_SZ - 3;
        }

        // read into nf
        eeprom_read(EEPROM_PIN, addr, &nf.payload[3], len);

        // send back
        net_send_frame(&nf, nf.src_addr, 100);
        break;
      default:
        break;
    }
  }
}

void handle_show(void)
{
  uint32_t tgt;

  // fetch the sequence
  load_sequence(prog_sequence);

  // handle it
  switch (seq_data.cmd) {
    case SHOW_CMD_BLAST: // blast out the indicated frame (arg1 == 0 or 1, arg2 == 0 (load) / 1 (use existing buffer))
      seq_data.arg1 &= 1;
      if (seq_data.arg2 == 1) {
        // load into buffer arg1
        load_frame(seq_data.arg1, ((uint16_t)seq_data.frame_hi << 8) | seq_data.frame_lo);
      }
      blastWs2812Pb0(led_data[seq_data.arg1]);
      break;
    default:
      break;
  }

  // move to next sequence point 
  if (seq_data.seqnext_hi == 0xFF && seq_data.seqnext_lo == 0xFF) {
    // default is just move forward one step
    prog_sequence = (prog_sequence + 1) & 1023;
  } else {
    // move to the requested one
    prog_sequence = (((uint16_t)seq_data.seqnext_hi << 8) | seq_data.seqnext_lo) & 1023;
  }

  // delay before next
  tgt = (uint32_t)millis() + 50 + (seq_data.delay_ms * 5);
  while (millis() < tgt) {
    if (net_recv_frame(&nf, 20) == 0) {
      progmode = 1;
    }
  }
}

void loop() {
  if (progmode) {
    handle_programming();
  } else {
    handle_show();
  }
}
