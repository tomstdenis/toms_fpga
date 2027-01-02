/*
 * Timmy65 Atari 2600-style Asteroids
 * Target: 65C02 (cc65) + Timmy65 Tilemode v2 Engine (with X8/Y8 top/left clipping)
 *
 * Controls (NES Controller on NES_BANK):
 *   LEFT / RIGHT   : Rotate ship (16 directions)
 *   UP or B        : Thrust
 *   A              : Fire
 *   DOWN           : Hyperspace jump
 *   START          : Start / Pause / Resume
 *   SELECT + START : Quit to text mode (or 'q' / 'Q' over UART)
 */

#include <stdint.h>
#include "timmy65.h"

/* ============================================================================
 * Configuration
 * ============================================================================ */
#define NES_BANK        3u

/* Playfield bounds (full 256x224; HUD floats on FG above Layer 1 sprites) */
#define SCREEN_W        256
#define SCREEN_H        224
#define PLAY_Y_MIN      0
#define PLAY_Y_MAX      224
#define PLAY_H          (PLAY_Y_MAX - PLAY_Y_MIN)

/* 12.4 Fixed-point bounds */
#define FP_SHIFT        4
#define FP_X_MASK       0x0FFF
#define FP_Y_MIN        (PLAY_Y_MIN << FP_SHIFT)
#define FP_Y_MAX        (PLAY_Y_MAX << FP_SHIFT)
#define FP_Y_SPAN       (PLAY_H << FP_SHIFT)

/* Entity limits (fits comfortably inside 64 HW OAM slots) */
#define MAX_ROCKS       28
#define MAX_SHOTS       4
#define MAX_UFO_SHOTS   2
#define MAX_SPARKS      16

/* ============================================================================
 * RGB332 Atari-2600-inspired Palette (0xE3 is hardware transparent)
 * ============================================================================ */
#define COL_TRANS       0xE3u
#define COL_BLACK       0x00u
#define COL_WHITE       0xFFu
#define COL_CYAN        0x1Fu
#define COL_LCYAN       0x7Fu
#define COL_BLUE        0x13u
#define COL_DBLUE       0x09u
#define COL_RED         0xE0u
#define COL_ORG         0xF0u
#define COL_YEL         0xFCu
#define COL_GOLD        0xF4u
#define COL_BROWN       0x88u
#define COL_TAN         0xD4u
#define COL_PINK        0xEAu
#define COL_PURP        0x8Bu
#define COL_GRN         0x1Cu
#define COL_LGRN        0x3Du
#define COL_GRAY        0x92u
#define COL_DGRAY       0x49u
#define COL_PANEL       0x05u

/* ============================================================================
 * Sprite Art Slot Indices (0x3000..0x4FFF, 64-byte aligned; 16x16 = 4 slots)
 * ============================================================================ */
#define SPR_SHIP_BASE       0u   /* 5 angles: 0, 4, 8, 12, 16 */
#define SPR_SHIP_THR_BASE   20u  /* 5 angles w/ flame: 20, 24, 28, 32, 36 */
#define SPR_ROCK_L_BASE     40u  /* 4 large rocks: 40, 44, 48, 52 */
#define SPR_ROCK_M_BASE     56u  /* 3 medium rocks: 56, 60, 64 */
#define SPR_UFO_0           68u  /* UFO frame 0 */
#define SPR_UFO_1           72u  /* UFO frame 1 */
#define SPR_EXP_0           76u  /* Explosion frame 0 */
#define SPR_EXP_1           80u  /* Explosion frame 1 */
#define SPR_EXP_2           84u  /* Explosion frame 2 */
#define SPR_ROCK_S_BASE     88u  /* 3 small 8x8 rocks: 88, 89, 90 */
#define SPR_SHOT_PLR        91u  /* 8x8 player shot */
#define SPR_SHOT_UFO        92u  /* 8x8 UFO shot */
#define SPR_SPARK           93u  /* 8x8 spark/hyper flash */

/* ============================================================================
 * FG Tile Indices (0..63)
 * ============================================================================ */
#define FTILE_EMPTY         0u
#define FTILE_0             1u   /* 1..10 = '0'..'9' */
#define FTILE_A             11u  /* 11..36 = 'A'..'Z' */
#define FTILE_DASH          37u
#define FTILE_COLON         38u
#define FTILE_SLASH         39u
#define FTILE_PLUS          40u
#define FTILE_LIFE          41u
#define FTILE_PANEL         42u
#define FTILE_BORDER_H      43u
#define FTILE_BORDER_V      44u
#define FTILE_CORNER        45u

/* BG Tile Indices */
#define BTILE_SPACE         0u
#define BTILE_STAR1         1u
#define BTILE_STAR2         2u
#define BTILE_STAR3         3u
#define BTILE_STAR4         4u

/* Game States */
#define STATE_TITLE         0u
#define STATE_PLAYING       1u
#define STATE_PAUSED        2u
#define STATE_GAMEOVER      3u

/* ============================================================================
 * Lookup Tables (16 directions, 0 = Up, clockwise)
 * ============================================================================ */
static const int8_t dir_x[16] = {
      0,  24,  45,  59,  64,  59,  45,  24,
      0, -24, -45, -59, -64, -59, -45, -24
};
static const int8_t dir_y[16] = {
    -64, -59, -45, -24,   0,  24,  45,  59,
     64,  59,  45,  24,   0, -24, -45, -59
};

/* Map 16 angles to base sprite (0..4) and X/Y flip flags */
static const uint8_t ship_ang_base[16] = {
    0, 1, 2, 3, 4, 3, 2, 1, 0, 1, 2, 3, 4, 3, 2, 1
};
static const uint8_t ship_ang_fx[16] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1
};
static const uint8_t ship_ang_fy[16] = {
    0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0
};

/* ============================================================================
 * Compact 2-bitplane Sprite Art (16x16: 0=trans, 1=primary, 2=hi, 3=accent)
 * ============================================================================ */

/* Single canonical facing-up ship (16x16, fits inside r=7.5 so 45 deg never clips) */
static const uint16_t ship_up_p0[16] = {
    0x0000, 0x0180, 0x0180, 0x03C0, 0x03C0, 0x07E0, 0x07E0, 0x0FF0,
    0x0FF0, 0x1FF8, 0x1E78, 0x3C3C, 0x300C, 0x0000, 0x0000, 0x0000
};
static const uint16_t ship_up_p1[16] = {
    0x0000, 0x0180, 0x0180, 0x0240, 0x0240, 0x0420, 0x05A0, 0x0990,
    0x0810, 0x1008, 0x1008, 0x2004, 0x300C, 0x0000, 0x0000, 0x0000
};
static const uint16_t ship_up_flame[16] = {
    0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
    0x0000, 0x0000, 0x0000, 0x03C0, 0x07E0, 0x03C0, 0x0180, 0x0000
};

/* cos/sin * 128 for 0, 22.5, 45, 67.5, 90 degrees */
static const int16_t rot_cos[5] = { 128, 118,  91,  49,   0 };
static const int16_t rot_sin[5] = {   0,  49,  91, 118, 128 };

/* 3 Chunky Large Asteroid Shapes (16x16) */
static const uint16_t rock_l_p0[3][16] = {
    {
        0x07E0, 0x1FF8, 0x3FFC, 0x7FFE, 0x7FFE, 0xFFFF, 0xFFFF, 0xFFFE,
        0xFFFC, 0x7FFE, 0x7FFF, 0x3FFF, 0x1FFE, 0x0FFC, 0x03F0, 0x0000
    },
    {
        0x03C0, 0x0FF0, 0x3FF8, 0x7FFC, 0xFFFC, 0xFFFE, 0x7FFF, 0x7FFF,
        0xFFFF, 0xFFFF, 0xFFFE, 0x7FFC, 0x3FF8, 0x1FE0, 0x0780, 0x0000
    },
    {
        0x0FE0, 0x3FF0, 0x7FF8, 0xFFFC, 0xFFFE, 0xFFFE, 0x7FFE, 0x3FFF,
        0x7FFF, 0xFFFF, 0xFFFF, 0x7FFE, 0x3FFC, 0x1FF0, 0x07C0, 0x0000
    }
};
static const uint16_t rock_l_p1[3][16] = {
    {
        0x07E0, 0x1818, 0x2704, 0x4E02, 0x4402, 0x8031, 0x8079, 0x81C2,
        0x8384, 0x4102, 0x4009, 0x2015, 0x1002, 0x0804, 0x03F0, 0x0000
    },
    {
        0x03C0, 0x0C30, 0x3018, 0x4384, 0x8704, 0x8202, 0x4019, 0x403D,
        0x8011, 0x8601, 0x8E02, 0x4404, 0x3018, 0x1860, 0x0780, 0x0000
    },
    {
        0x0FE0, 0x3010, 0x4388, 0x8704, 0x8202, 0x8032, 0x407A, 0x2011,
        0x4001, 0x8301, 0x8781, 0x4302, 0x2004, 0x1010, 0x07C0, 0x0000
    }
};

/* 2 Medium Asteroid Shapes (centered ~11x11 inside 16x16) */
static const uint16_t rock_m_p0[2][16] = {
    {
        0x0000, 0x0000, 0x03C0, 0x0FF0, 0x1FF8, 0x3FFC, 0x3FFC, 0x3FF8,
        0x1FFC, 0x1FFC, 0x0FF8, 0x07F0, 0x01C0, 0x0000, 0x0000, 0x0000
    },
    {
        0x0000, 0x0000, 0x07C0, 0x1FF0, 0x3FF0, 0x3FF8, 0x1FFC, 0x3FFC,
        0x3FF8, 0x1FF8, 0x0FF0, 0x03C0, 0x0000, 0x0000, 0x0000, 0x0000
    }
};
static const uint16_t rock_m_p1[2][16] = {
    {
        0x0000, 0x0000, 0x03C0, 0x0C30, 0x1308, 0x2304, 0x2014, 0x2038,
        0x1004, 0x1304, 0x0808, 0x0430, 0x01C0, 0x0000, 0x0000, 0x0000
    },
    {
        0x0000, 0x0000, 0x07C0, 0x1830, 0x2710, 0x2308, 0x101C, 0x203C,
        0x2308, 0x1108, 0x0830, 0x03C0, 0x0000, 0x0000, 0x0000, 0x0000
    }
};

/* 2 Small Asteroid Shapes (8x8) */
static const uint8_t rock_s_p0[2][8] = {
    { 0x3C, 0x7E, 0xFF, 0xFF, 0xFE, 0x7E, 0x3C, 0x00 },
    { 0x1C, 0x7E, 0xFE, 0xFF, 0x7F, 0x7E, 0x38, 0x00 }
};
static const uint8_t rock_s_p1[2][8] = {
    { 0x3C, 0x42, 0x91, 0x85, 0x82, 0x42, 0x3C, 0x00 },
    { 0x1C, 0x62, 0x8A, 0x81, 0x45, 0x42, 0x38, 0x00 }
};

/* UFO Saucer (2 animation frames, 16x16) */
static const uint16_t ufo_p0[16] = {
    0x0000, 0x0000, 0x0000, 0x03C0, 0x07E0, 0x0FF0, 0x3FFC, 0xFFFF,
    0xFFFF, 0x3FFC, 0x0FF0, 0x03C0, 0x0000, 0x0000, 0x0000, 0x0000
};
static const uint16_t ufo_p1[2][16] = {
    {
        0x0000, 0x0000, 0x0000, 0x03C0, 0x0420, 0x0810, 0x3FFC, 0xCC33,
        0x0000, 0x3FFC, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000
    },
    {
        0x0000, 0x0000, 0x0000, 0x03C0, 0x07E0, 0x0810, 0x3FFC, 0x33CC,
        0x0000, 0x3FFC, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000
    }
};

/* Explosion Starburst (3 frames, 16x16) */
static const uint16_t exp_p0[3][16] = {
    {
        0x0000, 0x0000, 0x0000, 0x0180, 0x05A0, 0x03C0, 0x1FF8, 0x0FF0,
        0x0FF0, 0x1FF8, 0x03C0, 0x05A0, 0x0180, 0x0000, 0x0000, 0x0000
    },
    {
        0x0180, 0x2184, 0x13C8, 0x0FF0, 0x4FF2, 0x1FF8, 0x3FFC, 0x7FFE,
        0x7FFE, 0x3FFC, 0x1FF8, 0x4FF2, 0x0FF0, 0x13C8, 0x2184, 0x0180
    },
    {
        0x4002, 0x2184, 0x0000, 0x8001, 0x0420, 0x0000, 0x1008, 0x2004,
        0x2004, 0x1008, 0x0000, 0x0420, 0x8001, 0x0000, 0x2184, 0x4002
    }
};
static const uint16_t exp_p1[3][16] = {
    {
        0x0000, 0x0000, 0x0000, 0x0000, 0x0180, 0x03C0, 0x07E0, 0x07E0,
        0x07E0, 0x07E0, 0x03C0, 0x0180, 0x0000, 0x0000, 0x0000, 0x0000
    },
    {
        0x0000, 0x0180, 0x0000, 0x07E0, 0x0BD0, 0x0C30, 0x1818, 0x1818,
        0x1818, 0x1818, 0x0C30, 0x0BD0, 0x07E0, 0x0000, 0x0180, 0x0000
    },
    {
        0x4002, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
        0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x4002
    }
};

/* ============================================================================
 * Compact 8x8 Retro Arcade Font (0-9, A-Z, -, :, /, +, mini-ship)
 * ============================================================================ */
static const uint8_t font_glyphs[41][8] = {
    /* 0..9 */
    {0x3C,0x66,0x6E,0x76,0x66,0x66,0x3C,0x00}, /* 0 */
    {0x18,0x38,0x18,0x18,0x18,0x18,0x7E,0x00}, /* 1 */
    {0x3C,0x66,0x06,0x1C,0x30,0x60,0x7E,0x00}, /* 2 */
    {0x3C,0x66,0x06,0x1C,0x06,0x66,0x3C,0x00}, /* 3 */
    {0x0C,0x1C,0x3C,0x6C,0x7E,0x0C,0x0C,0x00}, /* 4 */
    {0x7E,0x60,0x7C,0x06,0x06,0x66,0x3C,0x00}, /* 5 */
    {0x3C,0x60,0x7C,0x66,0x66,0x66,0x3C,0x00}, /* 6 */
    {0x7E,0x66,0x0C,0x18,0x18,0x18,0x18,0x00}, /* 7 */
    {0x3C,0x66,0x66,0x3C,0x66,0x66,0x3C,0x00}, /* 8 */
    {0x3C,0x66,0x66,0x3E,0x06,0x0C,0x38,0x00}, /* 9 */
    /* A..Z */
    {0x18,0x3C,0x66,0x66,0x7E,0x66,0x66,0x00}, /* A */
    {0x7C,0x66,0x66,0x7C,0x66,0x66,0x7C,0x00}, /* B */
    {0x3C,0x66,0x60,0x60,0x60,0x66,0x3C,0x00}, /* C */
    {0x78,0x6C,0x66,0x66,0x66,0x6C,0x78,0x00}, /* D */
    {0x7E,0x60,0x60,0x78,0x60,0x60,0x7E,0x00}, /* E */
    {0x7E,0x60,0x60,0x78,0x60,0x60,0x60,0x00}, /* F */
    {0x3C,0x66,0x60,0x6E,0x66,0x66,0x3E,0x00}, /* G */
    {0x66,0x66,0x66,0x7E,0x66,0x66,0x66,0x00}, /* H */
    {0x3C,0x18,0x18,0x18,0x18,0x18,0x3C,0x00}, /* I */
    {0x1E,0x0C,0x0C,0x0C,0x6C,0x6C,0x38,0x00}, /* J */
    {0x66,0x6C,0x78,0x70,0x78,0x6C,0x66,0x00}, /* K */
    {0x60,0x60,0x60,0x60,0x60,0x60,0x7E,0x00}, /* L */
    {0x63,0x77,0x7F,0x6B,0x63,0x63,0x63,0x00}, /* M */
    {0x66,0x76,0x7E,0x7E,0x6E,0x66,0x66,0x00}, /* N */
    {0x3C,0x66,0x66,0x66,0x66,0x66,0x3C,0x00}, /* O */
    {0x7C,0x66,0x66,0x7C,0x60,0x60,0x60,0x00}, /* P */
    {0x3C,0x66,0x66,0x66,0x6A,0x6C,0x36,0x00}, /* Q */
    {0x7C,0x66,0x66,0x7C,0x6C,0x66,0x66,0x00}, /* R */
    {0x3C,0x66,0x60,0x3C,0x06,0x66,0x3C,0x00}, /* S */
    {0x7E,0x18,0x18,0x18,0x18,0x18,0x18,0x00}, /* T */
    {0x66,0x66,0x66,0x66,0x66,0x66,0x3C,0x00}, /* U */
    {0x66,0x66,0x66,0x66,0x66,0x3C,0x18,0x00}, /* V */
    {0x63,0x63,0x63,0x6B,0x7F,0x77,0x63,0x00}, /* W */
    {0x66,0x66,0x3C,0x18,0x3C,0x66,0x66,0x00}, /* X */
    {0x66,0x66,0x66,0x3C,0x18,0x18,0x18,0x00}, /* Y */
    {0x7E,0x06,0x0C,0x18,0x30,0x60,0x7E,0x00}, /* Z */
    /* Symbols + Mini-ship */
    {0x00,0x00,0x00,0x7E,0x00,0x00,0x00,0x00}, /* - */
    {0x00,0x18,0x18,0x00,0x18,0x18,0x00,0x00}, /* : */
    {0x02,0x06,0x0C,0x18,0x30,0x60,0x40,0x00}, /* / */
    {0x00,0x18,0x18,0x7E,0x18,0x18,0x00,0x00}, /* + */
    {0x18,0x18,0x3C,0x3C,0x7E,0x66,0x42,0x00}  /* mini ship */
};

/* ============================================================================
 * Game State & Entities
 * ============================================================================ */
typedef struct {
    uint8_t active;
    uint8_t size;     /* 3=large, 2=medium, 1=small */
    uint8_t variant;  /* art index & flip bits */
    int16_t x, y;     /* 12.4 fp center */
    int8_t  vx, vy;
} Rock;

typedef struct {
    uint8_t active;
    uint8_t life;
    int16_t x, y;
    int8_t  vx, vy;
} Shot;

typedef struct {
    uint8_t active;
    uint8_t timer;
    uint8_t is_big;   /* 1=16x16 explosion, 0=8x8 spark */
    int16_t x, y;
    int8_t  vx, vy;
} Spark;

static Rock  rocks[MAX_ROCKS];
static Shot  shots[MAX_SHOTS];
static Shot  ufo_shots[MAX_UFO_SHOTS];
static Spark sparks[MAX_SPARKS];

/* Player */
static int16_t  plr_x, plr_y;
static int8_t   plr_vx, plr_vy;
static uint8_t  plr_ang;
static uint8_t  plr_alive;
static uint8_t  plr_invuln;
static uint8_t  plr_respawn;
static uint8_t  plr_thrusting;
static uint8_t  plr_fire_cd;
static uint8_t  plr_hyper_cd;
static uint8_t  plr_turn_cd;

/* UFO */
static uint8_t  ufo_active;
static int16_t  ufo_x, ufo_y;
static int8_t   ufo_vx, ufo_vy;
static uint16_t ufo_spawn_timer;
static uint8_t  ufo_fire_timer;
static uint8_t  ufo_dir_timer;

/* Progression & Score */
static uint8_t  game_state;
static uint8_t  lives;
static uint8_t  wave;
static uint8_t  wave_clear_timer;
static uint16_t score;        /* displayed as score * 10 (up to 655,350) */
static uint16_t hi_score;
static uint16_t next_extra_life;
static uint16_t frame_cnt;
static uint16_t rng_state;

/* Shadow OAM (64 sprites x 4 bytes) */
static uint8_t  oam_buf[256];
static uint8_t  oam_idx;

/* Display FX: full-frame flash/fade, screen shake, drifting starfield */
#define BG_SPAN_X       (33u * 8u * 16u)   /* map wrap, 1/16 px */
#define BG_SPAN_Y       (29u * 8u * 16u)

static const uint8_t flash_white[3] = { 0x24u, 0x49u, 0x92u };
static const uint8_t flash_red[3]   = { 0x40u, 0x80u, 0xE0u };
static const uint8_t fade_lvl[4]    = { 0x24u, 0x6Du, 0xB6u, 0xFFu };

static const uint8_t *flash_tab = flash_white;
static uint8_t  flash_t, shake_t, fade_t;
static int8_t   shake_x, shake_y;
static uint16_t bg_px, bg_py;

static void fx_flash(const uint8_t *tab) {
    flash_tab = tab;
    flash_t   = 12u;
}

/* ============================================================================
 * Helpers: RNG, VRAM, VSync, Input
 * ============================================================================ */
static uint8_t rng8(void) {
    uint16_t lsb = rng_state & 1u;
    rng_state >>= 1;
    if (lsb) {
        rng_state ^= 0xB400u;
    }
    return (uint8_t)(rng_state & 0xFFu);
}

static void vram_set_addr(uint16_t addr, uint8_t stride) {
    TILE_ADDR_LO = (uint8_t)(addr & 0xFFu);
    TILE_ADDR_HI = (uint8_t)(addr >> 8);
    TILE_ADDR_STRIDE = stride;
}

static void vram_clear_all(void) {
    uint16_t i;
    vram_set_addr(0x0000u, 1u);
    for (i = 0; i < 0x5000u; ++i) {
        TILE_DATA = 0u;
    }
}

static void wait_vsync(void) {
    while (!(INT_PENDING & INT_VGA_VSYNC_MASK)) {
    }
    INT_PENDING = INT_VGA_VSYNC_MASK;
}

static uint8_t check_uart_quit(void) {
    if (UART_STATUS & UART_STATUS_RX_READY) {
        uint8_t c = UART_DATA;
        if (c == 'q' || c == 'Q') {
            return 1u;
        }
    }
    return 0u;
}

static uint8_t check_pad_quit(void) {
    return ((pad1_state & (NES_BTN_SELECT | NES_BTN_START)) ==
            (NES_BTN_SELECT | NES_BTN_START)) ? 1u : 0u;
}

static uint8_t start_pressed_edge(void) {
    if ((pad1_state & NES_BTN_START) && !(pad1_prev & NES_BTN_START)) {
        if (!(pad1_state & NES_BTN_SELECT)) {
            return 1u;
        }
    }
    return 0u;
}

static void wrap_pos(int16_t *x, int16_t *y) {
    *x &= FP_X_MASK;
    if (*y < FP_Y_MIN) {
        *y += FP_Y_SPAN;
    } else if (*y >= FP_Y_MAX) {
        *y -= FP_Y_SPAN;
    }
}

static uint8_t iabs8(int16_t v) {
    if (v < 0) {
        v = -v;
    }
    return (v > 255) ? 255u : (uint8_t)v;
}

/* ============================================================================
 * VRAM Art & Tilemap Loaders
 * ============================================================================ */
static void load_spr16(uint8_t slot, const uint16_t *p0, const uint16_t *p1,
                       const uint16_t *flame, const uint8_t pal[4]) {
    uint8_t y, x;
    uint16_t b0, b1, bf;
    vram_set_addr((uint16_t)(VRAM_SPR_ART + ((uint16_t)slot << 6)), 1u);
    for (y = 0; y < 16u; ++y) {
        b0 = p0[y];
        b1 = p1[y];
        bf = flame ? flame[y] : 0u;
        for (x = 0; x < 16u; ++x) {
            uint8_t c = (uint8_t)(((b0 & 0x8000u) ? 1u : 0u) |
                                  ((b1 & 0x8000u) ? 2u : 0u));
            if (c != 0u) {
                TILE_DATA = pal[c];
            } else if (bf & 0x8000u) {
                TILE_DATA = ((x ^ y) & 1u) ? COL_YEL : COL_ORG;
            } else {
                TILE_DATA = COL_TRANS;
            }
            b0 <<= 1;
            b1 <<= 1;
            bf <<= 1;
        }
    }
}

static void load_spr8(uint8_t slot, const uint8_t *p0, const uint8_t *p1,
                      const uint8_t pal[4]) {
    uint8_t y, x;
    uint8_t b0, b1;
    vram_set_addr((uint16_t)(VRAM_SPR_ART + ((uint16_t)slot << 6)), 1u);
    for (y = 0; y < 8u; ++y) {
        b0 = p0[y];
        b1 = p1[y];
        for (x = 0; x < 8u; ++x) {
            uint8_t c = (uint8_t)(((b0 & 0x80u) ? 1u : 0u) |
                                  ((b1 & 0x80u) ? 2u : 0u));
            TILE_DATA = pal[c];
            b0 <<= 1;
            b1 <<= 1;
        }
    }
}

static void load_fg_glyph(uint8_t tile_idx, const uint8_t *rows, uint8_t fg_col, uint8_t bg_col) {
    uint8_t y, x, bits;
    vram_set_addr((uint16_t)(VRAM_FG_TILE_ART + ((uint16_t)tile_idx << 6)), 1u);
    for (y = 0; y < 8u; ++y) {
        bits = rows[y];
        for (x = 0; x < 8u; ++x) {
            TILE_DATA = (bits & 0x80u) ? fg_col : bg_col;
            bits <<= 1;
        }
    }
}

static void load_ship_rotated(uint8_t slot, uint8_t ang_idx, uint8_t with_flame,
                              const uint8_t pal[4]) {
    int16_t c = rot_cos[ang_idx];
    int16_t s = rot_sin[ang_idx];
    uint8_t y, x;

    vram_set_addr((uint16_t)(VRAM_SPR_ART + ((uint16_t)slot << 6)), 1u);
    for (y = 0; y < 16u; ++y) {
        int16_t dy = (int16_t)((int16_t)y * 2 - 15);
        for (x = 0; x < 16u; ++x) {
            int16_t dx = (int16_t)((int16_t)x * 2 - 15);
            /* Inverse rotation around (7.5, 7.5): maps dest -> source */
            int16_t u = (int16_t)( dx * c + dy * s + 2048);
            int16_t v = (int16_t)(-dx * s + dy * c + 2048);
            uint8_t col = COL_TRANS;

            if ((uint16_t)u < 4096u && (uint16_t)v < 4096u) {
                uint8_t  sx   = (uint8_t)((uint16_t)u >> 8);
                uint8_t  sy   = (uint8_t)((uint16_t)v >> 8);
                uint16_t mask = (uint16_t)(0x8000u >> sx);
                uint8_t  idx  = (uint8_t)(((ship_up_p0[sy] & mask) ? 1u : 0u) |
                                          ((ship_up_p1[sy] & mask) ? 2u : 0u));
                if (idx != 0u) {
                    col = pal[idx];
                } else if (with_flame && (ship_up_flame[sy] & mask)) {
                    col = ((x ^ y) & 1u) ? COL_YEL : COL_ORG;
                }
            }
            TILE_DATA = col;
        }
    }
}

static void load_all_art(void) {
    static const uint8_t pal_ship[4]    = { COL_TRANS, COL_CYAN,  COL_WHITE, COL_LCYAN };
    static const uint8_t pal_rock0[4]   = { COL_TRANS, COL_BROWN, COL_GOLD,  COL_TAN   };
    static const uint8_t pal_rock1[4]   = { COL_TRANS, COL_BLUE,  COL_LCYAN, COL_CYAN  };
    static const uint8_t pal_rock2[4]   = { COL_TRANS, COL_PURP,  COL_PINK,  COL_WHITE };
    static const uint8_t pal_rock3[4]   = { COL_TRANS, COL_GRN,   COL_LGRN,  COL_YEL   };
    static const uint8_t pal_ufo[4]     = { COL_TRANS, COL_RED,   COL_YEL,   COL_WHITE };
    static const uint8_t pal_exp[4]     = { COL_TRANS, COL_ORG,   COL_YEL,   COL_WHITE };
    static const uint8_t pal_shot_p[4]  = { COL_TRANS, COL_CYAN,  COL_WHITE, COL_WHITE };
    static const uint8_t pal_shot_u[4]  = { COL_TRANS, COL_RED,   COL_YEL,   COL_WHITE };
    static const uint8_t pal_spark[4]   = { COL_TRANS, COL_ORG,   COL_WHITE, COL_YEL   };

    static const uint8_t shot_p_p0[8]   = { 0x00,0x00,0x18,0x3C,0x3C,0x18,0x00,0x00 };
    static const uint8_t shot_p_p1[8]   = { 0x00,0x00,0x00,0x18,0x18,0x00,0x00,0x00 };
    static const uint8_t shot_u_p0[8]   = { 0x00,0x18,0x3C,0x7E,0x7E,0x3C,0x18,0x00 };
    static const uint8_t shot_u_p1[8]   = { 0x00,0x00,0x18,0x3C,0x3C,0x18,0x00,0x00 };
    static const uint8_t spark_p0[8]    = { 0x00,0x18,0x24,0x5A,0x5A,0x24,0x18,0x00 };
    static const uint8_t spark_p1[8]    = { 0x00,0x00,0x18,0x3C,0x3C,0x18,0x00,0x00 };

    uint8_t i, y, x;

    /* 1. Ship sprites (idle + thrusting), rotated from single facing-up master */
    for (i = 0; i < 5u; ++i) {
        load_ship_rotated((uint8_t)(SPR_SHIP_BASE + (i << 2)),     i, 0u, pal_ship);
        load_ship_rotated((uint8_t)(SPR_SHIP_THR_BASE + (i << 2)), i, 1u, pal_ship);
    }

    /* 2. Large asteroids (4 colorful Atari variants) */
    load_spr16(SPR_ROCK_L_BASE + 0u,  rock_l_p0[0], rock_l_p1[0], (const uint16_t *)0, pal_rock0);
    load_spr16(SPR_ROCK_L_BASE + 4u,  rock_l_p0[1], rock_l_p1[1], (const uint16_t *)0, pal_rock1);
    load_spr16(SPR_ROCK_L_BASE + 8u,  rock_l_p0[2], rock_l_p1[2], (const uint16_t *)0, pal_rock2);
    load_spr16(SPR_ROCK_L_BASE + 12u, rock_l_p0[0], rock_l_p1[0], (const uint16_t *)0, pal_rock3);

    /* 3. Medium asteroids (3 variants) */
    load_spr16(SPR_ROCK_M_BASE + 0u, rock_m_p0[0], rock_m_p1[0], (const uint16_t *)0, pal_rock0);
    load_spr16(SPR_ROCK_M_BASE + 4u, rock_m_p0[1], rock_m_p1[1], (const uint16_t *)0, pal_rock1);
    load_spr16(SPR_ROCK_M_BASE + 8u, rock_m_p0[0], rock_m_p1[0], (const uint16_t *)0, pal_rock2);

    /* 4. UFO & Explosions */
    load_spr16(SPR_UFO_0, ufo_p0, ufo_p1[0], (const uint16_t *)0, pal_ufo);
    load_spr16(SPR_UFO_1, ufo_p0, ufo_p1[1], (const uint16_t *)0, pal_ufo);
    load_spr16(SPR_EXP_0, exp_p0[0], exp_p1[0], (const uint16_t *)0, pal_exp);
    load_spr16(SPR_EXP_1, exp_p0[1], exp_p1[1], (const uint16_t *)0, pal_exp);
    load_spr16(SPR_EXP_2, exp_p0[2], exp_p1[2], (const uint16_t *)0, pal_exp);

    /* 5. Small asteroids & shots (8x8) */
    load_spr8(SPR_ROCK_S_BASE + 0u, rock_s_p0[0], rock_s_p1[0], pal_rock0);
    load_spr8(SPR_ROCK_S_BASE + 1u, rock_s_p0[1], rock_s_p1[1], pal_rock1);
    load_spr8(SPR_ROCK_S_BASE + 2u, rock_s_p0[0], rock_s_p1[0], pal_rock2);
    load_spr8(SPR_SHOT_PLR, shot_p_p0, shot_p_p1, pal_shot_p);
    load_spr8(SPR_SHOT_UFO, shot_u_p0, shot_u_p1, pal_shot_u);
    load_spr8(SPR_SPARK,    spark_p0,  spark_p1,  pal_spark);

    /* 6. FG Tile Art: 0 = transparent */
    vram_set_addr(VRAM_FG_TILE_ART, 1u);
    for (i = 0; i < 64u; ++i) {
        TILE_DATA = COL_TRANS;
    }
    /* Digits 0..9 in gold/yellow, Letters A..Z in crisp white, symbols in cyan */
    for (i = 0; i < 10u; ++i) {
        load_fg_glyph((uint8_t)(FTILE_0 + i), font_glyphs[i], COL_YEL, COL_TRANS);
    }
    for (i = 0; i < 26u; ++i) {
        load_fg_glyph((uint8_t)(FTILE_A + i), font_glyphs[10u + i], COL_WHITE, COL_TRANS);
    }
    for (i = 0; i < 4u; ++i) {
        load_fg_glyph((uint8_t)(FTILE_DASH + i), font_glyphs[36u + i], COL_LCYAN, COL_TRANS);
    }
    load_fg_glyph(FTILE_LIFE, font_glyphs[40], COL_CYAN, COL_TRANS);

    /* Overlay panel tiles (solid navy + cyan border) */
    vram_set_addr((uint16_t)(VRAM_FG_TILE_ART + ((uint16_t)FTILE_PANEL << 6)), 1u);
    for (i = 0; i < 64u; ++i) {
        TILE_DATA = COL_PANEL;
    }
    vram_set_addr((uint16_t)(VRAM_FG_TILE_ART + ((uint16_t)FTILE_BORDER_H << 6)), 1u);
    for (y = 0; y < 8u; ++y) {
        for (x = 0; x < 8u; ++x) {
            TILE_DATA = (y == 3u || y == 4u) ? COL_CYAN : COL_PANEL;
        }
    }
    vram_set_addr((uint16_t)(VRAM_FG_TILE_ART + ((uint16_t)FTILE_BORDER_V << 6)), 1u);
    for (y = 0; y < 8u; ++y) {
        for (x = 0; x < 8u; ++x) {
            TILE_DATA = (x == 3u || x == 4u) ? COL_CYAN : COL_PANEL;
        }
    }
    vram_set_addr((uint16_t)(VRAM_FG_TILE_ART + ((uint16_t)FTILE_CORNER << 6)), 1u);
    for (y = 0; y < 8u; ++y) {
        for (x = 0; x < 8u; ++x) {
            TILE_DATA = ((x >= 2u && x <= 5u) && (y >= 2u && y <= 5u)) ? COL_YEL : COL_PANEL;
        }
    }

    /* 7. BG Tile Art: Black space + 4 subtle star tiles */
    for (i = 0; i < 5u; ++i) {
        vram_set_addr((uint16_t)(VRAM_BG_TILE_ART + ((uint16_t)i << 6)), 1u);
        for (y = 0; y < 8u; ++y) {
            for (x = 0; x < 8u; ++x) {
                uint8_t col = COL_BLACK;
                if (i == 1u && x == 2u && y == 3u) col = COL_DGRAY;
                else if (i == 2u && x == 5u && y == 6u) col = COL_BLUE;
                else if (i == 3u && x == 6u && y == 1u) col = COL_GRAY;
                else if (i == 4u && x == 1u && y == 5u) col = COL_GOLD;
                TILE_DATA = col;
            }
        }
    }
}

/* ============================================================================
 * FG Text & Overlay Drawing
 * ============================================================================ */
static uint8_t char_to_ftile(char c) {
    if (c >= '0' && c <= '9') return (uint8_t)(FTILE_0 + (c - '0'));
    if (c >= 'A' && c <= 'Z') return (uint8_t)(FTILE_A + (c - 'A'));
    if (c >= 'a' && c <= 'z') return (uint8_t)(FTILE_A + (c - 'a'));
    if (c == '-') return FTILE_DASH;
    if (c == ':') return FTILE_COLON;
    if (c == '/') return FTILE_SLASH;
    if (c == '+') return FTILE_PLUS;
    return FTILE_EMPTY;
}

static void fg_put_tile(uint8_t tx, uint8_t ty, uint8_t tile) {
    uint16_t off = (uint16_t)ty * 33u + (uint16_t)tx;
    vram_set_addr((uint16_t)(VRAM_FG_TILE_MAP + off), 1u);
    TILE_DATA = TILE_PACK(tile, 0, 0);
}

static void fg_puts(uint8_t tx, uint8_t ty, const char *s) {
    uint16_t off = (uint16_t)ty * 33u + (uint16_t)tx;
    vram_set_addr((uint16_t)(VRAM_FG_TILE_MAP + off), 1u);
    while (*s) {
        uint8_t t = char_to_ftile(*s++);
        TILE_DATA = TILE_PACK(t, 0, 0);
    }
}

static void fg_clear_rect(uint8_t x0, uint8_t y0, uint8_t w, uint8_t h) {
    uint8_t y, x;
    for (y = 0; y < h; ++y) {
        uint16_t off = (uint16_t)(y0 + y) * 33u + (uint16_t)x0;
        vram_set_addr((uint16_t)(VRAM_FG_TILE_MAP + off), 1u);
        for (x = 0; x < w; ++x) {
            TILE_DATA = FTILE_EMPTY;
        }
    }
}

static void fg_draw_box(uint8_t x0, uint8_t y0, uint8_t w, uint8_t h) {
    uint8_t y, x;
    for (y = 0; y < h; ++y) {
        uint16_t off = (uint16_t)(y0 + y) * 33u + (uint16_t)x0;
        vram_set_addr((uint16_t)(VRAM_FG_TILE_MAP + off), 1u);
        for (x = 0; x < w; ++x) {
            uint8_t t = FTILE_EMPTY;
            if ((y == 0u || y == h - 1u) && (x == 0u || x == w - 1u)) {
                t = FTILE_CORNER;
            } else if (y == 0u || y == h - 1u) {
                t = FTILE_BORDER_H;
            } else if (x == 0u || x == w - 1u) {
                t = FTILE_BORDER_V;
            }
            TILE_DATA = TILE_PACK(t, 0, 0);
        }
        vram_set_addr((uint16_t)(VRAM_FG_TILE_ATTR + off), 1u);
        for (x = 0; x < w; ++x) {
            TILE_DATA = (y == 0u || y == h - 1u || x == 0u || x == w - 1u)
                        ? TILE_ATTR_COMP_SATADD : TILE_ATTR_COMP_COPY;
        }
    }
}

static void fg_put_u16_x10(uint8_t tx, uint8_t ty, uint16_t val) {
    char buf[7];
    uint8_t i;
    buf[6] = '\0';
    buf[5] = '0';
    for (i = 5u; i > 0u; --i) {
        buf[i - 1u] = (char)('0' + (val % 10u));
        val /= 10u;
    }
    fg_puts(tx, ty, buf);
}

static void draw_hud(void) {
    uint8_t i;
    char wbuf[4];

    /* Score at top-left */
    fg_put_u16_x10(1u, 0u, score);

    /* Wave in center */
    wbuf[0] = 'W';
    wbuf[1] = (char)('0' + ((wave / 10u) % 10u));
    wbuf[2] = (char)('0' + (wave % 10u));
    wbuf[3] = '\0';
    fg_puts(14u, 0u, wbuf);

    /* Lives icons at top-right (up to 6 shown) */
    for (i = 0; i < 6u; ++i) {
        fg_put_tile((uint8_t)(25u + i), 0u, (i < lives) ? FTILE_LIFE : FTILE_EMPTY);
    }
}

static void draw_title_overlay(void) {
    fg_draw_box(5u, 6u, 22u, 15u);
    fg_puts(11u,  8u, "ASTEROIDS");
    fg_puts(10u,  9u, "2600 EDITION");
    fg_puts( 7u, 11u, "L/R  : ROTATE");
    fg_puts( 7u, 12u, "UP/B : THRUST");
    fg_puts( 7u, 13u, "A    : FIRE");
    fg_puts( 7u, 14u, "DOWN : HYPERSPACE");
    fg_puts( 7u, 16u, "HI:");
    fg_put_u16_x10(11u, 16u, hi_score);
    fg_puts( 8u, 18u, "PRESS START");
}

static void draw_pause_overlay(void) {
    fg_draw_box(7u, 10u, 18u, 8u);
    fg_puts(13u, 12u, "PAUSED");
    fg_puts( 9u, 14u, "START: RESUME");
    fg_puts( 9u, 15u, "SEL+ST: QUIT");
}

static void draw_gameover_overlay(void) {
    fg_draw_box(6u, 9u, 20u, 10u);
    fg_puts(11u, 11u, "GAME OVER");
    fg_puts( 8u, 13u, "SCORE:");
    fg_put_u16_x10(15u, 13u, score);
    fg_puts( 8u, 14u, "HI   :");
    fg_put_u16_x10(15u, 14u, hi_score);
    fg_puts( 8u, 16u, "START: RETRY");
}

static void init_starfield_bg(void) {
    uint16_t i;
    vram_set_addr(VRAM_BG_TILE_MAP, 1u);
    for (i = 0; i < (33u * 29u); ++i) {
        uint8_t r = rng8();
        uint8_t tile = BTILE_SPACE;
        if (r < 12u)      tile = BTILE_STAR1;
        else if (r < 20u) tile = BTILE_STAR2;
        else if (r < 25u) tile = BTILE_STAR3;
        else if (r < 28u) tile = BTILE_STAR4;
        TILE_DATA = TILE_PACK(tile, (r & 1u), ((r >> 1) & 1u));
    }
}

/* ============================================================================
 * OAM Shadow Buffer Helpers (with X8/Y8 signed top/left clipping)
 * ============================================================================ */
static void oam_begin(void) {
    oam_idx = 0u;
}

static void oam_push(uint8_t art, int16_t x, int16_t y, uint8_t size16,
                     uint8_t fx, uint8_t fy, uint8_t attr) {
    int16_t dim;
    uint8_t off, oam3;

    if (oam_idx >= 64u) {
        return;
    }
    dim = size16 ? 16 : 8;
    x += shake_x;
    y += shake_y;
    if (x <= -dim || x >= SCREEN_W || y <= -dim || y >= SCREEN_H) {
        return;
    }

    /* attr selects sprite layer and compositing mode */
    oam3 = OAM3_PACK(size16, fx, fy, (x < 0), (y < 0), 0u, attr);

    off = (uint8_t)(oam_idx << 2);
    oam_buf[off + 0u] = OAM0_PACK(1u, art);
    oam_buf[off + 1u] = (uint8_t)(x & 0xFF);
    oam_buf[off + 2u] = (uint8_t)(y & 0xFF);
    oam_buf[off + 3u] = oam3;
    ++oam_idx;
}

static void oam_flush(void) {
    uint8_t i;
    while (oam_idx < 64u) {
        oam_buf[oam_idx << 2] = 0u;
        ++oam_idx;
    }
    vram_set_addr(VRAM_SPR_OAM, 1u);
    for (i = 0; i < 255u; ++i) {
        TILE_DATA = oam_buf[i];
    }
    TILE_DATA = oam_buf[255];
}

/* ============================================================================
 * Gameplay Mechanics
 * ============================================================================ */
static void add_score(uint16_t pts_div10) {
    score += pts_div10;
    if (score > hi_score) {
        hi_score = score;
    }
    if (score >= next_extra_life) {
        if (lives < 6u) {
            ++lives;
        }
        next_extra_life += 1000u; /* every 10,000 pts */
    }
    draw_hud();
}

static void spawn_spark(int16_t x, int16_t y, int8_t vx, int8_t vy, uint8_t is_big) {
    uint8_t i;
    for (i = 0; i < MAX_SPARKS; ++i) {
        if (!sparks[i].active) {
            sparks[i].active = 1u;
            sparks[i].is_big = is_big;
            sparks[i].timer  = is_big ? 18u : 14u;
            sparks[i].x      = x;
            sparks[i].y      = y;
            sparks[i].vx     = vx;
            sparks[i].vy     = vy;
            return;
        }
    }
}

static void spawn_explosion(int16_t x, int16_t y) {
    spawn_spark(x, y, 0, 0, 1u);
    spawn_spark(x, y,  18, -14, 0u);
    spawn_spark(x, y, -16,  16, 0u);
}

static void spawn_rock(uint8_t size, int16_t x, int16_t y, uint8_t speed_boost) {
    uint8_t i;
    for (i = 0; i < MAX_ROCKS; ++i) {
        if (!rocks[i].active) {
            uint8_t ang = rng8() & 0x0Fu;
            uint8_t spd = (uint8_t)(4u - size + (rng8() & 1u) + speed_boost);
            rocks[i].active  = 1u;
            rocks[i].size    = size;
            rocks[i].variant = rng8();
            rocks[i].x       = x;
            rocks[i].y       = y;
            rocks[i].vx      = (int8_t)((dir_x[ang] * (int8_t)spd) >> 4);
            rocks[i].vy      = (int8_t)((dir_y[ang] * (int8_t)spd) >> 4);
            if (rocks[i].vx == 0 && rocks[i].vy == 0) {
                rocks[i].vx = 8;
            }
            return;
        }
    }
}

static void start_wave(uint8_t w) {
    uint8_t i, count;
    uint8_t boost = (w > 4u) ? 1u : 0u;

    for (i = 0; i < MAX_ROCKS; ++i) {
        rocks[i].active = 0u;
    }
    count = (uint8_t)(3u + w);
    if (count > 9u) {
        count = 9u;
    }

    for (i = 0; i < count; ++i) {
        int16_t rx, ry;
        uint8_t edge = rng8() & 3u;
        if (edge == 0u) {
            rx = (int16_t)((rng8() & 0x1Fu) << FP_SHIFT);
            ry = (int16_t)((PLAY_Y_MIN + (rng8() % PLAY_H)) << FP_SHIFT);
        } else if (edge == 1u) {
            rx = (int16_t)((224u + (rng8() & 0x1Fu)) << FP_SHIFT);
            ry = (int16_t)((PLAY_Y_MIN + (rng8() % PLAY_H)) << FP_SHIFT);
        } else if (edge == 2u) {
            rx = (int16_t)((uint16_t)rng8() << FP_SHIFT);
            ry = (int16_t)((PLAY_Y_MIN + (rng8() & 0x1Fu)) << FP_SHIFT);
        } else {
            rx = (int16_t)((uint16_t)rng8() << FP_SHIFT);
            ry = (int16_t)((192u + (rng8() & 0x1Fu)) << FP_SHIFT);
        }
        spawn_rock(3u, rx, ry, boost);
    }
}

static void reset_player(void) {
    plr_x         = 128 << FP_SHIFT;
    plr_y         = 112 << FP_SHIFT;
    plr_vx        = 0;
    plr_vy        = 0;
    plr_ang       = 0u;
    plr_alive     = 1u;
    plr_invuln    = 120u;
    plr_respawn   = 0u;
    plr_thrusting = 0u;
    plr_fire_cd   = 0u;
    plr_hyper_cd  = 0u;
    plr_turn_cd   = 0u;
}

static void start_new_game(void) {
    uint8_t i;
    for (i = 0; i < MAX_SHOTS; ++i)     shots[i].active = 0u;
    for (i = 0; i < MAX_UFO_SHOTS; ++i) ufo_shots[i].active = 0u;
    for (i = 0; i < MAX_SPARKS; ++i)    sparks[i].active = 0u;

    score            = 0u;
    lives            = 3u;
    wave             = 1u;
    wave_clear_timer = 0u;
    next_extra_life  = 1000u;
    ufo_active       = 0u;
    ufo_spawn_timer  = 540u;

    reset_player();
    start_wave(wave);

    fg_clear_rect(0u, 1u, 32u, 27u);
    draw_hud();
    fade_t     = 16u;
    game_state = STATE_PLAYING;
}

static void kill_player(void) {
    spawn_explosion(plr_x, plr_y);
    fx_flash(flash_red);
    shake_t     = 24u;
    plr_alive   = 0u;
    plr_respawn = 90u;
    if (lives > 0u) {
        --lives;
    }
    draw_hud();
    if (lives == 0u) {
        game_state = STATE_GAMEOVER;
        draw_gameover_overlay();
    }
}

static void split_rock(uint8_t idx) {
    uint8_t sz = rocks[idx].size;
    int16_t rx = rocks[idx].x;
    int16_t ry = rocks[idx].y;

    rocks[idx].active = 0u;
    spawn_explosion(rx, ry);

    if (sz == 3u) {
        shake_t = 8u;
        add_score(2u);  /* 20 pts */
        spawn_rock(2u, rx, ry, 0u);
        spawn_rock(2u, rx, ry, 0u);
    } else if (sz == 2u) {
        add_score(5u);  /* 50 pts */
        spawn_rock(1u, rx, ry, 1u);
        spawn_rock(1u, rx, ry, 1u);
    } else {
        add_score(10u); /* 100 pts */
    }
}

static void update_player(void) {
    uint8_t i;

    if (!plr_alive) {
        if (plr_respawn > 0u) {
            --plr_respawn;
            if (plr_respawn == 0u && lives > 0u) {
                reset_player();
            }
        }
        return;
    }

    if (plr_invuln > 0u)   --plr_invuln;
    if (plr_fire_cd > 0u)  --plr_fire_cd;
    if (plr_hyper_cd > 0u) --plr_hyper_cd;
    if (plr_turn_cd > 0u)  --plr_turn_cd;

    /* Rotate */
    if (plr_turn_cd == 0u) {
        if (pad1_state & NES_BTN_LEFT) {
            plr_ang = (uint8_t)((plr_ang - 1u) & 0x0Fu);
            plr_turn_cd = 3u;
        } else if (pad1_state & NES_BTN_RIGHT) {
            plr_ang = (uint8_t)((plr_ang + 1u) & 0x0Fu);
            plr_turn_cd = 3u;
        }
    }

    /* Thrust (UP or B) */
    if (pad1_state & (NES_BTN_UP | NES_BTN_B)) {
        plr_thrusting = 1u;
        if ((frame_cnt & 3u) == 0u) {    /* exhaust trail */
            spawn_spark(plr_x - (dir_x[plr_ang] << 1), plr_y - (dir_y[plr_ang] << 1),
                        (int8_t)(-(dir_x[plr_ang] / 4)),
                        (int8_t)(-(dir_y[plr_ang] / 4)), 0u);
        }
        if ((frame_cnt & 1u) == 0u) {
            int16_t nvx = (int16_t)plr_vx + (dir_x[plr_ang] >> 4);
            int16_t nvy = (int16_t)plr_vy + (dir_y[plr_ang] >> 4);
            if (nvx >  48) nvx =  48;
            if (nvx < -48) nvx = -48;
            if (nvy >  48) nvy =  48;
            if (nvy < -48) nvy = -48;
            plr_vx = (int8_t)nvx;
            plr_vy = (int8_t)nvy;
        }
    } else {
        plr_thrusting = 0u;
    }

    /* Gentle Atari 2600 drag */
    if ((frame_cnt & 15u) == 0u) {
        if (plr_vx > 0) --plr_vx;
        else if (plr_vx < 0) ++plr_vx;
        if (plr_vy > 0) --plr_vy;
        else if (plr_vy < 0) ++plr_vy;
    }

    /* Fire (A) */
    if ((pad1_state & NES_BTN_A) && plr_fire_cd == 0u) {
        for (i = 0; i < MAX_SHOTS; ++i) {
            if (!shots[i].active) {
                shots[i].active = 1u;
                shots[i].life   = 40u;
                shots[i].x      = plr_x + (dir_x[plr_ang] << 1);
                shots[i].y      = plr_y + (dir_y[plr_ang] << 1);
                shots[i].vx     = (int8_t)(dir_x[plr_ang] + (plr_vx >> 2));
                shots[i].vy     = (int8_t)(dir_y[plr_ang] + (plr_vy >> 2));
                plr_fire_cd     = 10u;
                break;
            }
        }
    }

    /* Hyperspace (DOWN) */
    if ((pad1_state & NES_BTN_DOWN) && !(pad1_prev & NES_BTN_DOWN) && plr_hyper_cd == 0u) {
        fx_flash(flash_white);
        spawn_spark(plr_x, plr_y, 0, 0, 0u);
        plr_x        = (int16_t)((16u + (rng8() % 224u)) << FP_SHIFT);
        plr_y        = (int16_t)((24u + (rng8() % 184u)) << FP_SHIFT);
        plr_vx       = 0;
        plr_vy       = 0;
        plr_hyper_cd = 60u;
        spawn_spark(plr_x, plr_y, 0, 0, 0u);
    }

    plr_x += plr_vx;
    plr_y += plr_vy;
    wrap_pos(&plr_x, &plr_y);
}

static void update_ufo(void) {
    uint8_t i;

    if (!ufo_active) {
        if (game_state != STATE_PLAYING) {
            return;
        }
        if (ufo_spawn_timer > 0u) {
            --ufo_spawn_timer;
        } else {
            uint8_t from_left = rng8() & 1u;
            ufo_active     = 1u;
            ufo_x          = from_left ? (-8 << FP_SHIFT) : (264 << FP_SHIFT);
            ufo_y          = (int16_t)((32u + (rng8() % 160u)) << FP_SHIFT);
            ufo_vx         = from_left ? 18 : -18;
            ufo_vy         = 0;
            ufo_dir_timer  = 45u;
            ufo_fire_timer = 55u;
        }
        return;
    }

    ufo_x += ufo_vx;
    ufo_y += ufo_vy;

    /* Leave screen smoothly past left/right clip bounds */
    if (ufo_x < (-10 << FP_SHIFT) || ufo_x > (266 << FP_SHIFT)) {
        ufo_active      = 0u;
        ufo_spawn_timer = (uint16_t)(420u + (rng8() & 0x7Fu));
        return;
    }
    if (ufo_y < FP_Y_MIN) ufo_y += FP_Y_SPAN;
    if (ufo_y >= FP_Y_MAX) ufo_y -= FP_Y_SPAN;

    /* Occasional vertical zig-zag */
    if (--ufo_dir_timer == 0u) {
        uint8_t r = rng8() & 3u;
        ufo_vy = (r == 0u) ? 14 : ((r == 1u) ? -14 : 0);
        ufo_dir_timer = (uint8_t)(35u + (rng8() & 0x1Fu));
    }

    /* Fire toward player (with slight Atari inaccuracy) */
    if (game_state == STATE_PLAYING && plr_alive && --ufo_fire_timer == 0u) {
        ufo_fire_timer = (uint8_t)(65u + (rng8() & 0x1Fu));
        for (i = 0; i < MAX_UFO_SHOTS; ++i) {
            if (!ufo_shots[i].active) {
                int16_t dx = (plr_x - ufo_x) >> FP_SHIFT;
                int16_t dy = (plr_y - ufo_y) >> FP_SHIFT;
                int8_t  svx = (dx > 16) ? 32 : ((dx < -16) ? -32 : 0);
                int8_t  svy = (dy > 16) ? 32 : ((dy < -16) ? -32 : 0);
                if (svx == 0 && svy == 0) svx = 32;
                ufo_shots[i].active = 1u;
                ufo_shots[i].life   = 65u;
                ufo_shots[i].x      = ufo_x;
                ufo_shots[i].y      = ufo_y;
                ufo_shots[i].vx     = svx;
                ufo_shots[i].vy     = svy;
                break;
            }
        }
    }
}

static void update_world(void) {
    uint8_t i, j, active_rocks;
    int16_t px, py;

    /* Move rocks */
    active_rocks = 0u;
    for (i = 0; i < MAX_ROCKS; ++i) {
        if (!rocks[i].active) continue;
        ++active_rocks;
        rocks[i].x += rocks[i].vx;
        rocks[i].y += rocks[i].vy;
        wrap_pos(&rocks[i].x, &rocks[i].y);
    }

    /* Move player shots */
    for (i = 0; i < MAX_SHOTS; ++i) {
        if (!shots[i].active) continue;
        if (--shots[i].life == 0u) {
            shots[i].active = 0u;
            continue;
        }
        shots[i].x += shots[i].vx;
        shots[i].y += shots[i].vy;
        wrap_pos(&shots[i].x, &shots[i].y);
    }

    /* Move UFO shots */
    for (i = 0; i < MAX_UFO_SHOTS; ++i) {
        if (!ufo_shots[i].active) continue;
        if (--ufo_shots[i].life == 0u) {
            ufo_shots[i].active = 0u;
            continue;
        }
        ufo_shots[i].x += ufo_shots[i].vx;
        ufo_shots[i].y += ufo_shots[i].vy;
        wrap_pos(&ufo_shots[i].x, &ufo_shots[i].y);
    }

    /* Move sparks/explosions */
    for (i = 0; i < MAX_SPARKS; ++i) {
        if (!sparks[i].active) continue;
        if (--sparks[i].timer == 0u) {
            sparks[i].active = 0u;
            continue;
        }
        sparks[i].x += sparks[i].vx;
        sparks[i].y += sparks[i].vy;
        wrap_pos(&sparks[i].x, &sparks[i].y);
    }

    update_ufo();

    if (game_state != STATE_PLAYING) {
        return;
    }

    /* Collisions: Player shots vs Rocks & UFO */
    for (i = 0; i < MAX_SHOTS; ++i) {
        int16_t sx, sy;
        if (!shots[i].active) continue;
        sx = shots[i].x >> FP_SHIFT;
        sy = shots[i].y >> FP_SHIFT;

        for (j = 0; j < MAX_ROCKS; ++j) {
            uint8_t rad;
            if (!rocks[j].active) continue;
            rad = (rocks[j].size == 3u) ? 9u : ((rocks[j].size == 2u) ? 7u : 5u);
            if (iabs8(sx - (rocks[j].x >> FP_SHIFT)) < rad &&
                iabs8(sy - (rocks[j].y >> FP_SHIFT)) < rad) {
                shots[i].active = 0u;
                split_rock(j);
                break;
            }
        }
        if (shots[i].active && ufo_active) {
            if (iabs8(sx - (ufo_x >> FP_SHIFT)) < 9u &&
                iabs8(sy - (ufo_y >> FP_SHIFT)) < 7u) {
                shots[i].active = 0u;
                ufo_active      = 0u;
                ufo_spawn_timer = 520u;
                spawn_explosion(ufo_x, ufo_y);
                fx_flash(flash_white);
                shake_t = 12u;
                add_score(20u); /* 200 pts */
            }
        }
    }

    /* Collisions: Player vs Rocks, UFO, UFO Shots */
    if (plr_alive && plr_invuln == 0u) {
        px = plr_x >> FP_SHIFT;
        py = plr_y >> FP_SHIFT;

        for (i = 0; i < MAX_ROCKS; ++i) {
            uint8_t rad;
            if (!rocks[i].active) continue;
            rad = (rocks[i].size == 3u) ? 10u : ((rocks[i].size == 2u) ? 8u : 6u);
            if (iabs8(px - (rocks[i].x >> FP_SHIFT)) < rad &&
                iabs8(py - (rocks[i].y >> FP_SHIFT)) < rad) {
                split_rock(i);
                kill_player();
                return;
            }
        }
        if (ufo_active) {
            if (iabs8(px - (ufo_x >> FP_SHIFT)) < 10u &&
                iabs8(py - (ufo_y >> FP_SHIFT)) < 8u) {
                ufo_active = 0u;
                spawn_explosion(ufo_x, ufo_y);
                kill_player();
                return;
            }
        }
        for (i = 0; i < MAX_UFO_SHOTS; ++i) {
            if (!ufo_shots[i].active) continue;
            if (iabs8(px - (ufo_shots[i].x >> FP_SHIFT)) < 6u &&
                iabs8(py - (ufo_shots[i].y >> FP_SHIFT)) < 6u) {
                ufo_shots[i].active = 0u;
                kill_player();
                return;
            }
        }
    }

    /* Next wave check */
    if (active_rocks == 0u && !ufo_active) {
        if (++wave_clear_timer >= 60u) {
            wave_clear_timer = 0u;
            ++wave;
            draw_hud();
            start_wave(wave);
        }
    }
}

/* ============================================================================
 * Sprite Rendering (into Shadow OAM, using HW X8/Y8 top/left clipping)
 * ============================================================================ */
static void render_sprites(void) {
    uint8_t i;

    oam_begin();

    /* Player ship */
    if (game_state != STATE_TITLE && plr_alive) {
        {
            uint8_t base = ship_ang_base[plr_ang];
            uint8_t art  = (uint8_t)((plr_thrusting && (frame_cnt & 2u))
                                     ? (SPR_SHIP_THR_BASE + (base << 2))
                                     : (SPR_SHIP_BASE + (base << 2)));
            oam_push(art,
                     (plr_x >> FP_SHIFT) - 8,
                     (plr_y >> FP_SHIFT) - 8,
                     1u, ship_ang_fx[plr_ang], ship_ang_fy[plr_ang],
                     plr_invuln ? OAM3_COMP_BLEND : OAM3_COMP_COPY);
        }
    }

    /* UFO */
    if (ufo_active) {
        uint8_t art = (frame_cnt & 8u) ? SPR_UFO_1 : SPR_UFO_0;
        oam_push(art,
                 (ufo_x >> FP_SHIFT) - 8,
                 (ufo_y >> FP_SHIFT) - 8,
                 1u, 0u, 0u, OAM3_COMP_COPY);
    }

    /* Player shots */
    for (i = 0; i < MAX_SHOTS; ++i) {
        if (!shots[i].active) continue;
        oam_push(SPR_SHOT_PLR,
                 (shots[i].x >> FP_SHIFT) - 4,
                 (shots[i].y >> FP_SHIFT) - 4,
                 0u, 0u, 0u, OAM3_COMP_SATADD);
    }

    /* UFO shots */
    for (i = 0; i < MAX_UFO_SHOTS; ++i) {
        if (!ufo_shots[i].active) continue;
        oam_push(SPR_SHOT_UFO,
                 (ufo_shots[i].x >> FP_SHIFT) - 4,
                 (ufo_shots[i].y >> FP_SHIFT) - 4,
                 0u, 0u, 0u, OAM3_COMP_SATADD);
    }

    /* Explosions & sparks */
    for (i = 0; i < MAX_SPARKS; ++i) {
        if (!sparks[i].active) continue;
        if (sparks[i].is_big) {
            uint8_t art = (sparks[i].timer > 12u) ? SPR_EXP_0 :
                          ((sparks[i].timer > 6u) ? SPR_EXP_1 : SPR_EXP_2);
            oam_push(art,
                     (sparks[i].x >> FP_SHIFT) - 8,
                     (sparks[i].y >> FP_SHIFT) - 8,
                     1u, 0u, 0u, OAM3_LAYER2 | OAM3_COMP_SATADD);
        } else {
            oam_push(SPR_SPARK,
                     (sparks[i].x >> FP_SHIFT) - 4,
                     (sparks[i].y >> FP_SHIFT) - 4,
                     0u, 0u, 0u, OAM3_COMP_SATADD);
        }
    }

    /* Asteroids */
    for (i = 0; i < MAX_ROCKS; ++i) {
        uint8_t v, art, sz16;
        int16_t half;
        if (!rocks[i].active) continue;
        v = rocks[i].variant;
        if (rocks[i].size == 3u) {
            art  = (uint8_t)(SPR_ROCK_L_BASE + ((v & 3u) << 2));
            sz16 = 1u;
            half = 8;
        } else if (rocks[i].size == 2u) {
            art  = (uint8_t)(SPR_ROCK_M_BASE + ((v % 3u) << 2));
            sz16 = 1u;
            half = 8;
        } else {
            art  = (uint8_t)(SPR_ROCK_S_BASE + (v % 3u));
            sz16 = 0u;
            half = 4;
        }
        oam_push(art,
                 (rocks[i].x >> FP_SHIFT) - half,
                 (rocks[i].y >> FP_SHIFT) - half,
                 sz16, (uint8_t)((v >> 2) & 1u), (uint8_t)((v >> 3) & 1u),
                 OAM3_COMP_COPY);
    }
}

/* ============================================================================
 * Display FX: fx_tick() computes during the frame, fx_flush() writes in vblank
 * ============================================================================ */
static void fx_tick(void) {
    int16_t x, y;
    int8_t mag;

    shake_x = 0;
    shake_y = 0;
    if (game_state == STATE_PAUSED) {
        return;
    }

    /* Starfield drifts, and slides against the ship's motion */
    x = (int16_t)bg_px + 1;
    y = (int16_t)bg_py;
    if (game_state == STATE_PLAYING && plr_alive) {
        x += plr_vx / 4;
        y += plr_vy / 4;
    }
    if (x < 0) x += BG_SPAN_X;
    if (x >= (int16_t)BG_SPAN_X) x -= BG_SPAN_X;
    if (y < 0) y += BG_SPAN_Y;
    if (y >= (int16_t)BG_SPAN_Y) y -= BG_SPAN_Y;
    bg_px = (uint16_t)x;
    bg_py = (uint16_t)y;

    if (shake_t) {
        --shake_t;
        mag = (shake_t > 12u) ? 3 : ((shake_t > 4u) ? 2 : 1);
        shake_x = (shake_t & 2u) ? mag : -mag;
        shake_y = (shake_t & 1u) ? mag : -mag;
    }
    if (flash_t) --flash_t;
    if (fade_t)  --fade_t;
}

static void fx_flush(void) {
    /* Lit pixel offset and colour for each of the 4 star tiles */
    static const uint8_t star_off[4] = { 26u, 53u, 14u, 41u };
    static const uint8_t star_col[4] = { COL_DGRAY, COL_BLUE, COL_GRAY, COL_GOLD };
    uint16_t x = (uint16_t)((bg_px >> 4) + BG_SPAN_X / 16u + shake_x) % (BG_SPAN_X / 16u);
    uint16_t y = (uint16_t)((bg_py >> 4) + BG_SPAN_Y / 16u + shake_y) % (BG_SPAN_Y / 16u);
    uint8_t add = flash_t ? flash_tab[(flash_t - 1u) >> 2] : 0u;
    uint8_t sub = fade_t ? fade_lvl[(fade_t - 1u) >> 2] : 0u;
    uint8_t k, n;

    if (game_state == STATE_PAUSED) {
        add = 0u;
        sub = 0x49u;    /* dim the frozen frame */
    }

    vram_set_addr(VRAM_BG_FINE_SCROLL, 1u);
    TILE_DATA = FINE_SCROLL_PACK(x, y);
    vram_set_addr(VRAM_BG_OFF_X, 1u);
    TILE_DATA = (uint8_t)(x >> 3);
    TILE_DATA = (uint8_t)(y >> 3);
    vram_set_addr(VRAM_BG_SAT_ADD, 1u);
    TILE_DATA = add;
    TILE_DATA = sub;

    /* Twinkle: dim or restore one star tile every 16 frames */
    if ((frame_cnt & 15u) == 0u) {
        k = (uint8_t)((frame_cnt >> 4) & 7u);
        n = (uint8_t)(k & 3u);
        vram_set_addr((uint16_t)(VRAM_BG_TILE_ART + ((uint16_t)(n + 1u) << 6) + star_off[n]), 1u);
        TILE_DATA = (k & 4u) ? COL_DBLUE : star_col[n];
    }
}

/* ============================================================================
 * Main
 * ============================================================================ */
int main(void) {
    uint8_t running = 1u;

    rng_state = 0xACE1u;
    hi_score  = 0u;
    score     = 0u;
    lives     = 3u;
    wave      = 1u;
    frame_cnt = 0u;

    controller_init(NES_BANK);

    /* Blank display and wipe all 20 KB of Tilemode VRAM (clears sat_add/sub & FG attrs) */
    VIDEO_CTRL = VIDEO_CTRL_TILEMODE_MASK | VIDEO_CTRL_DISPLAYOFF_MASK;
    vram_clear_all();

    load_all_art();
    init_starfield_bg();
    fg_clear_rect(0u, 0u, 32u, 28u);

    vram_set_addr(VRAM_LAYER_CTRL, 1u);
    TILE_DATA = LAYER_ALL_EN;  /* 0x2900: BG + SPR1 + FG + SPR2 */
    TILE_DATA = 0u;            /* 0x2901: BG fine scroll */
    TILE_DATA = COL_BLACK;     /* 0x2902: BG default color */
    TILE_DATA = 0u;            /* 0x2903: BG off X */
    TILE_DATA = 0u;            /* 0x2904: BG off Y */
    TILE_DATA = 0u;            /* 0x2905: FG fine scroll */
    TILE_DATA = COL_TRANS;     /* 0x2906: FG default color */
    TILE_DATA = 0u;            /* 0x2907: FG off X */
    TILE_DATA = 0u;            /* 0x2908: FG off Y */
    TILE_DATA = 0u;            /* 0x2909: Full-frame sat add = NOP */
    TILE_DATA = 0u;            /* 0x290A: Full-frame sat sub = NOP */

    /* Attract mode background rocks + Title overlay */
    game_state = STATE_TITLE;
    ufo_active = 0u;
    start_wave(2u);
    draw_hud();
    draw_title_overlay();

    /* Turn display back on cleanly */
    VIDEO_CTRL = VIDEO_CTRL_TILEMODE_MASK;

    /* Clear any stale VSync flag */
    INT_PENDING = INT_VGA_VSYNC_MASK;

    while (running) {
        wait_vsync();
        oam_flush();
        fx_flush();
        ++frame_cnt;

        controller_poll_update(NES_BANK);
        if (check_uart_quit() || check_pad_quit()) {
            running = 0u;
            break;
        }

        if (game_state == STATE_TITLE) {
            rng8(); /* stir entropy on title screen */
            update_world();
            if (start_pressed_edge() ||
                ((pad1_state & NES_BTN_A) && !(pad1_prev & NES_BTN_A))) {
                start_new_game();
            }
        } else if (game_state == STATE_PLAYING) {
            if (start_pressed_edge()) {
                game_state = STATE_PAUSED;
                draw_pause_overlay();
            } else {
                update_player();
                update_world();
            }
        } else if (game_state == STATE_PAUSED) {
            if (start_pressed_edge()) {
                fg_clear_rect(7u, 10u, 18u, 8u);
                game_state = STATE_PLAYING;
            }
        } else if (game_state == STATE_GAMEOVER) {
            update_world();
            if (start_pressed_edge() ||
                ((pad1_state & NES_BTN_A) && !(pad1_prev & NES_BTN_A))) {
                start_new_game();
            }
        }

        fx_tick();
        render_sprites();
    }

    /* Clean exit back to text mode */
    VIDEO_CTRL = 0u;
    c_clear(' ');
    c_gotoxy(0u, 0u);
    c_puts("ASTEROIDS EXITED.\r\n");
    return 0;
}