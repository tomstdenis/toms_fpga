/*
 * TIMMY GALAGA - V-Sync Locked CP437 Arcade Shooter for timmy65 (65C02 / cc65)
 *
 * Controls (UART + NES/SNES pad simultaneously):
 *   A / D (or J / L) / D-Pad L/R   Move left / right
 *   SPACE (or W / K) / A or B      Fire
 *   P                / START       Pause
 *   Q                / SEL+START   Quit
 */

#include <stdint.h>
#include "timmy65.h"

/* --- Controller configuration --- */
#ifndef CONTROLLER_BANK
#define CONTROLLER_BANK 3u
#endif

/* Columns moved per 30 FPS game tick when holding D-pad (1 = precise, 2 = fast) */
#define PAD_MOVE_STEP   1

/* --- CP437 Glyphs --- */
#define CH_EMPTY      ' '
#define CH_WALL_H     0xCDu /* ═ */
#define CH_WALL_V     0xBAu /* ║ */
#define CH_CORN_TL    0xC9u /* ╔ */
#define CH_CORN_TR    0xBBu /* ╗ */
#define CH_CORN_BL    0xC8u /* ╚ */
#define CH_CORN_BR    0xBCu /* ╝ */

#define CH_SHIP_TOP   0x1Eu /* ▲ */
#define CH_SHIP_L     0x11u /* ◄ */
#define CH_SHIP_M     0xDBu /* █ */
#define CH_SHIP_R     0x10u /* ► */

#define CH_PBULLET    0xB3u /* │ */
#define CH_EBULLET    0x0Fu /* ☼ */
#define CH_STAR_FAR   0xFAu /* · */
#define CH_STAR_NEAR  '.'

/* --- Playfield inside 80x50 --- */
#define FIELD_X0      10u
#define FIELD_X1      69u
#define FIELD_Y0      2u
#define FIELD_Y1      48u
#define PLAYER_Y      46u

/* --- Formation & Pools --- */
#define EN_ROWS       4u
#define EN_COLS       8u
#define MAX_ENEMIES   (EN_ROWS * EN_COLS)
#define MAX_PBULLETS  4u
#define MAX_EBULLETS  8u
#define MAX_PARTS     16u
#define MAX_STARS     16u
#define MAX_DRAWN     160u

/* 60 Hz / 2 = 30 FPS game logic (use 3u for 20 FPS) */
#define VSYNC_DIV     2u

/* Enemy states */
#define ST_DEAD       0u
#define ST_FORM       1u
#define ST_DIVE       2u
#define ST_RETURN     3u

/* Enemy types */
#define TY_BOSS       0u
#define TY_BUTTERFLY  1u
#define TY_BEE        2u

/* 3-char sprites: [frame][char_idx] */
static const uint8_t spr_boss[2][3]     = { { 0xC9u, 0xCEu, 0xBBu }, { 0xC8u, 0xCEu, 0xBCu } };
static const uint8_t spr_boss_dmg[2][3] = { { 0xDAu, 0xC5u, 0xBFu }, { 0xC0u, 0xC5u, 0xD9u } };
static const uint8_t spr_bfly[2][3]     = { { 0x11u, 0x04u, 0x10u }, { '>',   0x04u, '<'   } };
static const uint8_t spr_bee[2][3]      = { { '/',   0xF8u, '\\'  }, { '\\',  0xF8u, '/'   } };

/* Small 16-entry sway table (-3..+3) for diving arcs */
static const int8_t dive_curve[16] = {
    0, 1, 2, 3, 3, 2, 1, 0, 0, -1, -2, -3, -3, -2, -1, 0
};

/* Precomputed row offsets into VGA_MEM (y * 80) */
static uint16_t row_off[VGA_ROWS];

/* Ping-pong sprite buffers: [0] and [1] swap each frame inside V-blank */
static uint16_t buf_off[2][MAX_DRAWN];
static uint8_t  buf_ch[MAX_DRAWN];
static uint8_t  buf_n[2];
static uint8_t  front_buf; /* currently visible on screen */

/* --- Game state --- */
static uint8_t  en_state[MAX_ENEMIES];
static uint8_t  en_type[MAX_ENEMIES];
static uint8_t  en_hp[MAX_ENEMIES];
static int8_t   en_x[MAX_ENEMIES];
static int8_t   en_y[MAX_ENEMIES];
static uint8_t  en_phase[MAX_ENEMIES];
static int8_t   en_dir[MAX_ENEMIES];

static uint8_t  pb_live[MAX_PBULLETS];
static uint8_t  pb_x[MAX_PBULLETS], pb_y[MAX_PBULLETS];

static uint8_t  eb_live[MAX_EBULLETS];
static int8_t   eb_x[MAX_EBULLETS], eb_y[MAX_EBULLETS];
static int8_t   eb_dx[MAX_EBULLETS];

static uint8_t  pt_life[MAX_PARTS];
static int8_t   pt_x[MAX_PARTS], pt_y[MAX_PARTS];
static int8_t   pt_dx[MAX_PARTS], pt_dy[MAX_PARTS];

static uint8_t  st_x[MAX_STARS], st_y[MAX_STARS], st_spd[MAX_STARS];

static int8_t   form_x;
static int8_t   form_dx;
static uint8_t  enemies_left;

static uint8_t  player_x;
static uint8_t  fire_cd;
static uint8_t  invuln_t;
static uint8_t  lives;
static uint8_t  wave;
static uint16_t score;
static uint16_t high_score;

static uint8_t  tick;
static uint8_t  hud_dirty;
static uint8_t  quit_flag;
static uint8_t  pause_flag;
static uint16_t rng = 0x5A3Cu;

/* ============================================================================
 * Utilities & Video Helpers
 * ============================================================================ */
static uint8_t rnd(void) {
    rng ^= rng << 7;
    rng ^= rng >> 9;
    rng ^= rng << 8;
    return (uint8_t)rng;
}

static void init_row_table(void) {
    uint8_t y;
    uint16_t off = 0u;
    for (y = 0u; y < VGA_ROWS; ++y) {
        row_off[y] = off;
        off += VGA_COLS;
    }
}

static void poke(uint8_t x, uint8_t y, uint8_t ch) {
    VGA_MEM[row_off[y] + x] = ch;
}

static void puts_at(uint8_t x, uint8_t y, const char *s) {
    uint16_t off = row_off[y] + x;
    while (*s) {
        VGA_MEM[off++] = (uint8_t)(*s++);
    }
}

static void put_num(uint8_t x, uint8_t y, uint16_t v, uint8_t digits) {
    uint16_t base = row_off[y] + x;
    while (digits) {
        --digits;
        VGA_MEM[base + digits] = (uint8_t)('0' + (v % 10u));
        v /= 10u;
    }
}

/* Queue a sprite cell into the back buffer (does not touch VGA_MEM yet) */
static void queue_cell(uint8_t back, uint8_t x, uint8_t y, uint8_t ch) {
    uint8_t n;
    if (x <= FIELD_X0 || x >= FIELD_X1 || y <= FIELD_Y0 || y >= FIELD_Y1) {
        return;
    }
    n = buf_n[back];
    if (n < MAX_DRAWN) {
        buf_off[back][n] = row_off[y] + x;
        buf_ch[n]        = ch;
        buf_n[back]      = (uint8_t)(n + 1u);
    }
}

/* ============================================================================
 * Input & V-Sync Timing
 * ============================================================================ */
static void spawn_player_bullet(void) {
    uint8_t i;
    if (fire_cd) return;
    for (i = 0u; i < MAX_PBULLETS; ++i) {
        if (!pb_live[i]) {
            pb_live[i] = 1u;
            pb_x[i]    = (uint8_t)(player_x + 1u);
            pb_y[i]    = (uint8_t)(PLAYER_Y - 1u);
            fire_cd    = 5u;
            return;
        }
    }
}

static void move_player(int8_t dx) {
    int8_t nx = (int8_t)player_x + dx;
    if (nx < (int8_t)(FIELD_X0 + 1u)) nx = (int8_t)(FIELD_X0 + 1u);
    if (nx > (int8_t)(FIELD_X1 - 3u)) nx = (int8_t)(FIELD_X1 - 3u);
    player_x = (uint8_t)nx;
}

static void poll_input(void) {
    uint8_t ch;
    while (UART_STATUS & UART_STATUS_RX_READY) {
        ch = UART_DATA;
        rng ^= (uint16_t)(ch + tick) << 2;
        if (rng == 0u) rng = 0x5A3Cu;

        if (ch == ' ') {
            if (!pause_flag) spawn_player_bullet();
            continue;
        }
        switch (ch | 0x20u) {
        case 'q': quit_flag = 1u; break;
        case 'p': pause_flag ^= 1u; break;
        case 'a':
        case 'j': if (!pause_flag) move_player(-2); break;
        case 'd':
        case 'l': if (!pause_flag) move_player(2); break;
        case 'w':
        case 'k': if (!pause_flag) spawn_player_bullet(); break;
        }
    }
}

/* Poll NES/SNES pad once per game tick (or per V-sync while paused) */
static void poll_controller(void) {
    uint8_t cur, prev, edge;

    controller_poll_update(CONTROLLER_BANK);

    /* Mask to bits 0..7 so genuine NES 4021 shift-in 0s on bits 8..15 stay ignored */
    cur  = (uint8_t)(pad1_state & 0x00FFu);
    prev = (uint8_t)(pad1_prev  & 0x00FFu);

    /* Ignore floating-low disconnected line (all 8 buttons simultaneously impossible) */
    if (cur == 0xFFu) return;

    if (cur != 0u) {
        rng ^= (uint16_t)(cur + tick) << 3;
        if (rng == 0u) rng = 0x5A3Cu;
    }

    edge = (uint8_t)(cur & (uint8_t)~prev);

    if (edge & PAD_START) {
        if (cur & PAD_SELECT) {
            quit_flag = 1u;
        } else {
            pause_flag ^= 1u;
        }
    }

    if (!pause_flag) {
        if (cur & PAD_LEFT)  move_player(-PAD_MOVE_STEP);
        if (cur & PAD_RIGHT) move_player(PAD_MOVE_STEP);
        /* Bit 0 = NES A / SNES B, Bit 1 = NES B / SNES Y */
        if (cur & (PAD_B | PAD_Y)) spawn_player_bullet();
    }
}

/* Wait for one V-blank edge while keeping UART input responsive */
static void wait_vsync(void) {
    while ((INT_PENDING & INT_VGA_VSYNC_MASK) == 0u) {
        poll_input();
    }
    INT_PENDING = INT_VGA_VSYNC_MASK;
}

static void delay_vsyncs(uint8_t n) {
    while (n-- && !quit_flag) {
        wait_vsync();
    }
}

/* ============================================================================
 * Particles, Stars & Enemy Bullets
 * ============================================================================ */
static void spawn_explosion(uint8_t x, uint8_t y) {
    uint8_t i, n = 0u;
    for (i = 0u; i < MAX_PARTS && n < 5u; ++i) {
        if (pt_life[i]) continue;
        pt_life[i] = (uint8_t)(6u + (rnd() & 5u));
        pt_x[i]    = (int8_t)x;
        pt_y[i]    = (int8_t)y;
        pt_dx[i]   = (int8_t)((rnd() % 3u) - 1);
        pt_dy[i]   = (int8_t)((rnd() % 3u) - 1);
        if (pt_dx[i] == 0 && pt_dy[i] == 0) pt_dy[i] = -1;
        ++n;
    }
}

static void spawn_enemy_bullet(int8_t x, int8_t y) {
    uint8_t i;
    for (i = 0u; i < MAX_EBULLETS; ++i) {
        if (!eb_live[i]) {
            eb_live[i] = 1u;
            eb_x[i]    = x;
            eb_y[i]    = y;
            if (x < (int8_t)player_x - 4)      eb_dx[i] = 1;
            else if (x > (int8_t)player_x + 6) eb_dx[i] = -1;
            else                               eb_dx[i] = 0;
            return;
        }
    }
}

static void init_stars(void) {
    uint8_t i;
    for (i = 0u; i < MAX_STARS; ++i) {
        st_x[i]   = (uint8_t)(FIELD_X0 + 1u + (rnd() % (FIELD_X1 - FIELD_X0 - 1u)));
        st_y[i]   = (uint8_t)(FIELD_Y0 + 1u + (rnd() % (FIELD_Y1 - FIELD_Y0 - 1u)));
        st_spd[i] = (uint8_t)((i & 1u) ? 2u : 4u);
    }
}

static void step_stars(void) {
    uint8_t i;
    for (i = 0u; i < MAX_STARS; ++i) {
        if ((tick % st_spd[i]) == 0u) {
            ++st_y[i];
            if (st_y[i] >= FIELD_Y1) {
                st_y[i] = (uint8_t)(FIELD_Y0 + 1u);
                st_x[i] = (uint8_t)(FIELD_X0 + 1u + (rnd() % (FIELD_X1 - FIELD_X0 - 1u)));
            }
        }
    }
}

/* ============================================================================
 * Formation & Wave Setup
 * ============================================================================ */
static uint8_t slot_x(uint8_t idx) {
    uint8_t c = (uint8_t)(idx % EN_COLS);
    return (uint8_t)(form_x + (int8_t)(c * 6u));
}

static uint8_t slot_y(uint8_t idx) {
    uint8_t r = (uint8_t)(idx / EN_COLS);
    return (uint8_t)(FIELD_Y0 + 3u + r * 3u);
}

static void draw_border(void) {
    uint8_t x, y;
    poke(FIELD_X0, FIELD_Y0, CH_CORN_TL);
    poke(FIELD_X1, FIELD_Y0, CH_CORN_TR);
    poke(FIELD_X0, FIELD_Y1, CH_CORN_BL);
    poke(FIELD_X1, FIELD_Y1, CH_CORN_BR);
    for (x = FIELD_X0 + 1u; x < FIELD_X1; ++x) {
        poke(x, FIELD_Y0, CH_WALL_H);
        poke(x, FIELD_Y1, CH_WALL_H);
    }
    for (y = FIELD_Y0 + 1u; y < FIELD_Y1; ++y) {
        poke(FIELD_X0, y, CH_WALL_V);
        poke(FIELD_X1, y, CH_WALL_V);
    }
}

static void update_hud(void) {
    puts_at(10u, 0u, "SCORE       HI       WAVE    LIVES   ");
    put_num(16u, 0u, score, 5u);
    put_num(25u, 0u, high_score, 5u);
    put_num(36u, 0u, wave, 2u);
    put_num(45u, 0u, lives, 1u);
    puts_at(10u, 1u, "A/D:MOVE  SPC/AB:FIRE  P/ST:PAUSE  Q/SEL+ST:QUIT");
    hud_dirty = 0u;
}

static void erase_front_now(void) {
    uint8_t i = buf_n[front_buf];
    uint16_t *offs = buf_off[front_buf];
    while (i) {
        --i;
        VGA_MEM[offs[i]] = CH_EMPTY;
    }
    buf_n[front_buf] = 0u;
}

static void banner(const char *s) {
    wait_vsync();
    puts_at(33u, 24u, s);
    delay_vsyncs(75u);
    wait_vsync();
    puts_at(33u, 24u, "              ");
}

static void load_wave(void) {
    uint8_t i, r;
    wait_vsync();
    erase_front_now();

    for (i = 0u; i < MAX_PBULLETS; ++i) pb_live[i] = 0u;
    for (i = 0u; i < MAX_EBULLETS; ++i) eb_live[i] = 0u;
    for (i = 0u; i < MAX_PARTS; ++i)    pt_life[i] = 0u;

    form_x       = 15;
    form_dx      = 1;
    enemies_left = MAX_ENEMIES;

    for (i = 0u; i < MAX_ENEMIES; ++i) {
        r = (uint8_t)(i / EN_COLS);
        en_state[i] = ST_FORM;
        en_phase[i] = 0u;
        en_dir[i]   = 1;
        if (r == 0u) {
            en_type[i] = TY_BOSS;
            en_hp[i]   = 2u;
        } else if (r == 1u) {
            en_type[i] = TY_BUTTERFLY;
            en_hp[i]   = 1u;
        } else {
            en_type[i] = TY_BEE;
            en_hp[i]   = 1u;
        }
        en_x[i] = (int8_t)slot_x(i);
        en_y[i] = (int8_t)slot_y(i);
    }
    hud_dirty = 1u;
    update_hud();
    banner("  READY WAVE!");
}

static void new_game(void) {
    wait_vsync();
    c_clear(CH_EMPTY);
    buf_n[0]  = 0u;
    buf_n[1]  = 0u;
    front_buf = 0u;
    draw_border();
    score     = 0u;
    lives     = 3u;
    wave      = 1u;
    player_x  = 39u;
    fire_cd   = 0u;
    invuln_t  = 25u;
    init_stars();
    load_wave();
}

/* ============================================================================
 * Simulation Step
 * ============================================================================ */
static void damage_player(void) {
    if (invuln_t) return;
    spawn_explosion((uint8_t)(player_x + 1u), PLAYER_Y);
    if (lives > 0u) --lives;
    invuln_t  = 45u;
    hud_dirty = 1u;
}

static void launch_diver(void) {
    uint8_t i, start, idx;
    uint8_t divers = 0u;
    uint8_t max_divers = (uint8_t)(1u + (wave > 3u ? 2u : wave / 2u));

    for (i = 0u; i < MAX_ENEMIES; ++i) {
        if (en_state[i] == ST_DIVE || en_state[i] == ST_RETURN) ++divers;
    }
    if (divers >= max_divers) return;

    start = (uint8_t)(rnd() % MAX_ENEMIES);
    for (i = 0u; i < MAX_ENEMIES; ++i) {
        idx = (uint8_t)((start + i) % MAX_ENEMIES);
        if (en_state[idx] == ST_FORM) {
            en_state[idx] = ST_DIVE;
            en_phase[idx] = 0u;
            en_dir[idx]   = (en_x[idx] > (int8_t)player_x) ? -1 : 1;
            return;
        }
    }
}

static void step_enemies(void) {
    uint8_t i;

    if ((tick % 6u) == 0u) {
        form_x = (int8_t)(form_x + form_dx);
        if (form_x <= (int8_t)(FIELD_X0 + 2u))  form_dx = 1;
        if (form_x >= (int8_t)(FIELD_X1 - 46u)) form_dx = -1;
    }

    if ((tick % (wave > 4u ? 20u : (uint8_t)(44u - wave * 6u))) == 0u) {
        launch_diver();
    }

    for (i = 0u; i < MAX_ENEMIES; ++i) {
        if (en_state[i] == ST_DEAD) continue;

        if (en_state[i] == ST_FORM) {
            en_x[i] = (int8_t)slot_x(i);
            en_y[i] = (int8_t)slot_y(i);
            if ((tick & 15u) == 0u && rnd() < (uint8_t)(3u + wave)) {
                spawn_enemy_bullet((int8_t)(en_x[i] + 1), (int8_t)(en_y[i] + 1));
            }
        } else if (en_state[i] == ST_DIVE) {
            if ((tick & 1u) == 0u) {
                ++en_y[i];
                en_phase[i] = (uint8_t)((en_phase[i] + 1u) & 15u);
                en_x[i] = (int8_t)(en_x[i] + (dive_curve[en_phase[i]] * en_dir[i]) / 2);
                if ((en_phase[i] & 3u) == 0u) {
                    if (en_x[i] < (int8_t)player_x) ++en_x[i];
                    else if (en_x[i] > (int8_t)player_x) --en_x[i];
                }
                if (en_x[i] <= (int8_t)FIELD_X0) en_x[i] = (int8_t)(FIELD_X0 + 1u);
                if (en_x[i] >= (int8_t)(FIELD_X1 - 3u)) en_x[i] = (int8_t)(FIELD_X1 - 3u);

                if (en_y[i] == 22 || en_y[i] == 34) {
                    spawn_enemy_bullet((int8_t)(en_x[i] + 1), (int8_t)(en_y[i] + 1));
                }

                if (en_y[i] >= (int8_t)FIELD_Y1) {
                    en_y[i]     = (int8_t)(FIELD_Y0 + 1u);
                    en_state[i] = ST_RETURN;
                }
            }
        } else if (en_state[i] == ST_RETURN) {
            if ((tick & 1u) == 0u) {
                int8_t tx = (int8_t)slot_x(i);
                int8_t ty = (int8_t)slot_y(i);
                if (en_x[i] < tx) ++en_x[i];
                else if (en_x[i] > tx) --en_x[i];
                if (en_y[i] < ty) ++en_y[i];
                else if (en_y[i] > ty) --en_y[i];
                if (en_x[i] == tx && en_y[i] == ty) {
                    en_state[i] = ST_FORM;
                }
            }
        }

        if (en_y[i] >= (int8_t)(PLAYER_Y - 1u) && en_y[i] <= (int8_t)PLAYER_Y) {
            if (en_x[i] + 2 >= (int8_t)player_x && en_x[i] <= (int8_t)(player_x + 2u)) {
                en_state[i] = ST_DEAD;
                --enemies_left;
                spawn_explosion((uint8_t)(en_x[i] + 1), (uint8_t)en_y[i]);
                damage_player();
            }
        }
    }
}

static void step_bullets(void) {
    uint8_t i, e;

    for (i = 0u; i < MAX_PBULLETS; ++i) {
        if (!pb_live[i]) continue;
        if (pb_y[i] <= FIELD_Y0 + 1u) {
            pb_live[i] = 0u;
            continue;
        }
        --pb_y[i];

        for (e = 0u; e < MAX_ENEMIES; ++e) {
            if (en_state[e] == ST_DEAD) continue;
            if ((int8_t)pb_y[i] == en_y[e] &&
                (int8_t)pb_x[i] >= en_x[e] && (int8_t)pb_x[i] <= en_x[e] + 2) {
                pb_live[i] = 0u;
                if (--en_hp[e] == 0u) {
                    uint16_t pts = (en_type[e] == TY_BOSS) ? 150u :
                                   (en_type[e] == TY_BUTTERFLY) ? 80u : 50u;
                    if (en_state[e] == ST_DIVE) pts <<= 1;
                    en_state[e] = ST_DEAD;
                    --enemies_left;
                    score += pts;
                    if (score > high_score) high_score = score;
                    spawn_explosion((uint8_t)(en_x[e] + 1), (uint8_t)en_y[e]);
                } else {
                    score += 25u;
                    if (score > high_score) high_score = score;
                }
                hud_dirty = 1u;
                break;
            }
        }
    }

    if ((tick & 1u) == 0u) {
        for (i = 0u; i < MAX_EBULLETS; ++i) {
            if (!eb_live[i]) continue;
            ++eb_y[i];
            if ((tick & 3u) == 0u) {
                eb_x[i] = (int8_t)(eb_x[i] + eb_dx[i]);
            }
            if (eb_y[i] >= (int8_t)FIELD_Y1 ||
                eb_x[i] <= (int8_t)FIELD_X0 || eb_x[i] >= (int8_t)FIELD_X1) {
                eb_live[i] = 0u;
                continue;
            }
            if (eb_y[i] >= (int8_t)(PLAYER_Y - 1u) && eb_y[i] <= (int8_t)PLAYER_Y &&
                eb_x[i] >= (int8_t)player_x && eb_x[i] <= (int8_t)(player_x + 2u)) {
                eb_live[i] = 0u;
                damage_player();
            }
        }
    }
}

static void step_particles(void) {
    uint8_t i;
    if (tick & 1u) return;
    for (i = 0u; i < MAX_PARTS; ++i) {
        if (!pt_life[i]) continue;
        --pt_life[i];
        pt_x[i] = (int8_t)(pt_x[i] + pt_dx[i]);
        pt_y[i] = (int8_t)(pt_y[i] + pt_dy[i]);
    }
}

/* ============================================================================
 * Two-Phase Rendering: Build during active video, Commit inside V-blank
 * ============================================================================ */
static void build_frame(uint8_t back) {
    uint8_t i, anim;
    const uint8_t *spr;

    buf_n[back] = 0u;

    /* Background stars */
    for (i = 0u; i < MAX_STARS; ++i) {
        queue_cell(back, st_x[i], st_y[i],
                   (st_spd[i] == 2u) ? CH_STAR_NEAR : CH_STAR_FAR);
    }

    /* Enemies */
    anim = (uint8_t)((tick >> 3) & 1u);
    for (i = 0u; i < MAX_ENEMIES; ++i) {
        if (en_state[i] == ST_DEAD) continue;
        if (en_type[i] == TY_BOSS) {
            spr = (en_hp[i] > 1u) ? spr_boss[anim] : spr_boss_dmg[anim];
        } else if (en_type[i] == TY_BUTTERFLY) {
            spr = spr_bfly[anim];
        } else {
            spr = spr_bee[anim];
        }
        queue_cell(back, (uint8_t)en_x[i],       (uint8_t)en_y[i], spr[0]);
        queue_cell(back, (uint8_t)(en_x[i] + 1), (uint8_t)en_y[i], spr[1]);
        queue_cell(back, (uint8_t)(en_x[i] + 2), (uint8_t)en_y[i], spr[2]);
    }

    /* Bullets */
    for (i = 0u; i < MAX_PBULLETS; ++i) {
        if (pb_live[i]) queue_cell(back, pb_x[i], pb_y[i], CH_PBULLET);
    }
    for (i = 0u; i < MAX_EBULLETS; ++i) {
        if (eb_live[i]) queue_cell(back, (uint8_t)eb_x[i], (uint8_t)eb_y[i], CH_EBULLET);
    }

    /* Explosion particles */
    for (i = 0u; i < MAX_PARTS; ++i) {
        if (pt_life[i]) {
            uint8_t ch = (pt_life[i] > 7u) ? '*' : (pt_life[i] > 3u ? 0x0Fu : 0xB0u);
            queue_cell(back, (uint8_t)pt_x[i], (uint8_t)pt_y[i], ch);
        }
    }

    /* Player ship */
    if (!invuln_t || (tick & 2u)) {
        queue_cell(back, (uint8_t)(player_x + 1u), (uint8_t)(PLAYER_Y - 1u), CH_SHIP_TOP);
        queue_cell(back, player_x,                 PLAYER_Y,                 CH_SHIP_L);
        queue_cell(back, (uint8_t)(player_x + 1u), PLAYER_Y,                 CH_SHIP_M);
        queue_cell(back, (uint8_t)(player_x + 2u), PLAYER_Y,                 CH_SHIP_R);
    }
}

/* Runs immediately after V-blank edge: tight erase + blit loops only */
static void commit_frame(uint8_t back) {
    uint8_t i;
    uint16_t *old_offs = buf_off[front_buf];
    uint16_t *new_offs = buf_off[back];
    uint8_t n;

    /* 1. Erase previous frame */
    i = buf_n[front_buf];
    while (i) {
        --i;
        VGA_MEM[old_offs[i]] = CH_EMPTY;
    }

    /* 2. Draw new frame */
    n = buf_n[back];
    for (i = 0u; i < n; ++i) {
        VGA_MEM[new_offs[i]] = buf_ch[i];
    }

    front_buf = back;

    if (hud_dirty) {
        update_hud();
    }
}

int main(void) {
    uint8_t was_paused = 0u;
    uint8_t div, back;

    init_row_table();
    controller_init(CONTROLLER_BANK);

    high_score = 0u;
    quit_flag  = 0u;
    pause_flag = 0u;

    INT_PENDING = INT_VGA_VSYNC_MASK;

    new_game();

    while (!quit_flag) {
        poll_controller();

        if (pause_flag != was_paused) {
            was_paused = pause_flag;
            wait_vsync();
            puts_at(35u, 24u, pause_flag ? " PAUSED " : "        ");
        }
        if (pause_flag) {
            wait_vsync();
            continue;
        }

        if (fire_cd)  --fire_cd;
        if (invuln_t) --invuln_t;

        /* 1. Simulate + build draw list during active video */
        step_stars();
        step_enemies();
        step_bullets();
        step_particles();

        back = (uint8_t)(front_buf ^ 1u);
        build_frame(back);

        /* 2. Pace to 60 / VSYNC_DIV FPS, then commit right on V-blank */
        for (div = 0u; div < VSYNC_DIV; ++div) {
            wait_vsync();
        }
        commit_frame(back);
        ++tick;

        if (lives == 0u) {
            wait_vsync();
            update_hud();
            banner("  GAME OVER! ");
            new_game();
        } else if (enemies_left == 0u) {
            ++wave;
            load_wave();
        }
    }

    wait_vsync();
    c_clear(CH_EMPTY);
    c_gotoxy(0u, 0u);
    c_puts("Timmy Galaga exited.\n");
    return 0;
}