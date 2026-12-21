#include <stdint.h>
#include "timmy65.h"

#define TRAIL_LEN       8
#define TIMER_MASK_BIT  INT_TIMER_MASK

extern volatile uint16_t irq_ticks;
extern void irq_stub(void);

typedef struct {
    uint8_t x;
    uint8_t y;
} pt_t;

static void disable_irq(void) {
    __asm__("sei");
}

static void enable_irq(void) {
    __asm__("cli");
}

static uint16_t read_ticks_atomic(void) {
    uint16_t t;
    disable_irq();
    t = irq_ticks;
    enable_irq();
    return t;
}

static void draw_border(void) {
    uint8_t x, y;
    for (x = 0; x < VGA_COLS; ++x) {
        VGA_MEM[x] = '#';
        VGA_MEM[(uint16_t)(VGA_ROWS - 1) * VGA_COLS + x] = '#';
    }
    for (y = 0; y < VGA_ROWS; ++y) {
        VGA_MEM[(uint16_t)y * VGA_COLS] = '#';
        VGA_MEM[(uint16_t)y * VGA_COLS + (VGA_COLS - 1)] = '#';
    }
}

int main(void) {
    pt_t trail[TRAIL_LEN];
    uint8_t trail_idx = 0;
    int8_t x = 10, y = 8;
    int8_t dx = 1, dy = 1;
    uint16_t last_tick = 0;
    uint16_t frames = 0;
    uint8_t i;

    disable_irq();

    /* Install RAM IRQ vector and configure timer (~100 Hz @ 10 MHz -> 100,000?
     * 16-bit counter max is 65535; 65535 ticks @ 10 MHz is ~152.6 Hz interrupts.
     * Reload = 0xFFFF -> ~6.55 ms/tick; animate every 3 ticks (~50 Hz). */
    IRQ_VECTOR = (uint16_t)&irq_stub;
    INT_PENDING = TIMER_MASK_BIT;
    TIMER_SET_RELOAD(0xFFFFu);
    INT_ENABLE = TIMER_MASK_BIT;

    c_clear(' ');
    draw_border();
    c_gotoxy(2, 1);
    c_puts("TIMMY65 TIMER VGA DEMO (press 'q' over UART to exit)");

    for (i = 0; i < TRAIL_LEN; ++i) {
        trail[i].x = (uint8_t)x;
        trail[i].y = (uint8_t)y;
    }

    enable_irq();

    for (;;) {
        uint16_t now = read_ticks_atomic();

        /* Optional UART exit check without blocking */
        if (UART_STATUS & UART_STATUS_RX_READY) {
            uint8_t ch = UART_DATA;
            if (ch == 'q' || ch == 'Q') {
                break;
            }
        }

        if ((uint16_t)(now - last_tick) < 3u) {
            continue;
        }
        last_tick = now;

        /* Erase oldest trail cell */
        VGA_MEM[(uint16_t)trail[trail_idx].y * VGA_COLS + trail[trail_idx].x] = ' ';

        /* Dim previous head into trail */
        VGA_MEM[(uint16_t)y * VGA_COLS + x] = '.';
        trail[trail_idx].x = (uint8_t)x;
        trail[trail_idx].y = (uint8_t)y;
        trail_idx = (uint8_t)((trail_idx + 1u) % TRAIL_LEN);

        /* Bounce inside border (x: 1..78, y: 2..48) */
        if (x + dx <= 0 || x + dx >= (VGA_COLS - 1)) {
            dx = (int8_t)(-dx);
        }
        if (y + dy <= 1 || y + dy >= (VGA_ROWS - 1)) {
            dy = (int8_t)(-dy);
        }
        x = (int8_t)(x + dx);
        y = (int8_t)(y + dy);

        /* Draw active sprite (CP437 solid block 0xDB or fallback '*') */
        VGA_MEM[(uint16_t)y * VGA_COLS + x] = 0xDBu;

        /* Status readout in top-right */
        c_gotoxy(66, 1);
        c_puts("F:");
        c_put_hex16(++frames);
    }

    disable_irq();
    INT_ENABLE = 0x00u;
    INT_PENDING = TIMER_MASK_BIT;
    c_clear(' ');
    return 0;
}