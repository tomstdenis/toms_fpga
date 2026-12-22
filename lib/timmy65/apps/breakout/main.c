/*
 * CP437 Breakout DELUXE for timmy65 (65C02 / cc65)
 *
 * Self-playing until you touch the keys.
 *   a / d   take over the paddle (AI resumes after ~10 s idle)
 *   p       pause          n   skip level          q   quit
 *
 * Capsules: M multiball  W wide paddle  F fireball  N safety net  L extra life
 */

#include <stdint.h>
#include "timmy65.h"

/* --- CP437 glyphs --- */
#define CH_EMPTY     ' '
#define CH_WALL_H    0xCDu /* double horizontal */
#define CH_WALL_V    0xBAu
#define CH_CORN_TL   0xC9u
#define CH_CORN_TR   0xBBu
#define CH_PADDLE    0xDBu /* full block */
#define CH_BALL      0xFEu
#define CH_FIREBALL  0x0Fu /* sun */
#define CH_DOT       0xFAu
#define CH_NET       0xC4u
#define CH_STEEL     0xF0u /* triple bar */
#define CH_BOMB      0x0Fu

/* --- Layout --- */
#define FIELD_X0     10u
#define FIELD_X1     69u
#define FIELD_Y0     2u
#define FIELD_Y1     48u
#define PADDLE_Y     46u
#define NET_Y        48u

#define BRICK_COLS   11u
#define BRICK_ROWS   8u
#define BRICKS       (BRICK_COLS * BRICK_ROWS)
#define BRICK_W      4u
#define BRICK_PITCH  5u
#define BRICK_X0     13u
#define BRICK_Y0     6u
#define NO_BRICK     0xFFu

#define B_STEEL      4u
#define B_BOMB       5u

/* --- Object pools --- */
#define MAX_BALLS    5u
#define MAX_PARTS    16u
#define MAX_CAPS     3u
#define MAX_DRAWN    (MAX_BALLS * 3u + MAX_PARTS + MAX_CAPS)

#define FRAME_RELOAD 0xFFFFu
#define FRAME_DIV    3u

#define HUMAN_FRAMES 500u
#define POWER_FRAMES 500u
#define STALL_FRAMES 400u   /* this long with no brick damage = a rut */

/* --- Levels: ' ' none, 1-3 hits, # steel, * bomb --- */
#define LEVELS 4u
static const char *const levels[LEVELS][BRICK_ROWS] = {
    { "33333333333", "22222222222", "11111*11111", "11111111111",
      "           ", "           ", "           ", "           " },
    { "     3     ", "    222    ", "   21*12   ", "  2111112  ",
      " 111*1*111 ", "11111111111", "           ", "           " },
    { "1*1     1*1", "111     111", "222 333 222", "    3*3    ",
      "222 333 222", "111     111", "1*1     1*1", "           " },
    { " 222   222 ", "2111* *1112", "31111111113", " 111111111 ",
      "  ##   ##  ", "   11*11   ", "    111    ", "     1     " }
};

/* paddle english: far left .. far right */
static const int16_t zone_vx[5] = { -0x100, -0xA8, 0x50, 0xA8, 0x100 };

static uint8_t brick[BRICKS];
static uint8_t fuse[BRICKS];
static uint8_t bricks_left, fuses_lit;
static uint16_t stall;

static uint8_t b_live[MAX_BALLS];
static int16_t b_x[MAX_BALLS], b_y[MAX_BALLS], b_vx[MAX_BALLS], b_vy[MAX_BALLS];
static uint8_t b_tx[MAX_BALLS], b_ty[MAX_BALLS]; /* one-step trail */
static uint8_t b_ox[MAX_BALLS], b_oy[MAX_BALLS]; /* two-step trail */

static uint8_t p_life[MAX_PARTS], p_x[MAX_PARTS], p_y[MAX_PARTS];
static int8_t  p_dx[MAX_PARTS], p_dy[MAX_PARTS];

static uint8_t cap_ch[MAX_CAPS], cap_x[MAX_CAPS], cap_y[MAX_CAPS];

static uint8_t drawn_x[MAX_DRAWN], drawn_y[MAX_DRAWN], drawn_n;

static uint8_t pad_x, pad_w, shown_x, shown_w;
static int8_t  aim;

static uint16_t score, high_score;
static uint8_t level, lives, net_up, shown_net, hud_dirty;
static uint16_t wide_t, fire_t, human_t;
static uint8_t tick, quit_flag, pause_flag, skip_flag;
static uint16_t rng = 0xACE1u;

static uint8_t rnd(void) {
    rng ^= rng << 7;
    rng ^= rng >> 9;
    rng ^= rng << 8;
    return (uint8_t)rng;
}

static void poke(uint8_t x, uint8_t y, uint8_t ch) {
    *vga_cell_ptr(x, y) = ch;
}

static void puts_at(uint8_t x, uint8_t y, const char *s) {
    c_gotoxy(x, y);
    c_puts(s);
}

static void put_num(uint8_t x, uint8_t y, uint16_t v, uint8_t digits) {
    while (digits) {
        --digits;
        poke((uint8_t)(x + digits), y, (uint8_t)('0' + v % 10u));
        v /= 10u;
    }
}

/* ---------------- input and timing ---------------- */

static void move_paddle_by(int8_t d) {
    int8_t x = (int8_t)(pad_x + d);
    if (x < (int8_t)(FIELD_X0 + 1u)) x = (int8_t)(FIELD_X0 + 1u);
    if (x > (int8_t)(FIELD_X1 - pad_w)) x = (int8_t)(FIELD_X1 - pad_w);
    pad_x = (uint8_t)x;
}

static void poll_input(void) {
    uint8_t ch;
    if ((UART_STATUS & UART_STATUS_RX_READY) == 0u) return;
    ch = UART_DATA;
    rng ^= (uint16_t)(ch + tick) << 3;     /* human timing = entropy */
    if (rng == 0u) rng = 0xACE1u;

    switch (ch | 0x20u) {
    case 'q': quit_flag = 1u; break;
    case 'p': pause_flag ^= 1u; break;
    case 'n': skip_flag = 1u; break;
    case 'a': human_t = HUMAN_FRAMES; hud_dirty = 1u; move_paddle_by(-3); break;
    case 'd': human_t = HUMAN_FRAMES; hud_dirty = 1u; move_paddle_by(3); break;
    }
}

static void wait_frame(void) {
    uint8_t div;
    for (div = 0u; div < FRAME_DIV; ++div) {
        while ((INT_PENDING & INT_TIMER_MASK) == 0u) poll_input();
        INT_PENDING = INT_TIMER_MASK;    /* ack; the reload is set once in main */
        poll_input();
    }
    ++tick;
}

static void delay_frames(uint8_t n) {
    while (n-- && !quit_flag) wait_frame();
}

/* ---------------- bricks ---------------- */

/* Which brick covers screen cell (x,y)? Gaps and empty slots: NO_BRICK. */
static uint8_t brick_at(uint8_t x, uint8_t y) {
    uint8_t rx, i;
    if (y < BRICK_Y0 || y >= BRICK_Y0 + BRICK_ROWS) return NO_BRICK;
    if (x < BRICK_X0 || x >= BRICK_X0 + BRICK_COLS * BRICK_PITCH) return NO_BRICK;
    rx = (uint8_t)(x - BRICK_X0);
    if (rx % BRICK_PITCH >= BRICK_W) return NO_BRICK;
    i = (uint8_t)((y - BRICK_Y0) * BRICK_COLS + rx / BRICK_PITCH);
    return brick[i] ? i : NO_BRICK;
}

static void draw_brick(uint8_t i) {
    uint8_t x = (uint8_t)(BRICK_X0 + (i % BRICK_COLS) * BRICK_PITCH);
    uint8_t y = (uint8_t)(BRICK_Y0 + i / BRICK_COLS);
    uint8_t n, ch;
    switch (brick[i]) {
    case 1u:      ch = 0xB0u; break;
    case 2u:      ch = 0xB2u; break;
    case 3u:      ch = 0xDBu; break;
    case B_STEEL: ch = CH_STEEL; break;
    case B_BOMB:  ch = 0xB1u; break;
    default:      ch = CH_EMPTY; break;
    }
    for (n = 0u; n < BRICK_W; ++n) poke((uint8_t)(x + n), y, ch);
    if (brick[i] == B_BOMB) {
        poke((uint8_t)(x + 1u), y, CH_BOMB);
        poke((uint8_t)(x + 2u), y, CH_BOMB);
    }
}

static void spawn_debris(uint8_t x, uint8_t y) {
    uint8_t i, n = 0u;
    for (i = 0u; i < MAX_PARTS && n < 4u; ++i) {
        if (p_life[i]) continue;
        p_life[i] = (uint8_t)(8u + (rnd() & 7u));
        p_x[i] = (uint8_t)(x + n);
        p_y[i] = y;
        p_dx[i] = (n < 2u) ? -1 : 1;
        p_dy[i] = (int8_t)((rnd() & 1u) - 1);
        ++n;
    }
}

static void spawn_capsule(uint8_t x, uint8_t y) {
    static const char kinds[8] = { 'M', 'M', 'W', 'W', 'F', 'N', 'N', 'L' };
    uint8_t i;
    for (i = 0u; i < MAX_CAPS; ++i) {
        if (cap_ch[i]) continue;
        cap_ch[i] = (uint8_t)kinds[rnd() & 7u];
        cap_x[i] = x;
        cap_y[i] = y;
        return;
    }
}

/* Remove brick i outright; bombs light their neighbours for a ripple. */
static void destroy_brick(uint8_t i) {
    uint8_t col = (uint8_t)(i % BRICK_COLS);
    uint8_t row = (uint8_t)(i / BRICK_COLS);
    uint8_t x = (uint8_t)(BRICK_X0 + col * BRICK_PITCH);
    uint8_t y = (uint8_t)(BRICK_Y0 + row);
    uint8_t r, c, n;
    uint8_t was = brick[i];

    if (!was) return;
    stall = 0u;
    brick[i] = 0u;
    fuse[i] = 0u;
    draw_brick(i);
    spawn_debris(x, y);
    if (was != B_STEEL) --bricks_left;
    score += 10u * (BRICK_ROWS - row);
    if (score > high_score) high_score = score;
    hud_dirty = 1u;

    if (was == B_BOMB) {
        for (r = (row ? row - 1u : 0u); r <= row + 1u && r < BRICK_ROWS; ++r) {
            for (c = (col ? col - 1u : 0u); c <= col + 1u && c < BRICK_COLS; ++c) {
                n = (uint8_t)(r * BRICK_COLS + c);
                if (brick[n] && !fuse[n]) {
                    fuse[n] = 4u;
                    ++fuses_lit;
                }
            }
        }
    } else if (rnd() < 45u) {
        spawn_capsule((uint8_t)(x + 1u), y);
    }
}

static void burn_fuses(void) {
    static uint8_t due[BRICKS];
    uint8_t i, n = 0u, left = 0u;
    if (!fuses_lit) return;
    for (i = 0u; i < BRICKS; ++i) {
        if (!fuse[i]) continue;
        if (--fuse[i] == 0u) due[n++] = i;
        else ++left;
    }
    fuses_lit = left;
    for (i = 0u; i < n; ++i) destroy_brick(due[i]); /* may light more */
}

/* ---------------- balls ---------------- */

static uint8_t ball_speed_y(void) {
    uint8_t l = level > 6u ? 6u : level;
    return (uint8_t)(0xB8u + l * 8u);       /* < 1 cell/frame: no tunnelling */
}

/* Small random change of angle so no trajectory can repeat exactly. */
static int16_t jitter(int16_t vx) {
    vx += (int16_t)(rnd() & 63u) - 32;
    if (vx > 0x100)  vx = 0x100;
    if (vx < -0x100) vx = -0x100;
    return vx;
}

static void launch_ball(uint8_t i, uint8_t x, uint8_t y, int16_t vx) {
    b_live[i] = 1u;
    b_x[i] = (int16_t)((x << 8) | 0x80u);
    b_y[i] = (int16_t)((y << 8) | 0x80u);
    b_vx[i] = vx;
    b_vy[i] = -(int16_t)ball_speed_y();
    b_tx[i] = b_ox[i] = x;
    b_ty[i] = b_oy[i] = y;
}

static void multiball(void) {
    uint8_t i, src;
    for (src = 0u; src < MAX_BALLS && !b_live[src]; ++src) {}
    if (src == MAX_BALLS) return;
    for (i = 0u; i < MAX_BALLS; ++i) {
        if (b_live[i]) continue;
        launch_ball(i, (uint8_t)(b_x[src] >> 8), (uint8_t)(b_y[src] >> 8),
                    zone_vx[rnd() & 3u]);
    }
}

/* vx that sends a ball from column x toward a random remaining brick. */
static int16_t aim_at_brick(uint8_t x, int16_t fallback) {
    uint8_t n, i = (uint8_t)(rnd() % BRICKS);
    int16_t dx, frames, vx;
    for (n = 0u; n < BRICKS; ++n) {
        if (brick[i] && brick[i] != B_STEEL) {
            dx = (int16_t)(BRICK_X0 + (i % BRICK_COLS) * BRICK_PITCH + 2u) - x;
            frames = (int16_t)((uint16_t)(PADDLE_Y - BRICK_Y0 - i / BRICK_COLS) << 8)
                     / ball_speed_y();
            vx = (int16_t)(dx * 256) / frames;
            return jitter(vx);
        }
        if (++i == BRICKS) i = 0u;
    }
    return fallback;
}

static void step_ball(uint8_t i) {
    uint8_t ox = (uint8_t)(b_x[i] >> 8);
    uint8_t oy = (uint8_t)(b_y[i] >> 8);
    int16_t nx_fp = b_x[i] + b_vx[i];
    int16_t ny_fp = b_y[i] + b_vy[i];
    uint8_t nx = (uint8_t)(nx_fp >> 8);
    uint8_t ny = (uint8_t)(ny_fp >> 8);
    uint8_t hit, off;

    if (nx <= FIELD_X0 || nx >= FIELD_X1) {
        b_vx[i] = -b_vx[i];
        nx_fp = b_x[i];
        nx = ox;
    }
    if (ny <= FIELD_Y0) {
        b_vy[i] = -b_vy[i];
        ny_fp = b_y[i];
        ny = oy;
    }

    hit = brick_at(nx, ny);
    if (hit != NO_BRICK) {
        if (fire_t && brick[hit] != B_STEEL) {
            destroy_brick(hit);               /* plough straight through */
        } else {
            if (brick[hit] == B_STEEL) {
                b_vx[i] = jitter(b_vx[i]);    /* don't ping off steel forever */
            } else if (brick[hit] == 2u || brick[hit] == 3u) {
                --brick[hit];
                stall = 0u;
                            draw_brick(hit);
                score += 5u;
                hud_dirty = 1u;
            } else {
                destroy_brick(hit);
            }
            if (ny != oy) b_vy[i] = -b_vy[i]; /* hit top/bottom face */
            else          b_vx[i] = -b_vx[i]; /* hit an end */
            nx_fp = b_x[i];
            ny_fp = b_y[i];
            nx = ox;
            ny = oy;
        }
    }

    if (b_vy[i] > 0 && ny == PADDLE_Y && nx >= pad_x && nx < pad_x + pad_w) {
        off = (uint8_t)(((nx - pad_x) * 5u) / pad_w);
        b_vx[i] = zone_vx[off];
        if (off == 2u && (rnd() & 1u)) b_vx[i] = -b_vx[i];
        b_vx[i] = jitter(b_vx[i]);
        if (stall >= STALL_FRAMES) b_vx[i] = aim_at_brick(nx, b_vx[i]);
        b_vy[i] = -(int16_t)ball_speed_y();
        ny_fp = b_y[i];
        ny = oy;
        aim = (int8_t)((rnd() % 11u) - 5);    /* AI picks its next shot */
    }

    if (ny >= NET_Y && net_up) {
        net_up = 0u;
        hud_dirty = 1u;
        b_vy[i] = -b_vy[i];
        ny_fp = b_y[i];
        ny = oy;
    } else if (ny >= FIELD_Y1) {
        b_live[i] = 0u;
        return;
    }

    if (nx != ox || ny != oy) {
        b_ox[i] = b_tx[i];
        b_oy[i] = b_ty[i];
        b_tx[i] = ox;
        b_ty[i] = oy;
    }
    b_x[i] = nx_fp;
    b_y[i] = ny_fp;
}

/* Count brick-less frames; every so often, knock all balls off their path. */
static void break_rut(void) {
    uint8_t i;
    if (++stall % STALL_FRAMES) return;
    for (i = 0u; i < MAX_BALLS; ++i) {
        if (b_live[i]) b_vx[i] = jitter(b_vx[i]);
    }
    aim = (int8_t)((rnd() % 11u) - 5);
}

/* ---------------- paddle, capsules, debris ---------------- */

static void ai_move_paddle(void) {
    uint8_t i, y, best = 0u, tx = 40u;

    if (tick % 11u == 0u) return;            /* AI is slightly fallible */

    for (i = 0u; i < MAX_BALLS; ++i) {
        if (!b_live[i] || b_vy[i] <= 0) continue;
        y = (uint8_t)(b_y[i] >> 8);
        if (y > best) {
            best = y;
            tx = (uint8_t)(b_x[i] >> 8);
        }
    }
    if (best < 30u) {                         /* time to go shopping */
        for (i = 0u; i < MAX_CAPS; ++i) {
            if (cap_ch[i] && cap_y[i] > 24u) tx = cap_x[i];
        }
    }
    tx = (uint8_t)(tx - pad_w / 2u + aim);
    if ((int8_t)pad_x < (int8_t)tx) move_paddle_by(1);
    else if ((int8_t)pad_x > (int8_t)tx) move_paddle_by(-1);
}

static void collect(uint8_t kind) {
    switch (kind) {
    case 'M': multiball(); break;
    case 'W': wide_t = POWER_FRAMES; pad_w = 21u; move_paddle_by(-4); break;
    case 'F': fire_t = POWER_FRAMES / 2u; break;
    case 'N': net_up = 1u; break;
    case 'L': if (lives < 9u) ++lives; break;
    }
    score += 50u;
    if (score > high_score) high_score = score;
    hud_dirty = 1u;
}

static void step_capsules(void) {
    uint8_t i;
    if (tick & 3u) return;
    for (i = 0u; i < MAX_CAPS; ++i) {
        if (!cap_ch[i]) continue;
        ++cap_y[i];
        if (cap_y[i] == PADDLE_Y && cap_x[i] >= pad_x && cap_x[i] < pad_x + pad_w) {
            collect(cap_ch[i]);
            cap_ch[i] = 0u;
        } else if (cap_y[i] >= FIELD_Y1) {
            cap_ch[i] = 0u;
        }
    }
}

static void step_debris(void) {
    uint8_t i;
    if (tick & 1u) return;
    for (i = 0u; i < MAX_PARTS; ++i) {
        if (!p_life[i]) continue;
        --p_life[i];
        p_x[i] = (uint8_t)(p_x[i] + p_dx[i]);
        p_y[i] = (uint8_t)(p_y[i] + p_dy[i]);
        if ((p_life[i] & 3u) == 0u) ++p_dy[i];  /* gravity */
        if (p_x[i] <= FIELD_X0 || p_x[i] >= FIELD_X1 ||
            p_y[i] <= FIELD_Y0 || p_y[i] >= FIELD_Y1) p_life[i] = 0u;
    }
}

/* ---------------- rendering ---------------- */

/* Sprites only ever land on empty cells, so erasing is just writing a space. */
static void sprite(uint8_t x, uint8_t y, uint8_t ch) {
    if (brick_at(x, y) != NO_BRICK) return;
    if ((y == PADDLE_Y || y == PADDLE_Y + 1u) && x >= pad_x && x < pad_x + pad_w) return;
    if (y == NET_Y && net_up) return;
    poke(x, y, ch);
    drawn_x[drawn_n] = x;
    drawn_y[drawn_n] = y;
    ++drawn_n;
}

static void erase_sprites(void) {
    while (drawn_n) {
        --drawn_n;
        poke(drawn_x[drawn_n], drawn_y[drawn_n], CH_EMPTY);
    }
}

static void draw_paddle(void) {
    uint8_t x;
    if (pad_x == shown_x && pad_w == shown_w) return;
    for (x = shown_x; x < shown_x + shown_w; ++x) {
        if (x < pad_x || x >= pad_x + pad_w) {
            poke(x, PADDLE_Y, CH_EMPTY);
            poke(x, PADDLE_Y + 1u, CH_EMPTY);
        }
    }
    for (x = pad_x; x < pad_x + pad_w; ++x) {
        poke(x, PADDLE_Y, CH_PADDLE);
        poke(x, PADDLE_Y + 1u, CH_PADDLE);
    }
    shown_x = pad_x;
    shown_w = pad_w;
}

static void draw_net(void) {
    uint8_t x, ch;
    if (net_up == shown_net) return;
    ch = net_up ? CH_NET : CH_EMPTY;
    for (x = FIELD_X0 + 1u; x < FIELD_X1; ++x) poke(x, NET_Y, ch);
    shown_net = net_up;
}

static void draw_sprites(void) {
    uint8_t i;
    for (i = 0u; i < MAX_BALLS; ++i) {
        if (b_live[i]) {
            sprite((uint8_t)(b_x[i] >> 8), (uint8_t)(b_y[i] >> 8),
                   fire_t ? CH_FIREBALL : CH_BALL);
        }
    }
    for (i = 0u; i < MAX_CAPS; ++i) {
        if (cap_ch[i]) sprite(cap_x[i], cap_y[i], cap_ch[i]);
    }
    for (i = 0u; i < MAX_BALLS; ++i) {
        if (b_live[i]) {
            sprite(b_tx[i], b_ty[i], fire_t ? '*' : CH_DOT);
            if (fire_t) sprite(b_ox[i], b_oy[i], CH_DOT);
        }
    }
    for (i = 0u; i < MAX_PARTS; ++i) {
        if (p_life[i]) sprite(p_x[i], p_y[i], p_life[i] > 6u ? '*' : CH_DOT);
    }
}

static void update_hud(void) {
    puts_at(10u, 0u, "SCORE       HI       LEVEL     LIVES    ");
    put_num(16u, 0u, score, 5u);
    put_num(25u, 0u, high_score, 5u);
    put_num(38u, 0u, (uint16_t)(level + 1u), 2u);
    put_num(48u, 0u, lives, 1u);
    puts_at(55u, 0u, human_t ? "[ PLAYER ]" : "[ CPU    ]");
    puts_at(10u, 1u, wide_t ? "WIDE " : "     ");
    c_puts(fire_t ? "FIRE " : "     ");
    c_puts(net_up ? "NET " : "    ");
    puts_at(42u, 1u, "A/D PLAY  P PAUSE  Q QUIT");
    hud_dirty = 0u;
}

/* ---------------- game flow ---------------- */

static void draw_border(void) {
    uint8_t x, y;
    poke(FIELD_X0, FIELD_Y0, CH_CORN_TL);
    poke(FIELD_X1, FIELD_Y0, CH_CORN_TR);
    for (x = FIELD_X0 + 1u; x < FIELD_X1; ++x) poke(x, FIELD_Y0, CH_WALL_H);
    for (y = FIELD_Y0 + 1u; y <= FIELD_Y1; ++y) {
        poke(FIELD_X0, y, CH_WALL_V);
        poke(FIELD_X1, y, CH_WALL_V);
    }
}

static void banner(const char *s) {
    puts_at(34u, 26u, s);
    delay_frames(60u);
    puts_at(34u, 26u, "            ");
}

/* Fresh ball and paddle; bricks are left alone. */
static void serve(void) {
    uint8_t i;
    erase_sprites();
    for (i = 0u; i < MAX_BALLS; ++i) b_live[i] = 0u;
    for (i = 0u; i < MAX_CAPS; ++i) cap_ch[i] = 0u;
    for (i = 0u; i < MAX_PARTS; ++i) p_life[i] = 0u;
    wide_t = fire_t = 0u;
    net_up = 0u;
    pad_w = 13u;
    pad_x = 33u;
    aim = (int8_t)((rnd() % 11u) - 5);
    launch_ball(0u, 40u, PADDLE_Y - 1u, (rnd() & 1u) ? 0xA8 : -0xA8);
    draw_paddle();
    draw_net();
    update_hud();
}

static void load_level(void) {
    uint8_t r, c, i = 0u;
    char ch;

    c_clear(CH_EMPTY);
    drawn_n = 0u;
    shown_w = 0u;
    shown_net = 0u;
    bricks_left = fuses_lit = 0u;
    stall = 0u;
    draw_border();

    for (r = 0u; r < BRICK_ROWS; ++r) {
        for (c = 0u; c < BRICK_COLS; ++c, ++i) {
            ch = levels[level % LEVELS][r][c];
            if (ch == ' ')      brick[i] = 0u;
            else if (ch == '#') brick[i] = B_STEEL;
            else if (ch == '*') brick[i] = B_BOMB;
            else                brick[i] = (uint8_t)(ch - '0');
            fuse[i] = 0u;
            if (brick[i] && brick[i] != B_STEEL) ++bricks_left;
            if (brick[i]) {
                draw_brick(i);
                if (c == BRICK_COLS / 2u || (i & 1u)) wait_frame(); /* build-in */
            }
        }
    }
    serve();
    banner("  READY!");
}

static void new_game(void) {
    score = 0u;
    level = 0u;
    lives = 3u;
    load_level();
}

static uint8_t balls_alive(void) {
    uint8_t i, n = 0u;
    for (i = 0u; i < MAX_BALLS; ++i) n += b_live[i];
    return n;
}

int main(void) {
    uint8_t i, was_paused = 0u;

    high_score = 0u;
    INT_PENDING = INT_TIMER_MASK;
    TIMER_SET_RELOAD(FRAME_RELOAD);
    new_game();

    while (!quit_flag) {
        wait_frame();

        if (pause_flag != was_paused) {
            was_paused = pause_flag;
            puts_at(34u, 26u, pause_flag ? "  PAUSED" : "        ");
        }
        if (pause_flag) continue;

        if (skip_flag) {
            skip_flag = 0u;
            ++level;
            load_level();
            continue;
        }

        /* --- simulate --- */
        if (human_t) {
            if (--human_t == 0u) hud_dirty = 1u;
        } else {
            ai_move_paddle();
        }
        for (i = 0u; i < MAX_BALLS; ++i) {
            if (b_live[i]) step_ball(i);
        }
        burn_fuses();
        break_rut();
        step_capsules();
        step_debris();
        if (wide_t && --wide_t == 0u) { pad_w = 13u; hud_dirty = 1u; }
        if (fire_t && --fire_t == 0u) hud_dirty = 1u;

        /* --- render, all in one burst --- */
        erase_sprites();
        draw_paddle();
        draw_net();
        draw_sprites();
        if (hud_dirty) update_hud();

        /* --- outcomes --- */
        if (bricks_left == 0u) {
            banner("LEVEL CLEAR!");
            ++level;
            load_level();
        } else if (!balls_alive()) {
            if (--lives) {
                update_hud();
                banner(" BALL LOST");
                serve();
            } else {
                update_hud();
                banner(" GAME OVER");
                new_game();
            }
        }
    }

    c_clear(CH_EMPTY);
    c_gotoxy(0u, 0u);
    c_puts("Breakout exited.\n");
    return 0;
}