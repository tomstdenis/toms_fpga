/*
 * Self-Playing CP437 Breakout for timmy65 (65C02 / cc65)
 * Uses timmy65.h (80x50 VGA_MEM), INT_PENDING timer pacing, non-blocking
 * UART 'q' quit, and 8.8 fixed-point ball physics.
 */

#include <stdint.h>
#include "timmy65.h"

/* --- CP437 Glyphs --- */
#define CH_EMPTY        ' '
#define CH_WALL_H       0xCDu /* ═ */
#define CH_WALL_V       0xBAu /* ║ */
#define CH_CORN_TL      0xC9u /* ╔ */
#define CH_CORN_TR      0xBBu /* ╗ */
#define CH_PADDLE       0xDBu /* █ */
#define CH_BALL         0xFEu /* ■ */

static const uint8_t brick_glyphs[4] = {
    0xDBu, /* █ */
    0xB2u, /* ▓ */
    0xB1u, /* ▒ */
    0xB0u  /* ░ */
};

/* --- Playfield layout inside 80x50 --- */
#define FIELD_X0        10u
#define FIELD_W         60u
#define FIELD_X1        (FIELD_X0 + FIELD_W - 1u) /* 69 */
#define FIELD_Y0        2u
#define FIELD_Y1        (VGA_ROWS - 2u)             /* 48 */

/* 11 * (4 + 1) - 1 = 54 chars -> cols 12..66 inside borders 10..69 */
#define BRICK_COLS      11u
#define BRICK_ROWS      4u
#define BRICK_W         4u
#define BRICK_GAP       1u
#define BRICK_X0        (FIELD_X0 + 2u)
#define BRICK_Y0        (FIELD_Y0 + 3u)

#define PADDLE_W        13u
#define PADDLE_Y        (FIELD_Y1 - 2u)

#define FRAME_RELOAD_INIT 0xFFFFu
#define FRAME_DIV         3u      /* finer steps now that ball uses Q8.8 */

/* 8.8 fixed-point ball velocities (cells per frame step) */
#define BALL_VX_FLAT    0x00B0  /* ~0.69 */
#define BALL_VX_ANGLED  0x0100  /* ~1.00 */
#define BALL_VY_BASE    0x00D0  /* ~0.81 */

static int16_t clamp_abs16(int16_t v, int16_t max_abs) {
    if (v > max_abs)  return max_abs;
    if (v < -max_abs) return -max_abs;
    return v;
}

static uint8_t bricks[BRICK_ROWS][BRICK_COLS];
static uint8_t bricks_left;
static uint16_t score;
static uint16_t high_score;

/* Ball state in Q8.8 fixed point */
static int16_t ball_x_fp;
static int16_t ball_y_fp;
static int16_t ball_vx;
static int16_t ball_vy;
static uint8_t ball_cell_x;
static uint8_t ball_cell_y;

static int8_t paddle_x;
static uint8_t ai_skip_div;

static void poke(uint8_t x, uint8_t y, uint8_t ch) {
    *vga_cell_ptr(x, y) = ch;
}

static void put_u16_at(uint8_t x, uint8_t y, uint16_t val) {
    char buf[6];
    uint8_t i = 5u;
    buf[5] = '\0';
    do {
        --i;
        buf[i] = (char)('0' + (val % 10u));
        val /= 10u;
    } while (i > 0u);
    c_gotoxy(x, y);
    c_puts(buf);
}

static uint8_t poll_quit(void) {
    if (UART_STATUS & UART_STATUS_RX_READY) {
        uint8_t ch = UART_DATA;
        if (ch == 'q' || ch == 'Q') {
            return 1u;
        }
    }
    return 0u;
}

static uint8_t wait_frame(void) {
    uint8_t div;
    for (div = 0u; div < FRAME_DIV; ++div) {
        while ((INT_PENDING & INT_TIMER_MASK) == 0u) {
            if (poll_quit()) {
                return 1u;
            }
        }
        INT_PENDING = INT_TIMER_MASK;
        TIMER_SET_RELOAD(FRAME_RELOAD_INIT);
        if (poll_quit()) {
            return 1u;
        }
    }
    return 0u;
}

static void draw_border(void) {
    uint8_t x, y;
    poke(FIELD_X0, FIELD_Y0, CH_CORN_TL);
    poke(FIELD_X1, FIELD_Y0, CH_CORN_TR);
    for (x = FIELD_X0 + 1u; x < FIELD_X1; ++x) {
        poke(x, FIELD_Y0, CH_WALL_H);
    }
    for (y = FIELD_Y0 + 1u; y <= FIELD_Y1; ++y) {
        poke(FIELD_X0, y, CH_WALL_V);
        poke(FIELD_X1, y, CH_WALL_V);
    }
}

static void draw_brick_span(uint8_t r, uint8_t c, uint8_t ch) {
    uint8_t x0 = (uint8_t)(BRICK_X0 + c * (BRICK_W + BRICK_GAP));
    uint8_t y  = (uint8_t)(BRICK_Y0 + r);
    uint8_t i;
    for (i = 0u; i < BRICK_W; ++i) {
        poke((uint8_t)(x0 + i), y, ch);
    }
}

static void draw_paddle_span(int8_t px, uint8_t ch) {
    uint8_t i;
    for (i = 0u; i < PADDLE_W; ++i) {
        poke((uint8_t)(px + (int8_t)i), PADDLE_Y, ch);
        poke((uint8_t)(px + (int8_t)i), (uint8_t)(PADDLE_Y + 1u), ch);
    }
}

static void update_hud(void) {
    c_gotoxy(FIELD_X0, 0u);
    c_puts("TIMMY65 BREAKOUT  SCORE:");
    put_u16_at(FIELD_X0 + 25u, 0u, score);
    c_gotoxy(FIELD_X0 + 33u, 0u);
    c_puts("HI:");
    put_u16_at(FIELD_X0 + 37u, 0u, high_score);
    c_gotoxy(FIELD_X0 + 45u, 0u);
    c_puts("[Q]QUIT");
}

static void reset_level(void) {
    uint8_t r, c;
    c_clear(CH_EMPTY);
    draw_border();

    bricks_left = 0u;
    for (r = 0u; r < BRICK_ROWS; ++r) {
        for (c = 0u; c < BRICK_COLS; ++c) {
            bricks[r][c] = 1u;
            draw_brick_span(r, c, brick_glyphs[r]);
            ++bricks_left;
        }
    }

    paddle_x    = (int8_t)(FIELD_X0 + (FIELD_W - PADDLE_W) / 2u);
    ball_cell_x = (uint8_t)(FIELD_X0 + FIELD_W / 2u);
    ball_cell_y = (uint8_t)(PADDLE_Y - 1u);
    ball_x_fp   = (int16_t)((uint16_t)ball_cell_x << 8);
    ball_y_fp   = (int16_t)((uint16_t)ball_cell_y << 8);
    ball_vx     = BALL_VX_FLAT;
    ball_vy     = -BALL_VY_BASE;

    draw_paddle_span(paddle_x, CH_PADDLE);
    poke(ball_cell_x, ball_cell_y, CH_BALL);
    update_hud();
}

static void ai_move_paddle(void) {
    int8_t target_x;
    int8_t old_x = paddle_x;

    ++ai_skip_div;
    if ((ai_skip_div % 11u) == 0u) {
        return;
    }

    if (ball_vy > 0) {
        target_x = (int8_t)((int8_t)ball_cell_x - (int8_t)(PADDLE_W / 2u));
    } else {
        target_x = (int8_t)(FIELD_X0 + (FIELD_W - PADDLE_W) / 2u);
    }

    if (paddle_x < target_x) ++paddle_x;
    else if (paddle_x > target_x) --paddle_x;

    if (paddle_x <= (int8_t)FIELD_X0) paddle_x = (int8_t)(FIELD_X0 + 1u);
    if (paddle_x + (int8_t)PADDLE_W >= (int8_t)FIELD_X1) {
        paddle_x = (int8_t)(FIELD_X1 - PADDLE_W);
    }

    if (paddle_x != old_x) {
        draw_paddle_span(old_x, CH_EMPTY);
        draw_paddle_span(paddle_x, CH_PADDLE);
        /* Keep ball visible if paddle sweeps across its cell */
        if (ball_cell_y == PADDLE_Y || ball_cell_y == (uint8_t)(PADDLE_Y + 1u)) {
            poke(ball_cell_x, ball_cell_y, CH_BALL);
        }
    }
}

static void step_ball(void) {
    int16_t nx_fp = ball_x_fp + ball_vx;
    int16_t ny_fp = ball_y_fp + ball_vy;
    uint8_t nx    = (uint8_t)(nx_fp >> 8);
    uint8_t ny    = (uint8_t)(ny_fp >> 8);

    /* Side walls */
    if (nx <= FIELD_X0) {
        nx_fp = (int16_t)((FIELD_X0 + 1u) << 8);
        ball_vx = -ball_vx;
        nx = (uint8_t)(nx_fp >> 8);
    } else if (nx >= FIELD_X1) {
        nx_fp = (int16_t)((FIELD_X1 - 1u) << 8);
        ball_vx = -ball_vx;
        nx = (uint8_t)(nx_fp >> 8);
    }

    /* Top wall */
    if (ny <= FIELD_Y0) {
        ny_fp = (int16_t)((FIELD_Y0 + 1u) << 8);
        ball_vy = -ball_vy;
        ny = (uint8_t)(ny_fp >> 8);
    }

    /* Brick collision */
    if (ny >= BRICK_Y0 && ny < (BRICK_Y0 + BRICK_ROWS) && nx >= BRICK_X0) {
        uint8_t rel_x    = (uint8_t)(nx - BRICK_X0);
        uint8_t col      = (uint8_t)(rel_x / (BRICK_W + BRICK_GAP));
        uint8_t in_brick = (uint8_t)(rel_x % (BRICK_W + BRICK_GAP));
        uint8_t row      = (uint8_t)(ny - BRICK_Y0);

        if (col < BRICK_COLS && in_brick < BRICK_W && bricks[row][col]) {
            bricks[row][col] = 0u;
            draw_brick_span(row, col, CH_EMPTY);
            --bricks_left;
            score += (uint16_t)(BRICK_ROWS - row) * 10u;
            if (score > high_score) high_score = score;

            ball_vy = -ball_vy;
            ny_fp = ball_y_fp + ball_vy;
            ny = (uint8_t)(ny_fp >> 8);
            update_hud();
        }
    }

    /* Paddle collision with angled Q8.8 steering */
    if (ball_vy > 0 && ny == PADDLE_Y &&
        (int8_t)nx >= paddle_x && (int8_t)nx < (paddle_x + (int8_t)PADDLE_W)) {
        int8_t offset = (int8_t)nx - paddle_x;
        ball_vy = -BALL_VY_BASE;
        ny_fp = (int16_t)((PADDLE_Y - 1u) << 8);
        ny = (uint8_t)(ny_fp >> 8);

        if (offset < 3) {
            ball_vx = -BALL_VX_ANGLED;
        } else if (offset > (int8_t)(PADDLE_W - 4)) {
            ball_vx = BALL_VX_ANGLED;
        } else {
            ball_vx = (ball_vx < 0) ? -BALL_VX_FLAT : BALL_VX_FLAT;
        }
    }
    ball_vx = clamp_abs16(ball_vx, BALL_VX_ANGLED);
    ball_vy = clamp_abs16(ball_vy, BALL_VY_BASE);

    /* Bottom miss -> reset */
    if (ny >= FIELD_Y1) {
        poke(ball_cell_x, ball_cell_y, CH_EMPTY);
        score = 0u;
        reset_level();
        return;
    }

    if (nx != ball_cell_x || ny != ball_cell_y) {
        poke(ball_cell_x, ball_cell_y, CH_EMPTY);
        ball_cell_x = nx;
        ball_cell_y = ny;
        poke(ball_cell_x, ball_cell_y, CH_BALL);
    }

    ball_x_fp = nx_fp;
    ball_y_fp = ny_fp;

    if (bricks_left == 0u) {
        reset_level();
    }
}

int main(void) {
    score = 0u;
    high_score = 0u;
    ai_skip_div = 0u;

    INT_PENDING = INT_TIMER_MASK;
    TIMER_SET_RELOAD(FRAME_RELOAD_INIT);

    reset_level();

    for (;;) {
        if (wait_frame()) {
            break;
        }
        ai_move_paddle();
        step_ball();
    }

    c_clear(CH_EMPTY);
    c_gotoxy(0u, 0u);
    c_puts("Breakout exited.\n");
    return 0;
}