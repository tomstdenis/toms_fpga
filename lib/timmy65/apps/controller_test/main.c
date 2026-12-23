#include <stdint.h>
#include "timmy65.h"

#ifndef CONTROLLER_BANK
#define CONTROLLER_BANK 3u
#endif

/*
 * Standard 8-bit NES shift order (bits 0..7):
 *   0: A, 1: B, 2: SELECT, 3: START, 4: UP, 5: DOWN, 6: LEFT, 7: RIGHT
 */
#define NES_BTN_A       (1u << 0)
#define NES_BTN_B       (1u << 1)
#define NES_BTN_SELECT  (1u << 2)
#define NES_BTN_START   (1u << 3)
#define NES_BTN_UP      (1u << 4)
#define NES_BTN_DOWN    (1u << 5)
#define NES_BTN_LEFT    (1u << 6)
#define NES_BTN_RIGHT   (1u << 7)

static void puts_at(uint8_t x, uint8_t y, const char *s) {
    c_gotoxy(x, y);
    c_puts(s);
}

static void putc_at(uint8_t x, uint8_t y, char c) {
    c_gotoxy(x, y);
    c_putc(c);
}

static void wait_vsync_poll(void) {
    while ((INT_PENDING & INT_VGA_VSYNC_MASK) == 0u) {
        /* spin until vertical blank */
    }
    INT_PENDING = INT_VGA_VSYNC_MASK; /* W1C */
}

static void draw_box(uint8_t x, uint8_t y, uint8_t w, uint8_t h) {
    uint8_t i;

    putc_at(x, y, '+');
    putc_at((uint8_t)(x + w - 1u), y, '+');
    putc_at(x, (uint8_t)(y + h - 1u), '+');
    putc_at((uint8_t)(x + w - 1u), (uint8_t)(y + h - 1u), '+');

    for (i = 1u; i < (uint8_t)(w - 1u); ++i) {
        putc_at((uint8_t)(x + i), y, '-');
        putc_at((uint8_t)(x + i), (uint8_t)(y + h - 1u), '-');
    }
    for (i = 1u; i < (uint8_t)(h - 1u); ++i) {
        putc_at(x, (uint8_t)(y + i), '|');
        putc_at((uint8_t)(x + w - 1u), (uint8_t)(y + i), '|');
    }
}

static void draw_controller_frame(uint8_t ox, uint8_t oy, const char *title) {
    uint8_t y;

    draw_box(ox, oy, 34u, 11u);
    puts_at((uint8_t)(ox + 2u), oy, title);

    for (y = 1u; y < 10u; ++y) {
        putc_at((uint8_t)(ox + 12u), (uint8_t)(oy + y), '|');
        putc_at((uint8_t)(ox + 24u), (uint8_t)(oy + y), '|');
    }

    puts_at((uint8_t)(ox + 5u),  (uint8_t)(oy + 2u), "D-PAD");
    puts_at((uint8_t)(ox + 14u), (uint8_t)(oy + 7u), "SEL");
    puts_at((uint8_t)(ox + 19u), (uint8_t)(oy + 7u), "STRT");
    puts_at((uint8_t)(ox + 27u), (uint8_t)(oy + 7u), "B   A");
}

static void draw_pad_state(uint8_t ox, uint8_t oy, uint8_t mask) {
    uint8_t up    = (uint8_t)((mask & NES_BTN_UP)     != 0u);
    uint8_t down  = (uint8_t)((mask & NES_BTN_DOWN)   != 0u);
    uint8_t left  = (uint8_t)((mask & NES_BTN_LEFT)   != 0u);
    uint8_t right = (uint8_t)((mask & NES_BTN_RIGHT)  != 0u);
    uint8_t sel   = (uint8_t)((mask & NES_BTN_SELECT) != 0u);
    uint8_t start = (uint8_t)((mask & NES_BTN_START)  != 0u);
    uint8_t b_btn = (uint8_t)((mask & NES_BTN_B)      != 0u);
    uint8_t a_btn = (uint8_t)((mask & NES_BTN_A)      != 0u);

    /* D-Pad cross */
    putc_at((uint8_t)(ox + 6u), (uint8_t)(oy + 4u), up    ? '#' : '^');
    putc_at((uint8_t)(ox + 4u), (uint8_t)(oy + 5u), left  ? '#' : '<');
    putc_at((uint8_t)(ox + 6u), (uint8_t)(oy + 5u), (up | down | left | right) ? '*' : '+');
    putc_at((uint8_t)(ox + 8u), (uint8_t)(oy + 5u), right ? '#' : '>');
    putc_at((uint8_t)(ox + 6u), (uint8_t)(oy + 6u), down  ? '#' : 'v');

    /* SELECT / START */
    puts_at((uint8_t)(ox + 14u), (uint8_t)(oy + 5u), sel   ? "[#]" : "[ ]");
    puts_at((uint8_t)(ox + 19u), (uint8_t)(oy + 5u), start ? "[#]" : "[ ]");

    /* B / A */
    puts_at((uint8_t)(ox + 26u), (uint8_t)(oy + 5u), b_btn ? "[B]" : "(B)");
    puts_at((uint8_t)(ox + 30u), (uint8_t)(oy + 5u), a_btn ? "[A]" : "(A)");
}

int main(void) {
    uint8_t p1_prev = 0xFFu;
    uint8_t p2_prev = 0xFFu;

    controller_init(CONTROLLER_BANK);
    c_clear(' ');

    puts_at(2u, 1u, "TIMMY65 NES PAD VIEWER");
    puts_at(2u, 2u, "Bank: GPIO");
    putc_at(12u, 2u, (char)('0' + (CONTROLLER_BANK & 3u)));

    draw_controller_frame(2u,  4u, "PAD 1 (DATA1)");
    draw_controller_frame(40u, 4u, "PAD 2 (DATA2)");

    puts_at(2u, 17u, "RAW P1: 0x");
    puts_at(2u, 18u, "RAW P2: 0x");
    puts_at(2u, 20u, "Bits: 7=R 6=L 5=D 4=U 3=ST 2=SEL 1=B 0=A");

    for (;;) {
        uint8_t p1, p2;

        wait_vsync_poll();

        controller_poll_update(CONTROLLER_BANK);
        p1 = (uint8_t)(pad1_state & 0x00FFu);
        p2 = (uint8_t)(pad2_state & 0x00FFu);

        if (p1 != p1_prev) {
            draw_pad_state(2u, 4u, p1);
            c_gotoxy(12u, 17u);
            c_put_hex8(p1);
            p1_prev = p1;
        }

        if (p2 != p2_prev) {
            draw_pad_state(40u, 4u, p2);
            c_gotoxy(12u, 18u);
            c_put_hex8(p2);
            p2_prev = p2;
        }
    }
}