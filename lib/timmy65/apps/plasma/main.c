/* plasma.c - Timmy65 text-mode demo, fast version
 *
 * Press q or Q on the UART to exit.  Build with --cpu 65C02.
 */

#include <stdint.h>
#include "timmy65.h"

/* wave[j] = triangle(3 * j).  Each step right on screen is then simply j + 1,
 * so the inner loop needs no index arithmetic.  80 extra entries for wrap. */
static uint8_t wave[256 + VGA_COLS];
static uint8_t tri_lut[256];
static uint8_t shade[256];              /* sum -> character */
static uint8_t warp[256];              /* smooth wobble, 0..WARP */
#define WARP 14u                        /* 0 = original geometry */
static const char ramp[] = " .,:;irsXA253hMH";

#pragma bss-name (push, "ZEROPAGE")
static uint8_t *dst;
static const uint8_t *pa, *pc, *pd;
static uint8_t rowval;
#pragma zpsym ("dst")
#pragma zpsym ("pa")
#pragma zpsym ("pc")
#pragma zpsym ("pd")
#pragma zpsym ("rowval")
#pragma bss-name (pop)

static uint8_t quit_pressed(void)
{
    while (UART_STATUS & UART_STATUS_RX_READY) {
        uint8_t c = UART_DATA;
        if (c == (uint8_t)'q' || c == (uint8_t)'Q') {
            return 1u;
        }
    }
    return 0u;
}

static void init_tables(void)
{
    uint16_t i;

    for (i = 0; i < 256u; ++i) {
        uint8_t p = (uint8_t)i;
        if (p & 0x80u) {
            p = (uint8_t)(0xFFu - p);
        }
        tri_lut[i] = (uint8_t)(p >> 1);
        shade[i] = (uint8_t)ramp[i >> 4];
    }
    for (i = 0; i < 256u; ++i) {        /* eased triangle, close to a sine */
        uint16_t p = tri_lut[i];        /* 0..63 */
        p = p < 32u ? (p * p) >> 5 : 63u - (((63u - p) * (63u - p)) >> 5);
        warp[i] = (uint8_t)((p * WARP) >> 6);
    }
    for (i = 0; i < sizeof wave; ++i) {
        wave[i] = tri_lut[(uint8_t)(i * 3u)];
    }
}

/* One 80-character row, unrolled four times: about 33 cycles per character */
static void draw_row(void)
{
    asm("ldy #79");
    asm("clc");                 /* the sum never exceeds 252, */
next:                           /* so carry stays clear       */
    asm("lda (%v),y", pa);
    asm("adc (%v),y", pc);
    asm("adc (%v),y", pd);
    asm("adc %v", rowval);
    asm("tax");
    asm("lda %v,x", shade);
    asm("sta (%v),y", dst);
    asm("dey");
    asm("lda (%v),y", pa);
    asm("adc (%v),y", pc);
    asm("adc (%v),y", pd);
    asm("adc %v", rowval);
    asm("tax");
    asm("lda %v,x", shade);
    asm("sta (%v),y", dst);
    asm("dey");
    asm("lda (%v),y", pa);
    asm("adc (%v),y", pc);
    asm("adc (%v),y", pd);
    asm("adc %v", rowval);
    asm("tax");
    asm("lda %v,x", shade);
    asm("sta (%v),y", dst);
    asm("dey");
    asm("lda (%v),y", pa);
    asm("adc (%v),y", pc);
    asm("adc (%v),y", pd);
    asm("adc %v", rowval);
    asm("tax");
    asm("lda %v,x", shade);
    asm("sta (%v),y", dst);
    asm("dey");
    asm("bpl %g", next);
}

/* j such that (3 * j) & 255 == index  (171 is the inverse of 3) */
#define J(index) ((uint8_t)((uint8_t)(index) * 171u))

static void render_plasma(uint16_t t)
{
    static uint8_t phase;
    static uint8_t jc;                       /* moves every frame      */
    static uint8_t jd;    /* these two take turns   */
    static uint8_t ja;
    static uint8_t row_b;
    static uint8_t w1;                      /* two wobbles drifting */
    static uint8_t w2;          /* in opposite directions */
    static uint8_t y;

    phase = (uint8_t)(t >> 1);
    jc = J(t);                               /* moves every frame      */
    jd = J(0u - ((t + 1u) >> 1));            /* these two take turns   */
    ja = J(phase);
    row_b = phase;
    w1 = phase;                              /* two wobbles drifting   */
    w2 = (uint8_t)(0u - t);                  /* in opposite directions */

    dst = (uint8_t *)VGA_MEM_BASE;

    for (y = 0; y < VGA_ROWS; ++y) {
        pa = wave + (uint8_t)(ja + warp[w1]);
        pc = wave + (uint8_t)(jc + warp[w2]);
        pd = wave + jd;
        rowval = tri_lut[row_b];
        draw_row();

        dst += VGA_COLS;
        ++jc;
        --jd;
        row_b += 5u;
        w1 += 7u;
        w2 += 11u;
    }
}

static void wait_vsync(void)
{
    INT_PENDING = INT_VGA_VSYNC_MASK;
    while (!(INT_PENDING & INT_VGA_VSYNC_MASK)) { }
}

int main(void)
{
    uint16_t t = 0;

    c_clear(' ');
    init_tables();

    while (!quit_pressed()) {
        wait_vsync();
        render_plasma(t);
        ++t;                    /* use t += 2 for double speed */
    }

    c_clear(' ');
    c_gotoxy(0, 0);
    c_puts("Goodbye from Timmy65!");
    return 0;
}