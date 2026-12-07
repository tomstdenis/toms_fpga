
// APP version
#define APP_VERSION          0x01

// handle upto 64 byte packets (must define before including network.h)
#define NET_PAYLOAD_SZ       64

#include "network.h"
#include "memory.h"
#include "ws2812pb0.h"

// Serial networking....
#define OUR_NET_ADDR         0x01       // CONFIG (0x00 is the programmer)
#define NET_DEVICE           Serial     // CONFIG (Serial1 is what the HC12 would use)

// LEDs
#define LEDS                 (4*12)     // CONFIG # of LEDs
#define LED_MAX              32         

// EEPROM CS pin
#define EEPROM_PIN           13 // PC3

// Sequence configuration
#define SEQ_SZ               4          // sequence entry size
#define SEQ_MAX              2048       // # of entries
#define SEQ_REGS             8          // # of 16-bit registers
#define SEQ_STACK_MAX        256        // upto 256 stack entries

// Jump condition codes
#define SEQ_JCC_JMP          0x00       // uncoditional jump
#define SEQ_JCC_JNZ          0x01       // jump not zero
#define SEQ_JCC_JZ           0x02       // jump zero

// Sequence opcodes
#define SEQ_CMD_BLAST        0x00       // blast out the indicated frame indexed by arg1[0], using arg1[1] == 1 (load) / 0 (use existing buffer))
#define SEQ_CMD_ROTATE       0x01       // rotate framebuffer indexed by arg1[0] by {arg1[1], arg2[7:0]} (capped at LEDS) positions
#define SEQ_CMD_SHIFT        0x02       // shift frame buffer indexed by arg1[0] by {arg1[1], arg2[7:0]} (capped at LEDS) positions (inserts 0x00 bytes at start of array to fill missing positions)
#define SEQ_CMD_REG_LDI      0x03       // load reg indexed by arg1[2:0] with value arg2/arg3
#define SEQ_CMD_REG_ADD      0x04       // add to reg indexed by arg1[2:0], source is reg indexed by arg1[5:3] if arg1[7] is zero , otherwise unsigned operand is immediate in arg2/arg3
#define SEQ_CMD_REG_SUB      0x05       // sub from reg indexed by arg1[2:0], source is reg indexed by arg1[5:3] if arg1[7] is zero , otherwise unsigned operand is immediate in arg2/arg3
#define SEQ_CMD_REG_MUL      0x06       // mul into reg indexed by arg1[2:0], source is reg indexed by arg1[5:3] if arg1[7] is zero , otherwise unsigned operand is immediate in arg2/arg3
#define SEQ_CMD_REG_SHR      0x07       // shr reg indexed by arg1[2:0] by arg2[3:0] bits to the right
#define SEQ_CMD_REG_AND      0x08       // and into reg indexed by arg1[2:0], source is reg indexed by arg1[5:3] if arg1[7] is zero , otherwise unsigned operand is immediate in arg2/arg3
#define SEQ_CMD_REG_OR       0x09       // or into reg indexed by arg1[2:0], source is reg indexed by arg1[5:3] if arg1[7] is zero , otherwise unsigned operand is immediate in arg2/arg3
#define SEQ_CMD_REG_XOR      0x0A       // xor into reg indexed by arg1[2:0], source is reg indexed by arg1[5:3] if arg1[7] is zero , otherwise unsigned operand is immediate in arg2/arg3
#define SEQ_CMD_REG_NOT      0x0B       // not into reg indexed by arg1[2:0], source is reg indexed by arg1[5:3]
#define SEQ_CMD_REG_JCC      0x0C       // jump to seqnext_hi/lo is reg indexed by arg1[2:0] on condition specified by arg1[5:3].  Otherwise go to next sequence
#define SEQ_CMD_REG_LF       0x0D       // load LED frame from EEPROM using reg indexed by arg1[2:0] as the frame index (using bits [6:0] of the reg), into frame buffer selected by arg1[3]
#define SEQ_CMD_REG_LD_F     0x0E       // load from frame buffer using ... frame offset arg1[7] == 0 => reg==arg1[2:0] or arg2/arg3, frame buffer == arg1[3], dst reg = arg1[6:4]
#define SEQ_CMD_REG_ST_F     0x0F       // store to frame buffer using ... frame offset arg1[7] == 0 => reg==arg1[2:0] or arg2/arg3, frame buffer == arg1[3], src reg = arg1[6:4]
#define SEQ_CMD_QUANT        0x10       // shift bytes in frame buffer indexed by arg1[0] six bits to the right, store in opposing frame
#define SEQ_CMD_CALL         0x11       // call sequence point indexed by arg2/arg3
#define SEQ_CMD_RET          0x12       // return from prior call
#define SEQ_CMD_DELAY        0x13       // add 10ms * arg3 delay to end of sequence ex
#define SEQ_CMD_REG_PUSH     0x14       // push reg indexed by arg1[2:0]
#define SEQ_CMD_REG_POP      0x15       // pop reg indexed by arg1[2:0]
#define SEQ_CMD_REG_MOV      0x16       // mov reg indexed by arg1[5:3] into reg indexed by arg1[2:0]
#define SEQ_CMD_REG_DIV      0x17       // divide reg indexed by arg1[2:0] by reg indexed by arg1[5:3] store quotient in arg1[2:0] reg
#define SEQ_CMD_REG_MOD      0x18       // divide reg indexed by arg1[2:0] by reg indexed by arg1[5:3] store remainder in arg1[2:0] reg
#define SEQ_CMD_ALLOC_S      0x19       // allocate/free (controlled by arg1[0], 0 == free, 1 == alloc) arg2[7:0] entries on the stack
#define SEQ_CMD_REG_LD_S     0x1A       // store stack[sp - arg2] into reg indexed by arg1[2:0]
#define SEQ_CMD_REG_ST_S     0x1B       // Store reg indexed by arg1[2:0] into stack[sp - arg2]

// Network commands
#define NET_CMD_VERSION      0x80       // reply with 3 byte paylen containing APP_VERSION, hi8(LEDS), lo8(LEDS)
#define NET_CMD_WRITE_EEPROM 0x81       // [3 + buf_sz] packet: write a paylen-3 block to the 24-bit address at the start of the payload.  Must return with what was read from eeprom to verify
#define NET_CMD_READ_EEPROM  0x82       // [3 + 1] packet: read from the 24-bit address at the start of the packet of the length stored in the next byte respond with 3 + data as response
#define NET_CMD_RESUME       0x20       // switch back to show mode
#define NET_CMD_RESET        0x21       // reset the show and resume 
#define NET_CMD_OFF          0x22       // use led_data[0] to turn off the LEDs.

// support functions y'all gotta provide
int net_read_available(void)
{
  return NET_DEVICE.available() ? 1 : 0;
}

int net_read_byte(void)                 // read byte (-1 on error)
{
  uint32_t tgt = (uint32_t)millis() + 10;   // wait upto 10ms to read a serial byte
  while (millis() < tgt) {
    if (NET_DEVICE.available()) {
      return NET_DEVICE.read();
    }
  }
  return -1;
}

int net_write_byte(const int x)         // write a byte (-1 on error)
{
  return NET_DEVICE.write((uint8_t)x);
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
    arg3;
} seq_data;
static uint16_t seq_reg[SEQ_REGS];
static uint16_t seq_stack[SEQ_STACK_MAX];
static uint16_t seq_sp;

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
  NET_DEVICE.begin(9600);
  net_addr = OUR_NET_ADDR;

  // setup show
  reset_show();
}

static uint16_t pop(void) {
  if (seq_sp) {
    return seq_stack[--seq_sp];
  }
  return 0;
}

static void push(uint16_t v) {
  if (seq_sp < SEQ_STACK_MAX) {
    seq_stack[seq_sp++] = v;
  }
}

static void array_reverse(uint8_t *buf, uint16_t len)
{
	uint16_t x, y;
	uint8_t  t;
	
	x = 0; y = len - 1;
	while (x < y) {
		t = buf[x];
		buf[x] = buf[y];
		buf[y] = t;
		++x;
		--y;
	}
}

static void array_rotate(uint8_t *buf, uint16_t len, uint16_t d)
{
	d %= len;
	if (d) {
		array_reverse(buf, d);
		array_reverse(&buf[d], len - d);
		array_reverse(buf, len);
	}
}


// sanity the frame to prevent overloads
static void sanity_frame(uint8_t i)
{
  uint16_t x;
  for (x = 0; x < (LEDS * 3); x++) {
    if (led_data[i][x] > LED_MAX) {
      led_data[i][x] = LED_MAX;
    }
  }
}

static void load_frame(uint8_t i, uint16_t frame) {
  // cap to 127 frames
  if (frame > 127) {
    frame = 127;
  }

  // address in eeprom
  uint32_t addr = (uint32_t)frame * (LEDS * 3);

  eeprom_read(EEPROM_PIN, addr, &led_data[i][0], LEDS * 3);
  sanity_frame(i);
}

static void load_sequence(uint16_t seq)
{
  // cap sequence entries
  if (seq > (SEQ_MAX-1)) {
    seq = SEQ_MAX-1;
  }
  uint32_t addr = (128UL * LEDS * 3) + (uint32_t)seq * sizeof(seq_data);
  eeprom_read(EEPROM_PIN, addr, (uint8_t *)&seq_data, sizeof seq_data);
}

static void handle_programming(void)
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
      case NET_CMD_OFF:
        memset(&led_data[0], 0, sizeof led_data[0]);
        blastWs2812Pb0(led_data[0]);
        break;
      default:
        break;
    }
  }
}

static void handle_show(void)
{
  uint32_t tgt;
  int need_delay = 0;
  uint16_t next_idx;

  // fetch the sequence
  load_sequence(seq_idx);
  next_idx = (seq_idx + 1) & (SEQ_MAX - 1);

  // handle it
  switch (seq_data.cmd) {
    case SEQ_CMD_BLAST: // blast out the indicated frame arg1[0], arg1[1] == 1 (load) / 0 (use existing buffer))
      if (seq_data.arg1 & 2) {
        // load into buffer arg1
        load_frame(seq_data.arg1 & 1, ((uint16_t)seq_data.arg2 << 8) | seq_data.arg3);
      }
      blastWs2812Pb0(led_data[seq_data.arg1&1]);

      // enforce a min 50 ms delay
      need_delay    = 1;
      seq_data.arg3 = 5;
      break;
    case SEQ_CMD_ROTATE: // rotate framebuffer indexed by arg1[0] by {arg1[1], arg2[7:0]} (capped at LEDS) positions
    {
      uint16_t d, i;

      i = seq_data.arg1 & 1;
      d = ((((uint16_t)seq_data.arg1 & 2) << 7) | seq_data.arg2);
      if (d >= LEDS) {
        d = LEDS;
      }
      d *= 3;

      array_rotate(&led_data[i][0], LEDS * 3, d);
      break;
    }
    case SEQ_CMD_SHIFT: // shift frame buffer indexed by arg1[0] by {arg1[1], arg2[7:0]} (capped at LEDS) positions (inserts 0x00 bytes at start of array to fill missing positions)
    {
      uint16_t x, d, i;

      i = seq_data.arg1 & 1;
      d = ((((uint16_t)seq_data.arg1 & 2) << 7) | seq_data.arg2);
      if (d >= LEDS) {
        d = LEDS;
      }
      d *= 3;
      for (x = 0; x < ((LEDS * 3) - d); x++) {
        led_data[i][x] = led_data[i][x + d];
      }
      for (; x < (LEDS * 3); x++) {
        led_data[i][x] = 0;
      }
      break;
    }
    case SEQ_CMD_REG_LDI: // load reg indexed by arg1[2:0] with value 16-bit value arg2/arg3
      seq_reg[seq_data.arg1 & 7] = ((uint16_t)seq_data.arg2 << 8) | seq_data.arg3;
      break;
    case SEQ_CMD_REG_ADD: // add to reg indexed by arg1[2:0], source is reg indexed by arg1[5:3] if arg1[7] is zero , otherwise unsigned operand is immediate in arg2/arg3
      if (seq_data.arg1 & 0x80) {
        // immediate
        seq_reg[seq_data.arg1 & 7] += ((uint16_t)seq_data.arg2 << 8) | seq_data.arg3;
      } else {
        seq_reg[seq_data.arg1 & 7] += seq_reg[(seq_data.arg1 >> 3) & 7];
      }
      break;
    case SEQ_CMD_REG_SUB: // sub from reg indexed by arg1[2:0], source is reg indexed by arg1[5:3] if arg1[7] is zero , otherwise unsigned operand is immediate in arg2/arg3
      if (seq_data.arg1 & 0x80) {
        // immediate
        seq_reg[seq_data.arg1 & 7] -= ((uint16_t)seq_data.arg2 << 8) | seq_data.arg3;
      } else {
        seq_reg[seq_data.arg1 & 7] -= seq_reg[(seq_data.arg1 >> 3) & 7];
      }
      break;
    case SEQ_CMD_REG_MUL: // mul into reg indexed by arg1[2:0], source is reg indexed by arg1[5:3] if arg1[7] is zero , otherwise unsigned operand is immediate in arg2/arg3
      if (seq_data.arg1 & 0x80) {
        // immediate
        seq_reg[seq_data.arg1 & 7] *= ((uint16_t)seq_data.arg2 << 8) | seq_data.arg3;
      } else {
        seq_reg[seq_data.arg1 & 7] *= seq_reg[(seq_data.arg1 >> 3) & 7];
      }
      break;
    case SEQ_CMD_REG_SHR: // shr reg indexed by arg1[2:0], source is reg indexed by arg1[5:3] if arg1[7] is zero , otherwise unsigned operand is immediate in arg2/arg3
      if (seq_data.arg1 & 0x80) {
        // immediate
        seq_reg[seq_data.arg1 & 7] >>= ((uint16_t)seq_data.arg2 << 8) | seq_data.arg3;
      } else {
        seq_reg[seq_data.arg1 & 7] >>= seq_reg[(seq_data.arg1 >> 3) & 7] & 15;
      }
      break;
    case SEQ_CMD_REG_AND: // and reg indexed by arg1[2:0], source is reg indexed by arg1[5:3] if arg1[7] is zero , otherwise unsigned operand is immediate in arg2/arg3
      if (seq_data.arg1 & 0x80) {
        // immediate
        seq_reg[seq_data.arg1 & 7] &= ((uint16_t)seq_data.arg2 << 8) | seq_data.arg3;
      } else {
        seq_reg[seq_data.arg1 & 7] &= seq_reg[(seq_data.arg1 >> 3) & 7];
      }
      break;
    case SEQ_CMD_REG_OR: // or reg indexed by arg1[2:0], source is reg indexed by arg1[5:3] if arg1[7] is zero , otherwise unsigned operand is immediate in arg2/arg3
      if (seq_data.arg1 & 0x80) {
        // immediate
        seq_reg[seq_data.arg1 & 7] |= ((uint16_t)seq_data.arg2 << 8) | seq_data.arg3;
      } else {
        seq_reg[seq_data.arg1 & 7] |= seq_reg[(seq_data.arg1 >> 3) & 7];
      }
      break;
    case SEQ_CMD_REG_XOR: // xor reg indexed by arg1[2:0], source is reg indexed by arg1[5:3] if arg1[7] is zero , otherwise unsigned operand is immediate in arg2/arg3
      if (seq_data.arg1 & 0x80) {
        // immediate
        seq_reg[seq_data.arg1 & 7] ^= ((uint16_t)seq_data.arg2 << 8) | seq_data.arg3;
      } else {
        seq_reg[seq_data.arg1 & 7] ^= seq_reg[(seq_data.arg1 >> 3) & 7];
      }
      break;
    case SEQ_CMD_REG_NOT: // not into reg indexed by arg1[2:0], source is reg indexed by arg1[5:3]
      seq_reg[seq_data.arg1 & 7] = !seq_reg[(seq_data.arg1 >> 3) & 7];
      break;
    case SEQ_CMD_REG_JCC:       // jump to seqnext_hi/lo is reg indexed by arg1[2:0] on condition specified by arg1[5:3].  Otherwise go to next sequence
      {
        uint32_t regval;
        regval    = seq_reg[seq_data.arg1 & 7];
        switch ((seq_data.arg1 >> 3) & 7) {
          case SEQ_JCC_JMP:
            next_idx = ((uint16_t)seq_data.arg2 << 8) | seq_data.arg3;
            break;
          case SEQ_JCC_JNZ:
            if (regval) {
              next_idx = ((uint16_t)seq_data.arg2 << 8) | seq_data.arg3;
            }
            break;
          case SEQ_JCC_JZ:
            if (!regval) {
              next_idx = ((uint16_t)seq_data.arg2 << 8) | seq_data.arg3;
            }
            break;
        }
        break;
      }
    case SEQ_CMD_REG_LF: // load LED frame from EEPROM using reg indexed by arg1[2:0] as the frame index (using bits [6:0] of the reg), into frame buffer selected by arg1[3]
      load_frame((seq_data.arg1 >> 3) & 1, seq_reg[seq_data.arg1 & 7] & 0x7F);
      break;
    case SEQ_CMD_REG_LD_F:  // load from frame buffer using ... frame offset arg1[7] == 0 => reg==arg1[2:0] or arg2/arg3, frame buffer == arg1[3], dst reg = arg1[6:4]
    {
      uint32_t regval = (seq_data.arg1 & 0x80) ? (((uint16_t)seq_data.arg2 << 8) | seq_data.arg3) : seq_reg[seq_data.arg1 & 7];
      if (regval >= (LEDS * 3)) {
        regval = (LEDS * 3) - 1;
      }
      seq_reg[(seq_data.arg1 >> 4) & 7] = led_data[(seq_data.arg1 >> 3) & 1][regval];
      break;
    }
    case SEQ_CMD_REG_ST_F: // store to frame buffer using ... frame offset reg==arg1[2:0], frame buffer == arg1[3], src reg = arg1[6:4]
    {
      uint32_t regval = (seq_data.arg1 & 0x80) ? (((uint16_t)seq_data.arg2 << 8) | seq_data.arg3) : seq_reg[seq_data.arg1 & 7];
      if (regval >= (LEDS * 3)) {
        regval = (LEDS * 3) - 1;
      }
      led_data[(seq_data.arg1 >> 3) & 1][regval] = seq_reg[(seq_data.arg1 >> 4) & 7];
      break;
    }
    case SEQ_CMD_QUANT: // shift bytes in frame buffer indexed by arg1[0] six bits to the right, store in opposing frame
    { 
      uint32_t x, i;
      i = seq_data.arg1 & 1;
      for (x = 0; x < LEDS * 3; x++) {
        led_data[i^1][x] = led_data[i][x] >> 6;
      }
      break;
    }
    case SEQ_CMD_CALL: // call sequence point indexed by seqnext_hi/lo
      push((seq_idx + 1) & (SEQ_MAX-1));
      next_idx = ((uint16_t)seq_data.arg2 << 8) | seq_data.arg3;
      break;
    case SEQ_CMD_RET:
      next_idx = pop();
      break;
    case SEQ_CMD_DELAY:
      need_delay = 1;
      break;
    case SEQ_CMD_REG_PUSH: // push reg indexed by arg1[2:0]
      push(seq_reg[seq_data.arg1 & 7]);
      break;
    case SEQ_CMD_REG_POP: // pop reg indexed by arg1[2:0]
      seq_reg[seq_data.arg1 & 7] = pop();
      break;
    case SEQ_CMD_REG_MOV: // mov reg indexed by arg1[5:3] into reg indexed by arg1[2:0]
      seq_reg[seq_data.arg1 & 7] = seq_reg[(seq_data.arg1 >> 3) & 7];
      break;
    case SEQ_CMD_REG_DIV: // divide reg indexed by arg1[2:0] by reg indexed by arg1[5:3] (or imm in arg2/arg3 if arg1[7] is set) store quotient in arg1[2:0] reg
      if (seq_data.arg1 & 0x80) {
        // immediate
        seq_reg[seq_data.arg1 & 7] /= ((uint16_t)seq_data.arg2 << 8) | seq_data.arg3;
      } else {
        seq_reg[seq_data.arg1 & 7] /= seq_reg[(seq_data.arg1 >> 3) & 7];
      }
      break;
    case SEQ_CMD_REG_MOD: // divide reg indexed by arg1[2:0] by reg indexed by arg1[5:3] (or imm in arg2/arg3 if arg1[7] is set) store remainder in arg1[2:0] reg
      if (seq_data.arg1 & 0x80) {
        // immediate
        seq_reg[seq_data.arg1 & 7] %= ((uint16_t)seq_data.arg2 << 8) | seq_data.arg3;
      } else {
        seq_reg[seq_data.arg1 & 7] %= seq_reg[(seq_data.arg1 >> 3) & 7];
      }
      break;
    case SEQ_CMD_ALLOC_S: // allocate/free (controlled by arg1[0], 0 == free, 1 == alloc) arg2[7:0] entries on the stack
      if (seq_data.arg1 & 1) {
        // allocate
        if ((seq_sp + seq_data.arg2) <= SEQ_STACK_MAX) {
          seq_sp += seq_data.arg2;
        }
      } else {
        // free
        if (seq_sp >= seq_data.arg2) {
          seq_sp -= seq_data.arg2;
        }
      }
      break;
    case SEQ_CMD_REG_LD_S: // store stack[sp - arg2] into reg indexed by arg1[2:0]
      if (seq_sp >= seq_data.arg2) {
        seq_reg[seq_data.arg1 & 7] = seq_stack[seq_sp - seq_data.arg2];
      }
      break;
    case SEQ_CMD_REG_ST_S: // Store reg indexed by arg1[2:0] into stack[sp - arg2]
      if (seq_sp >= seq_data.arg2) {
        seq_stack[seq_sp - seq_data.arg2] = seq_reg[seq_data.arg1 & 7];
      }
      break;
    default:
      break;
  }

  seq_idx = next_idx & (SEQ_MAX-1);

  // delay before next (if needed)
  if (need_delay) {
    tgt = (uint32_t)millis() + (seq_data.arg3 * 10);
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
