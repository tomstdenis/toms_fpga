#include <stdint.h>
#include "timmy65.h"

#define BOARD_W 10
#define BOARD_H 20
#define FIELD_X 2
#define FIELD_Y 3

static uint8_t board[BOARD_H][BOARD_W];

static uint16_t shape;
static char piece_char;
static int16_t px, py;

static uint16_t score;
static uint16_t line_count;
static uint8_t level;
static uint8_t paused;
static uint8_t game_over;
static uint8_t dirty;
static uint8_t exit_count;

static uint16_t rng_state = 0x1D0F;

/* 4x4 piece masks, indexed by r * 4 + c. */
static const uint16_t base_shapes[7] = {
    0x00F0, /* I */
    0x0660, /* O */
    0x0270, /* T */
    0x0360, /* S */
    0x0630, /* Z */
    0x0470, /* J */
    0x0170  /* L */
};

static const char piece_chars[] = "IOTSZJL";
static const uint16_t line_points[5] = { 0, 100, 300, 500, 800 };

/* ------------------------------------------------------------------------- */
/* Text display helpers                                                       */
/* ------------------------------------------------------------------------- */

static void put_char(uint8_t x, uint8_t y, char c)
{
    VGA_MEM[(uint16_t)y * VGA_COLS + x] = (uint8_t)c;
}

static void put_text(uint8_t x, uint8_t y, const char *s)
{
    while (*s != '\0') {
        put_char(x++, y, *s++);
    }
}

static void draw_dec(uint8_t x, uint8_t y, uint16_t value, uint8_t width)
{
    char buf[6];
    uint8_t i;

    for (i = 0; i < width; ++i) {
        buf[i] = ' ';
    }
    buf[width] = '\0';

    i = 0;
    do {
        if (i < width) {
            buf[width - 1 - i] = (char)('0' + (value % 10u));
        }
        value = (uint16_t)(value / 10u);
        ++i;
    } while (value != 0 && i < width);

    put_text(x, y, buf);
}

static void draw_border(void)
{
    uint8_t i;

    for (i = 0; i < 20; ++i) {
        put_char(FIELD_X + i, FIELD_Y - 1, '-');
        put_char(FIELD_X + i, FIELD_Y + 40, '-');
    }

    for (i = 0; i < 40; ++i) {
        put_char(FIELD_X - 1, FIELD_Y + i, '|');
        put_char(FIELD_X + 20, FIELD_Y + i, '|');
    }

    put_char(FIELD_X - 1, FIELD_Y - 1, '+');
    put_char(FIELD_X + 20, FIELD_Y - 1, '+');
    put_char(FIELD_X - 1, FIELD_Y + 40, '+');
    put_char(FIELD_X + 20, FIELD_Y + 40, '+');
}

static void draw_static(void)
{
    c_clear(' ');

    put_text(2, 0, "TIMMY65 TETRIS");

    put_text(26, 2, "LEFT/RIGHT: MOVE");
    put_text(26, 3, "DOWN: SOFT DROP");
    put_text(26, 4, "UP/NES A: ROTATE");
    put_text(26, 5, "START: PAUSE");
    put_text(26, 6, "SELECT: RESTART");
    put_text(26, 22, "HOLD NES B: EXIT");

    put_text(26, 8, "SCORE");
    put_text(26, 11, "LINES");
    put_text(26, 14, "LEVEL");

    draw_border();
}

static void draw_cell(uint8_t col, uint8_t row, char ch)
{
    uint8_t x = (uint8_t)(FIELD_X + col * 2);
    uint8_t y = (uint8_t)(FIELD_Y + row * 2);

    /* Each logical cell is a 2x2 character block. */
    put_char(x, y, ch);
    put_char((uint8_t)(x + 1), y, ch);
    put_char(x, (uint8_t)(y + 1), ch);
    put_char((uint8_t)(x + 1), (uint8_t)(y + 1), ch);
}

/* ------------------------------------------------------------------------- */
/* Game logic                                                                 */
/* ------------------------------------------------------------------------- */

static uint8_t collides(uint16_t mask, int16_t x, int16_t y)
{
    uint8_t r, c;

    for (r = 0; r < 4; ++r) {
        for (c = 0; c < 4; ++c) {
            if (mask & (uint16_t)(1u << (r * 4 + c))) {
                int16_t bx = x + c;
                int16_t by = y + r;

                if (bx < 0 || bx >= BOARD_W || by < 0 || by >= BOARD_H) {
                    return 1;
                }

                if (board[(uint8_t)by][(uint8_t)bx] != 0) {
                    return 1;
                }
            }
        }
    }

    return 0;
}

static uint8_t next_random(void)
{
    /* 16-bit LCG; only called when spawning a piece. */
    rng_state = (uint16_t)(rng_state * 25173u + 13849u);
    return (uint8_t)(rng_state >> 8);
}

static void spawn_piece(void)
{
    uint8_t p = (uint8_t)(next_random() % 7u);

    shape = base_shapes[p];
    piece_char = piece_chars[p];
    px = 3;
    py = 0;

    if (collides(shape, px, py)) {
        game_over = 1;
    }

    dirty = 1;
}

static void reset_game(void)
{
    uint8_t r, c;

    for (r = 0; r < BOARD_H; ++r) {
        for (c = 0; c < BOARD_W; ++c) {
            board[r][c] = 0;
        }
    }

    score = 0;
    line_count = 0;
    level = 1;
    paused = 0;
    game_over = 0;

    spawn_piece();
}

static uint16_t rotate_cw(uint16_t m)
{
    uint8_t r, c;
    uint16_t out = 0;

    for (r = 0; r < 4; ++r) {
        for (c = 0; c < 4; ++c) {
            if (m & (uint16_t)(1u << (r * 4 + c))) {
                out |= (uint16_t)(1u << (c * 4 + (3 - r)));
            }
        }
    }

    return out;
}

static void rotate_piece(void)
{
    uint16_t next = rotate_cw(shape);

    if (!collides(next, px, py)) {
        shape = next;
    } else if (!collides(next, (int16_t)(px - 1), py)) {
        --px;
        shape = next;
    } else if (!collides(next, (int16_t)(px + 1), py)) {
        ++px;
        shape = next;
    } else if (!collides(next, px, (int16_t)(py - 1))) {
        --py;
        shape = next;
    } else {
        return;
    }

    dirty = 1;
}

static void move_left(void)
{
    if (!collides(shape, (int16_t)(px - 1), py)) {
        --px;
        dirty = 1;
    }
}

static void move_right(void)
{
    if (!collides(shape, (int16_t)(px + 1), py)) {
        ++px;
        dirty = 1;
    }
}

static uint8_t step_down(void)
{
    if (collides(shape, px, (int16_t)(py + 1))) {
        return 0;
    }

    ++py;
    dirty = 1;
    return 1;
}

static uint8_t row_full(uint8_t r)
{
    uint8_t c;

    for (c = 0; c < BOARD_W; ++c) {
        if (board[r][c] == 0) {
            return 0;
        }
    }

    return 1;
}

static uint8_t clear_lines(void)
{
    uint8_t r = BOARD_H - 1;
    uint8_t cleared = 0;
    uint8_t i, c;

    for (;;) {
        if (row_full(r)) {
            for (i = r; i > 0; --i) {
                for (c = 0; c < BOARD_W; ++c) {
                    board[i][c] = board[i - 1][c];
                }
            }

            for (c = 0; c < BOARD_W; ++c) {
                board[0][c] = 0;
            }

            ++cleared;
            /* Check the same row again: another full row may have shifted in. */
        } else {
            if (r == 0) {
                break;
            }
            --r;
        }
    }

    return cleared;
}

static void lock_piece(void)
{
    uint8_t r, c;
    uint8_t cleared;
    uint16_t add;

    for (r = 0; r < 4; ++r) {
        for (c = 0; c < 4; ++c) {
            if (shape & (uint16_t)(1u << (r * 4 + c))) {
                board[(uint8_t)(py + r)][(uint8_t)(px + c)] =
                    (uint8_t)piece_char;
            }
        }
    }

    cleared = clear_lines();

    if (cleared != 0) {
        if (line_count > 999u - cleared) {
            line_count = 999;
        } else {
            line_count = (uint16_t)(line_count + cleared);
        }

        level = (uint8_t)(line_count / 10u + 1u);
        if (level > 9) {
            level = 9;
        }

        add = (uint16_t)(line_points[cleared] * level);

        if (score > (uint16_t)(0xFFFFu - add)) {
            score = 0xFFFFu;
        } else {
            score = (uint16_t)(score + add);
        }
    }

    spawn_piece();
    dirty = 1;
}

static uint8_t gravity_interval_frames(void)
{
    uint16_t ms =
        (uint16_t)(800u - (uint16_t)(level - 1u) * 70u);

    if (ms < 100u) {
        ms = 100u;
    }

    /* The main loop runs every 50 ms. */
    return (uint8_t)((ms + 49u) / 50u);
}

/* ------------------------------------------------------------------------- */
/* Timer and rendering                                                        */
/* ------------------------------------------------------------------------- */

static void wait_ms(uint16_t ms)
{
    while (ms > 0) {
        while ((INT_PENDING & INT_TIMER_MASK) == 0) {
            /* Poll the timer; interrupts do not need to be enabled. */
        }

        INT_PENDING = INT_TIMER_MASK; /* Write-one-to-clear. */
        --ms;
    }
}

static void draw_status(void)
{
    draw_dec(26, 9, score, 5);
    draw_dec(26, 12, line_count, 3);
    draw_dec(26, 15, level, 2);

    put_text(26, 18, "                    ");
    put_text(26, 19, "                    ");

    if (game_over) {
        put_text(26, 18, "GAME OVER");
        put_text(26, 19, "START/SELECT: RESET");
    } else if (paused) {
        put_text(26, 18, "PAUSED");
    }
}

static void render_all(void)
{
    uint8_t r, c;

    for (r = 0; r < BOARD_H; ++r) {
        for (c = 0; c < BOARD_W; ++c) {
            char ch = (char)board[r][c];

            if (ch == 0) {
                ch = ' ';
            }

            draw_cell(c, r, ch);
        }
    }

    if (!game_over) {
        for (r = 0; r < 4; ++r) {
            for (c = 0; c < 4; ++c) {
                if (shape & (uint16_t)(1u << (r * 4 + c))) {
                    draw_cell((uint8_t)(px + c),
                              (uint8_t)(py + r),
                              piece_char);
                }
            }
        }
    }

    draw_status();
}

/* ------------------------------------------------------------------------- */
/* Main                                                                       */
/* ------------------------------------------------------------------------- */

int main(void)
{
    uint16_t prev_pad = 0;
    uint8_t gravity_count = 0;
    uint8_t repeat_toggle = 0;

    controller_init(3);
    TIMER_SET_RELOAD((uint16_t)(CPU_FREQ_HZ / 1000UL));

    draw_static();
    reset_game();
    render_all();
    dirty = 0;

    for (;;) {
        uint16_t pad;
        uint16_t pressed;

        wait_ms(50); /* 20 Hz game/input loop. */
        controller_poll_update(3);

        pad = pad1_state;
        pressed = (uint16_t)(pad & (uint16_t)~prev_pad);
        prev_pad = pad;
        repeat_toggle = (uint8_t)!repeat_toggle;

        if (pressed & NES_BTN_SELECT) {
            reset_game();
            gravity_count = 0;
        } else if (pressed & NES_BTN_START) {
            if (game_over) {
                reset_game();
                gravity_count = 0;
            } else {
                paused = (uint8_t)!paused;
                dirty = 1;
            }
        }

        /* Hold NES B for approximately one second to exit. */
        if (pad & NES_BTN_B) {
            ++exit_count;

            if (exit_count >= 20u) { /* 20 * 50 ms = 1 second */
                c_clear(' ');
                c_gotoxy(0, 0);
                c_puts("Goodbye!");
                return 0;
            }
        } else {
            exit_count = 0;
        }
        if (!paused && !game_over) {
            if (pressed & (NES_BTN_UP | NES_BTN_A)) { // NES button A
                rotate_piece();
            }

            /* Left has priority if both directions are held. */
            if (pad & NES_BTN_LEFT) {
                if ((pressed & NES_BTN_LEFT) || !repeat_toggle) {
                    move_left();
                }
            } else if (pad & NES_BTN_RIGHT) {
                if ((pressed & NES_BTN_RIGHT) || !repeat_toggle) {
                    move_right();
                }
            }

            if (pad & NES_BTN_DOWN) {
                gravity_count = 0;

                if (!step_down()) {
                    lock_piece();
                }
            } else {
                ++gravity_count;

                if (gravity_count >= gravity_interval_frames()) {
                    gravity_count = 0;

                    if (!step_down()) {
                        lock_piece();
                    }
                }
            }
        }

        if (dirty) {
            render_all();
            dirty = 0;
        }
    }

    return 0;
}
