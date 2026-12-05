// APP version
#define APP_VERSION          0x01

// handle upto 64 byte packets (must define before including network.h)
#define NET_PAYLOAD_SZ       64

#include "network.h"
#include "memory.h"
#include "ws2812pb0.h"

// our hc-12 network addr (change per deployment ... probably do something local EEPROM like in the future)
#define OUR_NET_ADDR         0x01

// EEPROM CS pin
#define EEPROM_PIN           13 // PC3

// LEDs
#define LEDS                 300
#define LED_MAX              4

// Sequence configuration
#define SEQ_SZ               8          // sequence entry size
#define SEQ_REGS             8          // # of 16-bit registers
#define SEQ_STACK_MAX        8          // upto 8 stack entries

// Jump condition codes
#define SEQ_JCC_JMP          0x00       // uncoditional jump
#define SEQ_JCC_JNZ          0x01       // jump not zero
#define SEQ_JCC_JZ           0x02       // jump zero

// Sequence opcodes
#define SEQ_CMD_BLAST        0x00       // blast out the indicated frame indexed by arg1[0], using arg2[0] == 1 (load) / 0 (use existing buffer))
#define SEQ_CMD_ROTATE       0x01       // rotate framebuffer indexed by arg1[0] by {arg1[7], arg2[7:0]} (capped at 300) positions
#define SEQ_CMD_SHIFT        0x02       // shift frame buffer indexed by arg1[0] by {arg1[7], arg2[7:0]} (capped at 300) positions (inserts 0x00 bytes at start of array to fill missing positions)
#define SEQ_CMD_REG_LDI      0x03       // load reg indexed by arg1[2:0] with value 13-bit sign extended {arg2[7:0], arg1[7:3]}
#define SEQ_CMD_REG_ADD      0x04       // add to reg indexed by arg1[2:0], source is reg indexed by arg1[5:3] if arg1[7] is zero , otherwise unsigned operand is immediate in arg2
#define SEQ_CMD_REG_SUB      0x05       // sub from reg indexed by arg1[2:0], source is reg indexed by arg1[5:3] if arg1[7] is zero , otherwise unsigned operand is immediate in arg2
#define SEQ_CMD_REG_MUL      0x06       // mul into reg indexed by arg1[2:0], source is reg indexed by arg1[5:3] if arg1[7] is zero , otherwise unsigned operand is immediate in arg2
#define SEQ_CMD_REG_SHR      0x07       // shr reg indexed by arg1[2:0] by arg2[3:0] bits to the right
#define SEQ_CMD_REG_AND      0x08       // and into reg indexed by arg1[2:0], source is reg indexed by arg1[5:3] if arg1[7] is zero , otherwise unsigned operand is immediate in arg2
#define SEQ_CMD_REG_OR       0x09       // or into reg indexed by arg1[2:0], source is reg indexed by arg1[5:3] if arg1[7] is zero , otherwise unsigned operand is immediate in arg2
#define SEQ_CMD_REG_XOR      0x0A       // xor into reg indexed by arg1[2:0], source is reg indexed by arg1[5:3] if arg1[7] is zero , otherwise unsigned operand is immediate in arg2
#define SEQ_CMD_REG_NOT      0x0B       // not into reg indexed by arg1[2:0], source is reg indexed by arg1[5:3]
#define SEQ_CMD_REG_JCC      0x0C       // jump to seqnext_hi/lo is reg indexed by arg1[2:0] on condition specified by arg1[5:3].  Otherwise go to next sequence
#define SEQ_CMD_REG_LF       0x0D       // load LED frame from EEPROM using reg indexed by arg1[2:0] as the frame index (using bits [6:0] of the reg), into frame buffer selected by arg1[3]
#define SEQ_CMD_REG_LD_F     0x0E       // load from frame buffer using ... frame offset reg==arg1[2:0], frame buffer == arg1[3], dst reg = arg1[6:4]
#define SEQ_CMD_REG_ST_F     0x0F       // store to frame buffer using ... frame offset reg==arg1[2:0], frame buffer == arg1[3], src reg = arg1[6:4]
#define SEQ_CMD_QUANT        0x10       // shift bytes in frame buffer indexed by arg1[0] six bits to the right, store in opposing frame
#define SEQ_CMD_CALL         0x11       // call sequence point indexed by seqnext_hi/lo 
#define SEQ_CMD_RET          0x12       // return from prior call

// Network commands
#define NET_CMD_VERSION      0x80       // reply with 3 byte paylen containing APP_VERSION, hi8(LEDS), lo8(LEDS)
#define NET_CMD_WRITE_EEPROM 0x81       // [3 + buf_sz] packet: write a paylen-3 block to the 24-bit address at the start of the payload.  Must return with what was read from eeprom to verify
#define NET_CMD_READ_EEPROM  0x82       // [3 + 1] packet: read from the 24-bit address at the start of the packet of the length stored in the next byte respond with 3 + data as response
#define NET_CMD_RESUME       0x20       // switch back to show mode
#define NET_CMD_RESET        0x21       // reset the show and resume 

// support functions y'all gotta provide
int net_read_available(void)
{
  return Serial1.available() ? 1 : 0;
}

int net_read_byte(void)                 // read byte (-1 on error)
{
  uint32_t tgt = (uint32_t)millis() + 10;   // wait upto 10ms to read a serial byte
  while (millis() < tgt) {
    if (Serial1.available()) {
      return Serial1.read();
    }
  }
  return -1;
}

int net_write_byte(const int x)         // write a byte (-1 on error)
{
  return Serial1.write((uint8_t)x);
}

unsigned long net_millis(void)          // millisecond counter
{
  return millis();
}

// app state
static uint8_t progmode = 0;
static struct net_frame nf;

// LED data
static uint8_t led_data[2][LEDS * 3];

// sequence 
static uint16_t seq_idx;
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
static uint16_t seq_reg[SEQ_REGS];
static uint16_t seq_stack[SEQ_STACK_MAX];
static uint8_t  seq_sp;

void reset_show(void)
{
  progmode = seq_idx = seq_sp = 0;
  memset(led_data, 0, sizeof led_data);
  memset(&seq_data, 0, sizeof seq_data);
  memset(&seq_reg, 0, sizeof seq_reg);
  memset(&seq_stack, 0, sizeof seq_stack);
}

void setup() {
  // init EEPROM CS pin to output and high (idle)
  pinMode(EEPROM_PIN, OUTPUT);
  digitalWrite(EEPROM_PIN, HIGH);

  SPI.swap(1);
  SPI.begin();

  // init the WS2812b library on pin PB0
  setup_Ws2812Pb0();

  // init networking
  Serial1.begin(9600);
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
  static uint8_t tmpbuf[NET_PAYLOAD_SZ];

  if (net_recv_frame(&nf, 100) == 0) {
    switch (nf.cmd) {
      case NET_CMD_VERSION:
        // reply with version
        nf.payload[0] = APP_VERSION;
        nf.payload[1] = (LEDS >> 8) & 0xFF;
        nf.payload[2] = LEDS & 0xFF;
        nf.paylen     = 3;
        net_send_frame(&nf, nf.src_addr, 100);
        break;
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
        addr = (addr << 8) | nf.payload[2];
        len  = nf.paylen - 3;

        // compare it first
        eeprom_read(EEPROM_PIN, addr, tmpbuf, len);
        if (memcmp(tmpbuf, &nf.payload[3], len)) {
          // they differ so write and read back
          eeprom_write(EEPROM_PIN, addr, &nf.payload[3], len);
          memset(&nf.payload[3], 0, len);
          eeprom_read(EEPROM_PIN, addr, &nf.payload[3], len);
        }

        // send back the read data
        net_send_frame(&nf, nf.src_addr, 100);
        break;
      case NET_CMD_READ_EEPROM:
        // read the addr/len from the payload
        addr = nf.payload[0];
        addr = (addr << 8) | nf.payload[1];
        addr = (addr << 8) | nf.payload[2];
        len  = nf.payload[3];

        // sanity check len <= NET_PAYLOAD_SZ - 3
        if (len > (NET_PAYLOAD_SZ - 3)) {
          len = NET_PAYLOAD_SZ - 3;
        }

        // read into nf
        eeprom_read(EEPROM_PIN, addr, &nf.payload[3], len);

        // send back (updating paylen)
        nf.paylen = 3 + len;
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
  int need_jump = 1, need_delay = 1;

  // fetch the sequence
  load_sequence(seq_idx);

  // handle it
  switch (seq_data.cmd) {
    case SEQ_CMD_BLAST: // blast out the indicated frame (arg1 == 0 or 1, arg2 == 0 (load) / 1 (use existing buffer))
      seq_data.arg1 &= 1;
      if (seq_data.arg2 & 1) {
        // load into buffer arg1
        load_frame(seq_data.arg1, ((uint16_t)seq_data.frame_hi << 8) | seq_data.frame_lo);
      }
      blastWs2812Pb0(led_data[seq_data.arg1]);
      break;
    default:
      break;
  }

  // move to next sequence point (only if not otherwise handled)
  if (need_jump) {
    if (seq_data.seqnext_hi == 0xFF && seq_data.seqnext_lo == 0xFF) {
      // default is just move forward one step
      seq_idx = (seq_idx + 1) & 1023;
    } else {
      // move to the requested one
      seq_idx = (((uint16_t)seq_data.seqnext_hi << 8) | seq_data.seqnext_lo) & 1023;
    }
  }

  // delay before next (if needed)
  if (need_delay) {
    tgt = (uint32_t)millis() + 50 + (seq_data.delay_ms * 5);
    while (millis() < tgt) {
      if (net_recv_frame(&nf, 5) == 0) {
        progmode = 1;
      }
    }
  } else {
    // if we're here we didn't enter a cli() section so we should be able to
    // check for a net frame this allows interrupting a long sequence of ALU ops
    if (net_recv_frame_immediate(&nf) == 0) {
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
