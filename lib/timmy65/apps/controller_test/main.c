#include <stdint.h>
#include "timmy65.h"
#include "timmy65_controller.h"

#ifndef CONTROLLER_BANK
#define CONTROLLER_BANK 3u
#endif

#define MODE_NES   0u
#define MODE_SNES  1u

static void puts_at(uint8_t x, uint8_t y, const char *s) {
    c_gotoxy(x, y);
    c_puts(s);
}

static void putc_at(uint8_t x, uint8_t y, char c) {
    c_gotoxy(x, y);
    c_putc(c);
}

static void put_hex16(uint16_t v) {
    c_put_hex8((uint8_t)(v >> 8));
    c_put_hex8((uint8_t)(v & 0xFFu));
}

static uint8_t poll_uart_key(void) {
    if ((UART_STATUS & UART_STATUS_RX_READY) != 0u) {
        return UART_DATA;
    }
    return 0u;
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

static void draw_dpad_state(uint8_t ox, uint8_t oy, uint16_t mask,
                            uint16_t up_bit, uint16_t down_bit,
                            uint16_t left_bit, uint16_t right_bit) {
    uint8_t up    = (uint8_t)((mask & up_bit)    != 0u);
    uint8_t down  = (uint8_t)((mask & down_bit)  != 0u);
    uint8_t left  = (uint8_t)((mask & left_bit)  != 0u);
    uint8_t right = (uint8_t)((mask & right_bit) != 0u);

    putc_at((uint8_t)(ox + 6u), (uint8_t)(oy + 5u), up    ? '#' : '^');
    putc_at((uint8_t)(ox + 4u), (uint8_t)(oy + 6u), left  ? '#' : '<');
    putc_at((uint8_t)(ox + 6u), (uint8_t)(oy + 6u), (up | down | left | right) ? '*' : '+');
    putc_at((uint8_t)(ox + 8u), (uint8_t)(oy + 6u), right ? '#' : '>');
    putc_at((uint8_t)(ox + 6u), (uint8_t)(oy + 7u), down  ? '#' : 'v');
}

static void draw_controller_frame(uint8_t ox, uint8_t oy, const char *title, uint8_t mode) {
    uint8_t y;

    draw_box(ox, oy, 34u, 11u);
    puts_at((uint8_t)(ox + 2u), oy, title);

    for (y = 1u; y < 10u; ++y) {
        putc_at((uint8_t)(ox + 12u), (uint8_t)(oy + y), '|');
        putc_at((uint8_t)(ox + 22u), (uint8_t)(oy + y), '|');
    }

    puts_at((uint8_t)(ox + 4u),  (uint8_t)(oy + 3u), "D-PAD");
    puts_at((uint8_t)(ox + 13u), (uint8_t)(oy + 7u), "SEL");
    puts_at((uint8_t)(ox + 18u), (uint8_t)(oy + 7u), "STRT");

    if (mode == MODE_NES) {
        puts_at((uint8_t)(ox + 25u), (uint8_t)(oy + 7u), "B   A");
    }
}

static void draw_nes_pad_state(uint8_t ox, uint8_t oy, uint16_t mask) {
    uint8_t sel   = (uint8_t)((mask & NES_BTN_SELECT) != 0u);
    uint8_t start = (uint8_t)((mask & NES_BTN_START)  != 0u);
    uint8_t b_btn = (uint8_t)((mask & NES_BTN_B)      != 0u);
    uint8_t a_btn = (uint8_t)((mask & NES_BTN_A)      != 0u);

    draw_dpad_state(ox, oy, mask,
                    NES_BTN_UP, NES_BTN_DOWN, NES_BTN_LEFT, NES_BTN_RIGHT);

    puts_at((uint8_t)(ox + 13u), (uint8_t)(oy + 5u), sel   ? "[#]" : "[ ]");
    puts_at((uint8_t)(ox + 18u), (uint8_t)(oy + 5u), start ? "[#]" : "[ ]");

    puts_at((uint8_t)(ox + 24u), (uint8_t)(oy + 5u), b_btn ? "[B]" : "(B)");
    puts_at((uint8_t)(ox + 28u), (uint8_t)(oy + 5u), a_btn ? "[A]" : "(A)");
}

static void draw_snes_pad_state(uint8_t ox, uint8_t oy, uint16_t mask) {
    uint8_t sel   = (uint8_t)((mask & SNES_BTN_SELECT) != 0u);
    uint8_t start = (uint8_t)((mask & SNES_BTN_START)  != 0u);
    uint8_t b_btn = (uint8_t)((mask & SNES_BTN_B)      != 0u);
    uint8_t y_btn = (uint8_t)((mask & SNES_BTN_Y)      != 0u);
    uint8_t a_btn = (uint8_t)((mask & SNES_BTN_A)      != 0u);
    uint8_t x_btn = (uint8_t)((mask & SNES_BTN_X)      != 0u);
    uint8_t l_btn = (uint8_t)((mask & SNES_BTN_L)      != 0u);
    uint8_t r_btn = (uint8_t)((mask & SNES_BTN_R)      != 0u);

    /* Shoulders */
    puts_at((uint8_t)(ox + 5u),  (uint8_t)(oy + 1u), l_btn ? "[L]" : "(L)");
    puts_at((uint8_t)(ox + 26u), (uint8_t)(oy + 1u), r_btn ? "[R]" : "(R)");

    /* D-Pad */
    draw_dpad_state(ox, oy, mask,
                    SNES_BTN_UP, SNES_BTN_DOWN, SNES_BTN_LEFT, SNES_BTN_RIGHT);

    /* SELECT / START */
    puts_at((uint8_t)(ox + 13u), (uint8_t)(oy + 5u), sel   ? "[#]" : "[ ]");
    puts_at((uint8_t)(ox + 18u), (uint8_t)(oy + 5u), start ? "[#]" : "[ ]");

    /* X / Y / A / B diamond */
    puts_at((uint8_t)(ox + 26u), (uint8_t)(oy + 4u), x_btn ? "[X]" : "(X)");
    puts_at((uint8_t)(ox + 23u), (uint8_t)(oy + 6u), y_btn ? "[Y]" : "(Y)");
    puts_at((uint8_t)(ox + 29u), (uint8_t)(oy + 6u), a_btn ? "[A]" : "(A)");
    puts_at((uint8_t)(ox + 26u), (uint8_t)(oy + 8u), b_btn ? "[B]" : "(B)");
}

static void draw_screen(uint8_t mode) {
    c_clear(' ');

    if (mode == MODE_SNES) {
        puts_at(2u, 1u, "TIMMY65 SNES PAD VIEWER");
    } else {
        puts_at(2u, 1u, "TIMMY65 NES PAD VIEWER");
    }

    puts_at(2u, 2u, "Bank: GPIO");
    putc_at(12u, 2u, (char)('0' + (CONTROLLER_BANK & 3u)));
    puts_at(18u, 2u, "[s] Switch NES/SNES   [q] Quit");

    draw_controller_frame(2u,  4u, "PAD 1 (DATA1)", mode);
    draw_controller_frame(40u, 4u, "PAD 2 (DATA2)", mode);

    puts_at(2u, 17u, "RAW P1: 0x");
    puts_at(2u, 18u, "RAW P2: 0x");

    if (mode == MODE_SNES) {
        puts_at(2u, 20u, "Bits: 11=R 10=L 9=X 8=A 7=Rt 6=Lt 5=Dn 4=Up 3=ST 2=SEL 1=Y 0=B");
    } else {
        puts_at(2u, 20u, "Bits: 7=R 6=L 5=D 4=U 3=ST 2=SEL 1=B 0=A");
    }
}

static void draw_pad(uint8_t ox, uint8_t oy, uint16_t raw, uint8_t mode) {
    if (mode == MODE_SNES) {
        draw_snes_pad_state(ox, oy, raw);
    } else {
        draw_nes_pad_state(ox, oy, raw);
    }
}

int main(void) {
    uint8_t mode = MODE_NES;
    uint8_t force_redraw = 1u;
    uint16_t p1_prev = 0u;
    uint16_t p2_prev = 0u;

    controller_init(CONTROLLER_BANK);
    draw_screen(mode);

    for (;;) {
        uint8_t key;
        uint16_t p1, p2;

        wait_vsync_poll();

        key = poll_uart_key();
        if (key == 'q' || key == 'Q') {
            c_clear(' ');
            c_gotoxy(0u, 0u);
            return 0;
        }
        if (key == 's' || key == 'S') {
            mode = (mode == MODE_NES) ? MODE_SNES : MODE_NES;
            draw_screen(mode);
            force_redraw = 1u;
        }

        controller_poll_update(CONTROLLER_BANK);

        if (mode == MODE_SNES) {
            p1 = pad1_state;
            p2 = pad2_state;
        } else {
            p1 = (uint16_t)(pad1_state & 0x00FFu);
            p2 = (uint16_t)(pad2_state & 0x00FFu);
        }

        if (force_redraw || p1 != p1_prev) {
            draw_pad(2u, 4u, p1, mode);
            c_gotoxy(12u, 17u);
            if (mode == MODE_SNES) {
                put_hex16(p1);
            } else {
                c_put_hex8((uint8_t)p1);
            }
            p1_prev = p1;
        }

        if (force_redraw || p2 != p2_prev) {
            draw_pad(40u, 4u, p2, mode);
            c_gotoxy(12u, 18u);
            if (mode == MODE_SNES) {
                put_hex16(p2);
            } else {
                c_put_hex8((uint8_t)p2);
            }
            p2_prev = p2;
        }

        force_redraw = 0u;
    }
}