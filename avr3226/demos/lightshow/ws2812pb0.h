#ifndef WS2812PB0_H
#define WS2812PB0_H

static constexpr uint8_t LED_PIN = 9; // PB0 on ATtiny3226 in megaTinyCore

template <size_t N>
void blastWs2812Pb0(const uint8_t (&data)[N]) {
  static_assert(N > 0, "Array length must be greater than zero");

  const uint8_t *ptr = data;
  size_t count = N;
  uint8_t val = 0;
  uint8_t bitcnt = 0;

  uint8_t sreg = SREG;
  cli();

  __asm__ __volatile__ (
    // --- Byte loop: send all N bytes ---
    "0:\n\t"
    "ld     %[val], %a[ptr]+\n\t"   // 2 cyc: load byte, post-increment Z
    "ldi    %[bitcnt], 8\n\t"       // 1 cyc: 8 bits per byte

    // --- Bit loop: 25 cycles per bit (1.25 us @ 20 MHz) ---
    "2:\n\t"
    "sbi    %[vport], 0\n\t"        // 2 cyc (t=2): PB0 HIGH
    "lsl    %[val]\n\t"             // 1 cyc (t=3): shift MSB into Carry
    "brcs   3f\n\t"                 // 2 cyc if C=1 (t=5), 1 cyc if C=0 (t=4)

    // Bit == 0: 8 cycles HIGH (400 ns), 17 cycles LOW (850 ns)
    "nop\n\t"                       // 1 cyc (t=5)
    "nop\n\t"                       // 1 cyc (t=6)
    "cbi    %[vport], 0\n\t"        // 2 cyc (t=8): PB0 LOW
    "nop\n\t" "nop\n\t" "nop\n\t" "nop\n\t" "nop\n\t" "nop\n\t" "nop\n\t" // 7 cyc (t=15)
    "nop\n\t" "nop\n\t" "nop\n\t" "nop\n\t" "nop\n\t" "nop\n\t" "nop\n\t" // 7 cyc (t=22)
    "dec    %[bitcnt]\n\t"          // 1 cyc (t=23)
    "brne   2b\n\t"                 // 2 cyc (t=25) -> next bit
    "rjmp   4f\n\t"                 // byte complete -> check byte count

    // Bit == 1: 16 cycles HIGH (800 ns), 9 cycles LOW (450 ns)
    "3:\n\t"
    "nop\n\t" "nop\n\t" "nop\n\t" "nop\n\t" "nop\n\t" // 5 cyc (t=10)
    "nop\n\t" "nop\n\t" "nop\n\t" "nop\n\t"           // 4 cyc (t=14)
    "cbi    %[vport], 0\n\t"        // 2 cyc (t=16): PB0 LOW
    "nop\n\t" "nop\n\t" "nop\n\t" "nop\n\t" "nop\n\t" "nop\n\t" // 6 cyc (t=22)
    "dec    %[bitcnt]\n\t"          // 1 cyc (t=23)
    "brne   2b\n\t"                 // 2 cyc (t=25) -> next bit

    // --- End of byte: decrement remaining byte count ---
    "4:\n\t"
    "sbiw   %[count], 1\n\t"        // 2 cyc: count--
    "brne   0b\n\t"                 // 2 cyc if count != 0 -> next byte

    "cbi    %[vport], 0\n\t"        // ensure PB0 sits LOW

    : [ptr] "+e" (ptr),
      [count] "+w" (count),
      [val] "=&r" (val),
      [bitcnt] "=&r" (bitcnt)
    : [vport] "I" (_SFR_IO_ADDR(VPORTB.OUT))
    : "cc"
  );

  SREG = sreg;
}

void setup_Ws2812Pb0(void)
{
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);
}

#endif
