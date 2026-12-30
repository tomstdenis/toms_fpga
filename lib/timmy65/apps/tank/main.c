/*
 * Timmy65 Tank Battle - Tilemode v2 Edition (main.c)
 *
 * Controls (NES controller on NES_CONTROLLER_BANK):
 *   LEFT / RIGHT   : Rotate tank (32 directions, 11.25 deg steps)
 *   UP / DOWN      : Drive forward / reverse
 *   A              : Fire cannon (shells ricochet once off stone walls)
 *   B              : Fast-turn / boost
 *   START          : Restart after Game Over
 *   SELECT + START : Quit to text mode
 *   UART 'q' / 'Q' : Quit to text mode
 */

#include <stdint.h>
#include "timmy65.h"

/* ============================================================================
 * Configuration
 * ============================================================================ */
#define NES_CONTROLLER_BANK     3u

#define SCREEN_W                256
#define SCREEN_H                224
#define MAP_W                   32
#define MAP_H                   28
#define MAP_VRAM_STRIDE         33
#define HUD_ROWS                2

#define MAX_TANKS               5   /* slot 0 = player, slots 1..4 = AI */
#define MAX_BULLETS             12
#define MAX_EXPLOSIONS          8
#define NUM_ARENAS              3

#define NUM_DIRS                32u
#define DIR_MASK                31u
#define PLAYER_MAX_HP           8u  /* 8 half-hearts = 4 HUD heart slots */

#define FLASH_WARM              0u
#define FLASH_RED               1u

/* ============================================================================
 * RGB332 Color Helpers (0xE3 is chroma-key transparent)
 * ============================================================================ */
#define RGB332(r, g, b) \
    ((uint8_t)((((uint8_t)(r) & 7u) << 5) | (((uint8_t)(g) & 7u) << 2) | ((uint8_t)(b) & 3u)))

#define COL_TRANSP              TRANSPARENT_PIXEL
#define COL_INK                 0x00u

/* ============================================================================
 * Tile & Sprite Index Map
 * ============================================================================ */
/* BG tiles (VRAM 0x1000) */
#define BG_SAND0                0u
#define BG_SAND1                1u
#define BG_SAND2                2u
#define BG_SAND3                3u
#define BG_STONE                4u
#define BG_BRICK                5u
#define BG_BRICK_CRACK          6u
#define BG_RUBBLE               7u
#define BG_WATER                8u
#define BG_BORDER               9u

/* FG tiles (VRAM 0x0000) */
#define FG_EMPTY                0u
#define FG_BUSH                 1u
#define FG_HUD_BG               2u
#define FG_HEART_FULL           3u
#define FG_HEART_HALF           4u
#define FG_HEART_EMPTY          5u
#define FG_ENEMY_ICON           6u
#define FG_SHADOW_RIGHT         7u  /* cast by wall to the right */
#define FG_SHADOW_TOP           8u  /* cast by wall above */
#define FG_SHADOW_BOTH          9u  /* cast by wall to right + above */
#define FG_SHADOW_CORNER        10u /* cast by wall diagonally above-right */
#define FG_SCORCH               11u /* burn mark quarter, satsub */
#define FG_DIGIT_BASE           16u /* 16..25 = '0'..'9' */
#define FG_ALPHA_BASE           26u /* 26..51 = 'A'..'Z' */

/* Sprite art indices (VRAM 0x3000 + idx*64; 16x16 uses 4 slots each) */
#define SPR_TANK_PLAYER_BASE    0u   /* 0, 4, 8, 12, 16 */
#define SPR_TANK_SCOUT_BASE     20u  /* 20, 24, 28, 32, 36 */
#define SPR_TANK_STRIKER_BASE   40u  /* 40, 44, 48, 52, 56 */
#define SPR_TANK_HEAVY_BASE     60u  /* 60, 64, 68, 72, 76 */
#define SPR_EXPLODE_BASE        80u  /* 80, 84, 88, 92 */

/* 8x8 sprites (1 slot each) */
#define SPR_SPARK               99u
#define SPR_PICKUP_HP           100u

/* 16x16 additive glow sprites (4 slots each, safely <= 124) */
#define SPR_GLOW_PLAYER         104u /* 104..107 */
#define SPR_GLOW_PICKUP         108u /* 108..111 */
#define SPR_BULLET_PLAYER       112u /* 112..115 */
#define SPR_BULLET_ENEMY        116u /* 116..119 */
#define SPR_BULLET_HEAVY        120u /* 120..123 */
#define SPR_TANK_SHADOW         124u /* 124..127 */

/* Arena cell types */
#define CELL_OPEN               0u
#define CELL_STONE              1u
#define CELL_BRICK2             2u  /* 2 HP brick */
#define CELL_BRICK1             3u  /* 1 HP cracked brick */
#define CELL_WATER              4u
#define CELL_BUSH               5u  /* Passable, drawn on FG layer */
#define CELL_BORDER             6u
#define CELL_SCORCH             8u  /* 8..11: passable, one quarter of a burn */

/* Tank types */
#define TANK_PLAYER             0u
#define TANK_SCOUT              1u
#define TANK_STRIKER            2u
#define TANK_HEAVY              3u

/* ============================================================================
 * Data Structures
 * ============================================================================ */
typedef struct {
    uint8_t  active;
    uint8_t  type;
    uint8_t  hp;          /* In half-hearts for player (0..8) */
    uint8_t  max_hp;
    uint16_t x;           /* 8.8 fixed point (top-left of 16x16 sprite) */
    uint16_t y;
    uint8_t  dir;         /* 0..31 (0 = East, 8 = South, 16 = West, 24 = North) */
    uint8_t  turn_cd;
    uint8_t  fire_cd;
    uint8_t  invuln;
    uint8_t  ai_timer;
    uint8_t  ai_goal_dir;
    uint8_t  ai_mode;
} Tank;

typedef struct {
    uint8_t  active;
    uint8_t  owner;       /* 0 = player, 1..4 = AI */
    uint8_t  spr_idx;
    uint8_t  bounces;
    uint8_t  life;
    uint16_t x;           /* 8.8 fixed point (center of bullet) */
    uint16_t y;
    int16_t  vx;
    int16_t  vy;
} Bullet;

typedef struct {
    uint8_t active;
    uint8_t x;
    uint8_t y;
    uint8_t timer;
    uint8_t is_big;
} Explosion;

typedef struct {
    uint8_t active;
    uint8_t x;
    uint8_t y;
    uint8_t timer;
} Pickup;

/* ============================================================================
 * Static Game State & Buffers
 * ============================================================================ */
static uint8_t   arena[MAP_H][MAP_W];
static uint8_t   oam_buf[64 * 4];
static uint8_t   work_buf[256];
static Tank      tanks[MAX_TANKS];
static Bullet    bullets[MAX_BULLETS];
static Explosion explosions[MAX_EXPLOSIONS];
static Pickup    pickup;

static uint16_t  score;
static uint8_t   wave;
static uint8_t   game_over;
static uint8_t   wave_banner_timer;
static uint16_t  frame_count;
static uint16_t  rng_state = 0xACE1u;

/* Full-frame saturated FX state */
static uint8_t   fx_flash;
static uint8_t   fx_flash_type;

/* ============================================================================
 * Lookup Tables (32 directions, clockwise from +X, 11.25 deg each)
 * ============================================================================ */
static const int16_t dir_cos[32] = {
     256,  251,  237,  213,  181,  142,   98,   50,
       0,  -50,  -98, -142, -181, -213, -237, -251,
    -256, -251, -237, -213, -181, -142,  -98,  -50,
       0,   50,   98,  142,  181,  213,  237,  251
};
static const int16_t dir_sin[32] = {
       0,   50,   98,  142,  181,  213,  237,  251,
     256,  251,  237,  213,  181,  142,   98,   50,
       0,  -50,  -98, -142, -181, -213, -237, -251,
    -256, -251, -237, -213, -181, -142,  -98,  -50
};

/* Angles in degrees for the 5 precomputed frames: 0, 22.5, 45, 67.5, 90 */
static const int16_t rot_cos[5] = { 256, 237, 181,  98,   0 };
static const int16_t rot_sin[5] = {   0,  98, 181, 237, 256 };

/* Map 32 dirs -> (frame 0..4, flip_x, flip_y) using 90-deg octant symmetry */
static const uint8_t dir_frame[32] = {
    0, 1, 1, 2, 2, 3, 3, 4,   /*  0.. 7: E -> SE -> S */
    4, 3, 3, 2, 2, 1, 1, 0,   /*  8..15: S -> SW -> W */
    0, 1, 1, 2, 2, 3, 3, 4,   /* 16..23: W -> NW -> N */
    4, 3, 3, 2, 2, 1, 1, 0    /* 24..31: N -> NE -> E */
};

static const uint8_t dir_fx[32] = {
    0, 0, 0, 0, 0, 0, 0, 0,   /*  0.. 7 */
    1, 1, 1, 1, 1, 1, 1, 1,   /*  8..15 */
    1, 1, 1, 1, 1, 1, 1, 1,   /* 16..23 */
    0, 0, 0, 0, 0, 0, 0, 0    /* 24..31 */
};

static const uint8_t dir_fy[32] = {
    0, 0, 0, 0, 0, 0, 0, 0,   /*  0.. 7 */
    0, 0, 0, 0, 0, 0, 0, 0,   /*  8..15 */
    1, 1, 1, 1, 1, 1, 1, 1,   /* 16..23 */
    1, 1, 1, 1, 1, 1, 1, 1    /* 24..31 */
};

/* ============================================================================
 * Canonical 16x16 Tank Template (Facing East / 0 deg, symmetric about Y=7.5)
 * ============================================================================ */
static const uint8_t tank_template[16][16] = {
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,1,2,3,2,3,2,3,2,1,0,0,0,0},
    {0,0,1,2,2,2,2,2,2,2,2,2,1,0,0,0},
    {0,0,1,4,5,5,5,5,5,5,5,4,1,0,0,0},
    {0,0,1,4,5,6,6,6,6,5,4,1,0,0,0,0},
    {0,0,1,4,5,6,7,7,6,5,4,1,1,1,1,0},
    {0,0,1,4,5,6,7,7,6,6,6,7,7,7,7,1},
    {0,0,1,4,5,6,7,7,6,6,6,7,7,7,7,1},
    {0,0,1,4,5,6,7,7,6,5,4,1,1,1,1,0},
    {0,0,1,4,5,6,6,6,6,5,4,1,0,0,0,0},
    {0,0,1,4,5,5,5,5,5,5,5,4,1,0,0,0},
    {0,0,1,2,2,2,2,2,2,2,2,2,1,0,0,0},
    {0,0,0,1,2,3,2,3,2,3,2,1,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}
};

/* 4 rich RGB332 tank palettes (indices 0..7) */
static const uint8_t tank_palettes[4][8] = {
    /* Player: Emerald / Olive armor + Gold hatch/barrel */
    { COL_TRANSP, COL_INK, RGB332(2,2,1), RGB332(4,4,2),
      RGB332(0,3,0), RGB332(1,5,1), RGB332(3,7,1), RGB332(7,6,1) },
    /* Scout: Crimson / Scarlet + Bright Orange accent */
    { COL_TRANSP, COL_INK, RGB332(2,1,1), RGB332(4,2,1),
      RGB332(3,0,0), RGB332(6,1,0), RGB332(7,3,1), RGB332(7,5,0) },
    /* Striker: Cobalt / Steel Blue + Ice Cyan accent */
    { COL_TRANSP, COL_INK, RGB332(1,2,2), RGB332(3,4,3),
      RGB332(0,1,2), RGB332(1,3,3), RGB332(3,5,3), RGB332(5,7,3) },
    /* Heavy: Desert Amber / Gold + Magenta-Red core */
    { COL_TRANSP, COL_INK, RGB332(2,2,1), RGB332(4,3,1),
      RGB332(3,2,0), RGB332(6,4,0), RGB332(7,6,1), RGB332(7,1,2) }
};

/* Compact 5x5 font bitmaps: 0..9 then A..Z */
static const uint8_t font5x5[36][5] = {
    {0x0E,0x11,0x13,0x15,0x0E}, {0x04,0x0C,0x04,0x04,0x0E},
    {0x0E,0x11,0x06,0x08,0x1F}, {0x1E,0x01,0x0E,0x01,0x1E},
    {0x12,0x12,0x1F,0x02,0x02}, {0x1F,0x10,0x1E,0x01,0x1E},
    {0x0E,0x10,0x1E,0x11,0x0E}, {0x1F,0x01,0x02,0x04,0x04},
    {0x0E,0x11,0x0E,0x11,0x0E}, {0x0E,0x11,0x0F,0x01,0x0E},
    {0x0E,0x11,0x1F,0x11,0x11}, {0x1E,0x11,0x1E,0x11,0x1E},
    {0x0E,0x11,0x10,0x11,0x0E}, {0x1C,0x12,0x11,0x12,0x1C},
    {0x1F,0x10,0x1E,0x10,0x1F}, {0x1F,0x10,0x1E,0x10,0x10},
    {0x0E,0x10,0x13,0x11,0x0E}, {0x11,0x11,0x1F,0x11,0x11},
    {0x0E,0x04,0x04,0x04,0x0E}, {0x07,0x02,0x02,0x12,0x0C},
    {0x11,0x12,0x1C,0x12,0x11}, {0x10,0x10,0x10,0x10,0x1F},
    {0x11,0x1B,0x15,0x11,0x11}, {0x11,0x19,0x15,0x13,0x11},
    {0x0E,0x11,0x11,0x11,0x0E}, {0x1E,0x11,0x1E,0x10,0x10},
    {0x0E,0x11,0x15,0x12,0x0D}, {0x1E,0x11,0x1E,0x12,0x11},
    {0x0F,0x10,0x0E,0x01,0x1E}, {0x1F,0x04,0x04,0x04,0x04},
    {0x11,0x11,0x11,0x11,0x0E}, {0x11,0x11,0x11,0x0A,0x04},
    {0x11,0x11,0x15,0x1B,0x11}, {0x11,0x0A,0x04,0x0A,0x11},
    {0x11,0x0A,0x04,0x04,0x04}, {0x1F,0x02,0x04,0x08,0x1F}
};

/* ============================================================================
 * Low-Level Hardware & Utility Helpers
 * ============================================================================ */
/* Snap small off-axis sine/cosine to 0 so horizontal/vertical tanks don't drift */
static int16_t clean_cos(uint8_t dir) {
    int16_t v = dir_cos[dir & DIR_MASK];
    return (v > -64 && v < 64) ? 0 : v;
}

static int16_t clean_sin(uint8_t dir) {
    int16_t v = dir_sin[dir & DIR_MASK];
    return (v > -64 && v < 64) ? 0 : v;
}

static uint8_t rng8(void) {
    uint16_t bit = ((rng_state >> 0) ^ (rng_state >> 2) ^
                    (rng_state >> 3) ^ (rng_state >> 5)) & 1u;
    rng_state = (rng_state >> 1) | (bit << 15);
    return (uint8_t)(rng_state & 0xFFu);
}

static void vram_set_addr(uint16_t addr, uint8_t stride) {
    TILE_ADDR_LO = (uint8_t)(addr & 0xFFu);
    TILE_ADDR_HI = (uint8_t)(addr >> 8);
    TILE_ADDR_STRIDE = stride;
}

static void vram_write_block(uint16_t addr, const uint8_t *src, uint16_t len) {
    uint16_t i;
    vram_set_addr(addr, 1u);
    for (i = 0; i < len; ++i) {
        TILE_DATA = src[i];
    }
}

static void vram_fill(uint16_t addr, uint8_t val, uint16_t len) {
    uint16_t i;
    vram_set_addr(addr, 1u);
    for (i = 0; i < len; ++i) {
        TILE_DATA = val;
    }
}

static void set_bg_tile(uint8_t tx, uint8_t ty, uint8_t tile) {
    uint16_t addr = VRAM_BG_TILE_MAP + (uint16_t)ty * MAP_VRAM_STRIDE + tx;
    vram_set_addr(addr, 1u);
    TILE_DATA = tile;
}

static void set_fg_tile(uint8_t tx, uint8_t ty, uint8_t tile) {
    uint16_t addr = VRAM_FG_TILE_MAP + (uint16_t)ty * MAP_VRAM_STRIDE + tx;
    vram_set_addr(addr, 1u);
    TILE_DATA = tile;
}

static void set_fg_attr(uint8_t tx, uint8_t ty, uint8_t attr) {
    uint16_t addr = VRAM_FG_TILE_ATTR + (uint16_t)ty * MAP_VRAM_STRIDE + tx;
    vram_set_addr(addr, 1u);
    TILE_DATA = attr;
}

static void trigger_flash(uint8_t frames, uint8_t type) {
    if (type == FLASH_RED || fx_flash_type != FLASH_RED || fx_flash == 0u) {
        fx_flash = frames;
        fx_flash_type = type;
    }
}

static void flush_frame_fx(void) {
    static const uint8_t red_ramp[6]  = { 0x00u, 0x20u, 0x40u, 0x60u, 0x80u, 0xA0u };
    static const uint8_t warm_ramp[5] = { 0x00u, 0x24u, 0x25u, 0x49u, 0x6Du };
    uint8_t sat_add = 0x00u;
    uint8_t sat_sub = 0x00u;

    if (game_over) {
        sat_sub = 0x0Eu; /* Crimson Game Over tint */
    } else if (fx_flash > 0u) {
        if (fx_flash_type == FLASH_RED) {
            uint8_t step = (uint8_t)((fx_flash + 1u) >> 1);
            if (step > 5u) step = 5u;
            sat_add = red_ramp[step];
        } else {
            uint8_t step = (uint8_t)((fx_flash + 1u) >> 1);
            if (step > 4u) step = 4u;
            sat_add = warm_ramp[step];
        }
    }

    vram_set_addr(VRAM_BG_SAT_ADD, 1u);
    TILE_DATA = sat_add;
    TILE_DATA = sat_sub;
}

static void wait_vsync(void) {
    INT_PENDING = INT_VGA_VSYNC_MASK;
    while (!(INT_PENDING & INT_VGA_VSYNC_MASK)) {
    }
    INT_PENDING = INT_VGA_VSYNC_MASK;
}

/* Fast integer 32-direction atan2 (returns 0..31) */
static uint8_t atan2_32(int16_t dx, int16_t dy) {
    uint16_t ax = (dx < 0) ? (uint16_t)(-dx) : (uint16_t)dx;
    uint16_t ay = (dy < 0) ? (uint16_t)(-dy) : (uint16_t)dy;
    uint8_t o;

    if (ay * 10u < ax) {
        o = 0u;
    } else if (ay * 3u < ax) {
        o = 1u;
    } else if (ay * 5u < ax * 3u) {
        o = 2u;
    } else if (ay * 5u < ax * 6u) {
        o = 3u;
    } else if (ay * 6u < ax * 5u) {
        o = 4u;
    } else if (ay * 3u < ax * 5u) {
        o = 5u;
    } else if (ax * 3u < ay) {
        o = 6u;
    } else if (ax * 10u < ay) {
        o = 7u;
    } else {
        o = 4u;
    }

    if (dx >= 0) {
        return (dy >= 0) ? o : (uint8_t)((NUM_DIRS - o) & DIR_MASK);
    } else {
        return (dy >= 0) ? (uint8_t)(16u - o) : (uint8_t)(16u + o);
    }
}

/* ============================================================================
 * Procedural RGB332 Art Generation (Tiles + Rotated 16x16 Tank Sprites)
 * ============================================================================ */
static void build_bg_tiles(void) {
    uint8_t x, y, v, c;
    uint16_t base = VRAM_BG_TILE_ART;

    for (v = 0; v < 4u; ++v) {
        for (y = 0; y < 8u; ++y) {
            for (x = 0; x < 8u; ++x) {
                uint8_t h = (uint8_t)((x * 13u + y * 29u + v * 53u) & 31u);
                if (h == 3u) {
                    c = RGB332(7, 6, 2);
                } else if (h == 11u || h == 23u) {
                    c = RGB332(5, 4, 1);
                } else {
                    c = RGB332(6, 5, 1);
                }
                work_buf[(y << 3) + x] = c;
            }
        }
        vram_write_block(base + (uint16_t)v * 64u, work_buf, 64u);
    }

    /* Tile 4: Indestructible beveled stone wall */
    for (y = 0; y < 8u; ++y) {
        for (x = 0; x < 8u; ++x) {
            if (x == 0u || y == 0u) {
                c = RGB332(5, 6, 3);
            } else if (x == 7u || y == 7u) {
                c = RGB332(1, 2, 1);
            } else if (y == 4u || (x == 4u && y < 4u) || (x == 2u && y > 4u)) {
                c = RGB332(2, 2, 2);
            } else {
                c = ((x ^ y) & 1u) ? RGB332(3, 4, 2) : RGB332(4, 4, 2);
            }
            work_buf[(y << 3) + x] = c;
        }
    }
    vram_write_block(base + (uint16_t)BG_STONE * 64u, work_buf, 64u);

    /* Tile 5: Destructible terracotta brick wall */
    for (y = 0; y < 8u; ++y) {
        for (x = 0; x < 8u; ++x) {
            uint8_t mortar = (y == 0u || y == 4u ||
                             (y < 4u && x == 0u) || (y > 4u && x == 4u));
            if (mortar) {
                c = RGB332(3, 2, 1);
            } else if (y == 1u || y == 5u) {
                c = RGB332(7, 3, 1);
            } else if (y == 3u || y == 7u) {
                c = RGB332(4, 1, 0);
            } else {
                c = RGB332(6, 2, 0);
            }
            work_buf[(y << 3) + x] = c;
        }
    }
    vram_write_block(base + (uint16_t)BG_BRICK * 64u, work_buf, 64u);

    /* Tile 6: Cracked brick wall */
    for (y = 0; y < 8u; ++y) {
        for (x = 0; x < 8u; ++x) {
            uint8_t idx = (uint8_t)((y << 3) + x);
            if ((x == y) || (x + y == 7u && y > 2u) || (x == 3u && y == 2u)) {
                work_buf[idx] = COL_INK;
            }
        }
    }
    vram_write_block(base + (uint16_t)BG_BRICK_CRACK * 64u, work_buf, 64u);

    /* Tile 7: Rubble */
    for (y = 0; y < 8u; ++y) {
        for (x = 0; x < 8u; ++x) {
            int8_t dx = (int8_t)x - 4;
            int8_t dy = (int8_t)y - 4;
            uint8_t d2 = (uint8_t)(dx * dx + dy * dy);
            if (d2 <= 3u) {
                c = RGB332(2, 1, 0);
            } else if (d2 <= 8u) {
                c = ((x + y) & 1u) ? RGB332(5, 2, 0) : RGB332(3, 2, 1);
            } else {
                c = RGB332(6, 5, 1);
            }
            work_buf[(y << 3) + x] = c;
        }
    }
    vram_write_block(base + (uint16_t)BG_RUBBLE * 64u, work_buf, 64u);

    /* Tile 8: Shimmering water */
    for (y = 0; y < 8u; ++y) {
        for (x = 0; x < 8u; ++x) {
            if ((y == 2u && x >= 1u && x <= 4u) || (y == 6u && x >= 3u && x <= 6u)) {
                c = RGB332(3, 7, 3);
            } else if ((y == 3u && x >= 2u && x <= 5u) || (y == 7u && x >= 4u)) {
                c = RGB332(1, 5, 3);
            } else {
                c = ((x + y) & 1u) ? RGB332(0, 3, 3) : RGB332(0, 2, 2);
            }
            work_buf[(y << 3) + x] = c;
        }
    }
    vram_write_block(base + (uint16_t)BG_WATER * 64u, work_buf, 64u);

    /* Tile 9: Steel perimeter fortress wall */
    for (y = 0; y < 8u; ++y) {
        for (x = 0; x < 8u; ++x) {
            if (x == 0u || y == 0u) {
                c = RGB332(4, 5, 3);
            } else if (x == 7u || y == 7u) {
                c = COL_INK;
            } else if ((x == 2u || x == 5u) && (y == 2u || y == 5u)) {
                c = RGB332(6, 6, 3);
            } else {
                c = RGB332(2, 3, 2);
            }
            work_buf[(y << 3) + x] = c;
        }
    }
    vram_write_block(base + (uint16_t)BG_BORDER * 64u, work_buf, 64u);
}

static void build_fg_tiles(void) {
    uint8_t x, y, i, c;
    uint16_t base = VRAM_FG_TILE_ART;

    /* Tile 0: Transparent (0xE3 chroma key) */
    vram_fill(base, COL_TRANSP, 64u);

    /* Tile 1: Camo bush (ragged edges, drawn 50/50 so tanks show through) */
    for (y = 0; y < 8u; ++y) {
        for (x = 0; x < 8u; ++x) {
            uint8_t h = (uint8_t)((x * 11u + y * 7u + x * y * 3u) & 15u);
            if ((x == 0u || x == 7u || y == 0u || y == 7u) && h < 6u) {
                c = COL_TRANSP;
            } else if (h < 3u) {
                c = RGB332(3, 7, 0);
            } else if (h < 10u) {
                c = RGB332(0, 5, 0);
            } else {
                c = RGB332(0, 2, 0);
            }
            work_buf[(y << 3) + x] = c;
        }
    }
    vram_write_block(base + (uint16_t)FG_BUSH * 64u, work_buf, 64u);

    /* Tile 11: top-left quarter of a ragged burn mark */
    for (y = 0; y < 8u; ++y) {
        for (x = 0; x < 8u; ++x) {
            uint8_t d2 = (uint8_t)((7u - x) * (7u - x) + (7u - y) * (7u - y));
            if (d2 <= 14u) {
                c = RGB332(3, 3, 1);
            } else if (d2 <= 34u || (d2 <= 60u && ((x ^ y) & 1u))) {
                c = RGB332(2, 2, 0);
            } else {
                c = COL_TRANSP;
            }
            work_buf[(y << 3) + x] = c;
        }
    }
    vram_write_block(base + (uint16_t)FG_SCORCH * 64u, work_buf, 64u);

    /* Tile 2: HUD steel background */
    for (y = 0; y < 8u; ++y) {
        c = (y == 0u) ? RGB332(2, 3, 2) :
            (y == 7u) ? RGB332(0, 1, 1) : RGB332(1, 1, 2);
        for (x = 0; x < 8u; ++x) {
            work_buf[(y << 3) + x] = c;
        }
    }
    vram_write_block(base + (uint16_t)FG_HUD_BG * 64u, work_buf, 64u);

    /* Tiles 3, 4, 5: Full, Half, and Empty armor heart pips */
    {
        static const uint8_t heart_rows[8] = {
            0x00, 0x66, 0xFF, 0xFF, 0x7E, 0x3C, 0x18, 0x00
        };
        /* Full heart */
        for (y = 0; y < 8u; ++y) {
            for (x = 0; x < 8u; ++x) {
                uint8_t on = (heart_rows[y] & (0x80u >> x)) ? 1u : 0u;
                work_buf[(y << 3) + x] = on
                    ? ((y == 2u && x == 2u) ? RGB332(7, 6, 3) : RGB332(7, 1, 1))
                    : RGB332(1, 1, 2);
            }
        }
        vram_write_block(base + (uint16_t)FG_HEART_FULL * 64u, work_buf, 64u);

        /* Half heart (left half red, right half dim slate) */
        for (y = 0; y < 8u; ++y) {
            for (x = 0; x < 8u; ++x) {
                uint8_t on = (heart_rows[y] & (0x80u >> x)) ? 1u : 0u;
                if (!on) {
                    work_buf[(y << 3) + x] = RGB332(1, 1, 2);
                } else if (x < 4u) {
                    work_buf[(y << 3) + x] = (y == 2u && x == 2u)
                        ? RGB332(7, 6, 3) : RGB332(7, 1, 1);
                } else {
                    work_buf[(y << 3) + x] = RGB332(2, 2, 2);
                }
            }
        }
        vram_write_block(base + (uint16_t)FG_HEART_HALF * 64u, work_buf, 64u);

        /* Empty heart */
        for (y = 0; y < 8u; ++y) {
            for (x = 0; x < 8u; ++x) {
                uint8_t on = (heart_rows[y] & (0x80u >> x)) ? 1u : 0u;
                work_buf[(y << 3) + x] = on ? RGB332(2, 2, 2) : RGB332(1, 1, 2);
            }
        }
        vram_write_block(base + (uint16_t)FG_HEART_EMPTY * 64u, work_buf, 64u);
    }

    /* Tile 6: Mini enemy tank icon for HUD */
    {
        static const uint8_t icon_rows[8] = {
            0x00, 0x18, 0x18, 0x7E, 0xFF, 0xFF, 0x7E, 0x00
        };
        for (y = 0; y < 8u; ++y) {
            for (x = 0; x < 8u; ++x) {
                uint8_t on = (icon_rows[y] & (0x80u >> x)) ? 1u : 0u;
                work_buf[(y << 3) + x] = on ? RGB332(7, 3, 0) : RGB332(1, 1, 2);
            }
        }
        vram_write_block(base + (uint16_t)FG_ENEMY_ICON * 64u, work_buf, 64u);
    }

    /* Tiles 7..10: Wall cast shadows (used with TILE_ATTR_COMP_SATSUB)
     * Light comes from top-right -> shadows fall to the left and below walls.
     * Inner shadow subtracts (2,2,1); soft feathered edge subtracts (1,1,0). */
    for (i = 0u; i < 4u; ++i) {
        for (y = 0u; y < 8u; ++y) {
            for (x = 0u; x < 8u; ++x) {
                uint8_t in_r = (x >= 4u) ? 1u : 0u;
                uint8_t in_t = (y < 4u)  ? 1u : 0u;
                uint8_t hit = 0u;
                uint8_t soft = 0u;

                if (i == 0u) {          /* FG_SHADOW_RIGHT */
                    hit  = in_r;
                    soft = (x == 4u);
                } else if (i == 1u) {   /* FG_SHADOW_TOP */
                    hit  = in_t;
                    soft = (y == 3u);
                } else if (i == 2u) {   /* FG_SHADOW_BOTH */
                    hit  = (uint8_t)(in_r | in_t);
                    soft = ((x == 4u && y >= 4u) || (y == 3u && x < 4u));
                } else {                /* FG_SHADOW_CORNER */
                    hit  = (uint8_t)(in_r & in_t);
                    soft = (x == 4u || y == 3u);
                }

                if (!hit) {
                    c = COL_TRANSP;
                } else if (soft) {
                    c = ((x ^ y) & 1u) ? RGB332(1, 1, 0) : COL_TRANSP;
                } else {
                    c = RGB332(2, 2, 0);
                }
                work_buf[(y << 3) + x] = c;
            }
        }
        vram_write_block(base + (uint16_t)(FG_SHADOW_RIGHT + i) * 64u, work_buf, 64u);
    }

    /* Tiles 16..51: Digits 0..9 and Letters A..Z */
    for (i = 0; i < 36u; ++i) {
        for (y = 0; y < 8u; ++y) {
            uint8_t bg = (y == 0u) ? RGB332(2, 3, 2) :
                         (y == 7u) ? RGB332(0, 1, 1) : RGB332(1, 1, 2);
            for (x = 0; x < 8u; ++x) {
                work_buf[(y << 3) + x] = bg;
            }
        }
        for (y = 0; y < 5u; ++y) {
            uint8_t row = font5x5[i][y];
            uint8_t fg = (y < 2u) ? RGB332(7, 7, 2) :
                         (y < 4u) ? RGB332(7, 5, 1) : RGB332(6, 3, 0);
            for (x = 0; x < 5u; ++x) {
                if (row & (0x10u >> x)) {
                    work_buf[((y + 2u) << 3) + (x + 2u)] = COL_INK;
                    work_buf[((y + 1u) << 3) + (x + 1u)] = fg;
                }
            }
        }
        vram_write_block(base + (uint16_t)(FG_DIGIT_BASE + i) * 64u, work_buf, 64u);
    }
}

/* Precompute 5 rotated 16x16 frames (0, 22.5, 45, 67.5, 90 deg) for all 4 palettes */
static void build_tank_sprites(void) {
    uint8_t pal, k, y, x;
    int16_t c, s, u, v, su, sv;
    uint16_t sx, sy;

    for (pal = 0; pal < 4u; ++pal) {
        uint8_t base_idx = (uint8_t)(pal * 20u);
        for (k = 0; k < 5u; ++k) {
            c = rot_cos[k];
            s = rot_sin[k];
            for (y = 0; y < 16u; ++y) {
                v = (int16_t)(y << 1) - 15;
                for (x = 0; x < 16u; ++x) {
                    u = (int16_t)(x << 1) - 15;
                    su = u * c + v * s + (16 * 256);
                    sv = -u * s + v * c + (16 * 256);

                    if (su < 0 || sv < 0) {
                        work_buf[(y << 4) + x] = COL_TRANSP;
                    } else {
                        sx = (uint16_t)su >> 9;
                        sy = (uint16_t)sv >> 9;
                        if (sx >= 16u || sy >= 16u) {
                            work_buf[(y << 4) + x] = COL_TRANSP;
                        } else {
                            uint8_t tidx = tank_template[sy][sx];
                            work_buf[(y << 4) + x] = tank_palettes[pal][tidx];
                        }
                    }
                }
            }

            vram_write_block(
                VRAM_SPR_ART + ((uint16_t)(base_idx + (k << 2)) << 6),
                work_buf,
                256u
            );
        }
    }
}

static void build_fx_sprites(void) {
    uint8_t f, x, y, c;

    /* 4x 16x16 explosion frames */
    for (f = 0; f < 4u; ++f) {
        uint8_t r_outer = (uint8_t)(4u + f * 2u);
        uint8_t r_inner = (f < 2u) ? 0u : (uint8_t)((f - 1u) * 3u);
        for (y = 0; y < 16u; ++y) {
            int8_t dy = (int8_t)y - 8;
            for (x = 0; x < 16u; ++x) {
                int8_t dx = (int8_t)x - 8;
                uint16_t d2 = (uint16_t)(dx * dx + dy * dy);
                uint16_t ro2 = (uint16_t)r_outer * r_outer;
                uint16_t ri2 = (uint16_t)r_inner * r_inner;
                if (d2 > ro2 || d2 < ri2) {
                    c = COL_TRANSP;
                } else if (f == 0u && d2 <= 6u) {
                    c = RGB332(7, 7, 3);
                } else if (d2 <= (ro2 >> 1)) {
                    c = (f < 2u) ? RGB332(7, 7, 1) : RGB332(7, 4, 0);
                } else if (((x ^ y ^ f) & 1u) == 0u) {
                    c = (f < 3u) ? RGB332(7, 2, 0) : RGB332(4, 1, 0);
                } else {
                    c = (f < 3u) ? RGB332(5, 1, 0) : RGB332(2, 2, 1);
                }
                work_buf[(y << 4) + x] = c;
            }
        }
        vram_write_block(
            VRAM_SPR_ART + ((uint16_t)(SPR_EXPLODE_BASE + (f << 2)) << 6),
            work_buf,
            256u
        );
    }

    /* 16x16 soft discs: 0 = headlight, 1 = pickup halo (both sat add),
     * 2 = tank drop shadow (sat sub) */
    for (f = 0u; f < 3u; ++f) {
        for (y = 0u; y < 16u; ++y) {
            int8_t dy = (int8_t)((int8_t)(y << 1) - 15);
            for (x = 0u; x < 16u; ++x) {
                int8_t dx = (int8_t)((int8_t)(x << 1) - 15);
                uint16_t d2 = (uint16_t)((int16_t)dx * dx + (int16_t)dy * dy);
                uint8_t odd = (uint8_t)((x ^ y) & 1u);
                if (d2 <= 80u) {
                    c = (f == 0u) ? RGB332(1, 2, 1) :
                        (f == 1u) ? RGB332(1, 3, 0) : RGB332(2, 2, 0);
                } else if (d2 <= 150u) {
                    c = (f == 0u) ? RGB332(1, 1, 0) :
                        (f == 1u) ? RGB332(0, 2, 0) : RGB332(2, 2, 0);
                } else if (d2 <= 225u && odd) {
                    c = (f == 0u) ? RGB332(1, 1, 0) :
                        (f == 1u) ? RGB332(0, 1, 0) : RGB332(1, 1, 0);
                } else {
                    c = COL_TRANSP;
                }
                work_buf[(y << 4) + x] = c;
            }
        }
        vram_write_block(
            VRAM_SPR_ART + ((uint16_t)((f == 0u) ? SPR_GLOW_PLAYER :
                (f == 1u) ? SPR_GLOW_PICKUP : SPR_TANK_SHADOW) << 6),
            work_buf,
            256u
        );
    }

    /* 3x 16x16 additive glowing bullets (Player=gold/orange, Enemy=cyan, Heavy=magenta) */
    {
        static const uint8_t b_pal[3][5] = {
            { RGB332(7,7,3), RGB332(7,6,1), RGB332(5,3,0), RGB332(3,1,0), RGB332(1,0,0) },
            { RGB332(7,7,3), RGB332(3,7,3), RGB332(1,4,2), RGB332(0,2,1), RGB332(0,1,1) },
            { RGB332(7,7,3), RGB332(7,2,3), RGB332(4,1,2), RGB332(2,0,1), RGB332(1,0,1) }
        };
        for (f = 0u; f < 3u; ++f) {
            for (y = 0u; y < 16u; ++y) {
                int8_t dy = (int8_t)((int8_t)(y << 1) - 15);
                for (x = 0u; x < 16u; ++x) {
                    int8_t dx = (int8_t)((int8_t)(x << 1) - 15);
                    uint16_t d2 = (uint16_t)((int16_t)dx * dx + (int16_t)dy * dy);
                    if (d2 <= 8u)        c = b_pal[f][0];
                    else if (d2 <= 22u)  c = b_pal[f][1];
                    else if (d2 <= 52u)  c = b_pal[f][2];
                    else if (d2 <= 104u) c = b_pal[f][3];
                    else if (d2 <= 168u) c = b_pal[f][4];
                    else                 c = COL_TRANSP;
                    work_buf[(y << 4) + x] = c;
                }
            }
            vram_write_block(
                VRAM_SPR_ART + ((uint16_t)(SPR_BULLET_PLAYER + (f << 2)) << 6),
                work_buf,
                256u
            );
        }
    }

    /* 8x8 spark */
    for (y = 0; y < 8u; ++y) {
        for (x = 0; x < 8u; ++x) {
            if (x == 3u || y == 3u || x == y || (x + y == 6u)) {
                c = (x == 3u && y == 3u) ? RGB332(7, 7, 3) : RGB332(7, 5, 0);
            } else {
                c = COL_TRANSP;
            }
            work_buf[(y << 3) + x] = c;
        }
    }
    vram_write_block(VRAM_SPR_ART + ((uint16_t)SPR_SPARK << 6), work_buf, 64u);

    /* 8x8 HP pickup */
    for (y = 0; y < 8u; ++y) {
        for (x = 0; x < 8u; ++x) {
            if ((x >= 3u && x <= 4u && y >= 1u && y <= 6u) ||
                (y >= 3u && y <= 4u && x >= 1u && x <= 6u)) {
                c = RGB332(2, 7, 1);
            } else if (x == 0u || x == 7u || y == 0u || y == 7u) {
                c = COL_TRANSP;
            } else {
                c = RGB332(7, 7, 3);
            }
            work_buf[(y << 3) + x] = c;
        }
    }
    vram_write_block(VRAM_SPR_ART + ((uint16_t)SPR_PICKUP_HP << 6), work_buf, 64u);
}

/* ============================================================================
 * HUD Rendering (FG Layer Rows 0..1)
 * ============================================================================ */
static void hud_puts(uint8_t tx, uint8_t ty, const char *s) {
    while (*s) {
        char ch = *s++;
        uint8_t tile = FG_HUD_BG;
        if (ch >= '0' && ch <= '9') {
            tile = (uint8_t)(FG_DIGIT_BASE + (ch - '0'));
        } else if (ch >= 'A' && ch <= 'Z') {
            tile = (uint8_t)(FG_ALPHA_BASE + (ch - 'A'));
        }
        set_fg_tile(tx++, ty, tile);
    }
}

static void hud_put_u16(uint8_t tx, uint8_t ty, uint16_t val, uint8_t digits) {
    uint8_t i;
    for (i = digits; i > 0u; --i) {
        set_fg_tile((uint8_t)(tx + i - 1u), ty, (uint8_t)(FG_DIGIT_BASE + (val % 10u)));
        val /= 10u;
    }
}

static void draw_hud(void) {
    uint8_t i, enemies_left = 0u;

    for (i = 1u; i < MAX_TANKS; ++i) {
        if (tanks[i].active) {
            ++enemies_left;
        }
    }

    hud_puts(1u, 0u, "SCORE");
    hud_put_u16(7u, 0u, score, 5u);

    hud_puts(14u, 0u, "WAVE");
    hud_put_u16(19u, 0u, wave, 2u);

    hud_puts(23u, 0u, "HP");
    for (i = 0u; i < 4u; ++i) {
        uint8_t slot_hp = (tanks[0].hp > (uint8_t)(i << 1))
            ? (uint8_t)(tanks[0].hp - (uint8_t)(i << 1)) : 0u;
        uint8_t tile = (slot_hp >= 2u) ? FG_HEART_FULL :
                       (slot_hp == 1u) ? FG_HEART_HALF : FG_HEART_EMPTY;
        set_fg_tile((uint8_t)(26u + i), 0u, tile);
    }

    for (i = 0u; i < MAP_W; ++i) {
        set_fg_tile(i, 1u, FG_HUD_BG);
    }

    if (game_over) {
        hud_puts(4u, 1u, "GAME OVER  PRESS START");
    } else if (wave_banner_timer > 0u) {
        hud_puts(9u, 1u, "GET READY WAVE");
        hud_put_u16(24u, 1u, wave, 2u);
    } else {
        hud_puts(1u, 1u, "FOES");
        for (i = 0u; i < 4u; ++i) {
            set_fg_tile((uint8_t)(6u + i), 1u,
                        (i < enemies_left) ? FG_ENEMY_ICON : FG_HUD_BG);
        }
        hud_puts(14u, 1u, "SEL START QUIT");
    }
}

/* ============================================================================
 * Arena Generation & Dynamic Wall Shadows
 * ============================================================================ */
static uint8_t cell_casts_shadow(uint8_t tx, uint8_t ty) {
    uint8_t c;
    if (tx >= MAP_W || ty < HUD_ROWS || ty >= MAP_H) return 0u;
    c = arena[ty][tx];
    return (c == CELL_STONE || c == CELL_BRICK2 || c == CELL_BRICK1 || c == CELL_BORDER);
}

static void update_shadow_cell(uint8_t tx, uint8_t ty) {
    uint8_t c, r_wall, t_wall, tr_wall;
    if (tx >= MAP_W || ty < HUD_ROWS || ty >= MAP_H) return;
    c = arena[ty][tx];
    /* Don't overwrite walls or bushes */
    if (c == CELL_STONE || c == CELL_BRICK2 || c == CELL_BRICK1 ||
        c == CELL_BORDER || c == CELL_BUSH) {
        return;
    }

    r_wall  = cell_casts_shadow((uint8_t)(tx + 1u), ty);
    t_wall  = cell_casts_shadow(tx, (uint8_t)(ty - 1u));
    tr_wall = cell_casts_shadow((uint8_t)(tx + 1u), (uint8_t)(ty - 1u));

    if (r_wall && t_wall) {
        set_fg_tile(tx, ty, FG_SHADOW_BOTH);
        set_fg_attr(tx, ty, TILE_ATTR_COMP_SATSUB);
    } else if (r_wall) {
        set_fg_tile(tx, ty, FG_SHADOW_RIGHT);
        set_fg_attr(tx, ty, TILE_ATTR_COMP_SATSUB);
    } else if (t_wall) {
        set_fg_tile(tx, ty, FG_SHADOW_TOP);
        set_fg_attr(tx, ty, TILE_ATTR_COMP_SATSUB);
    } else if (tr_wall) {
        set_fg_tile(tx, ty, FG_SHADOW_CORNER);
        set_fg_attr(tx, ty, TILE_ATTR_COMP_SATSUB);
    } else if (c >= CELL_SCORCH) {
        set_fg_tile(tx, ty, (uint8_t)(FG_SCORCH
            | ((c & 1u) ? TILE_FLIP_X : 0u) | ((c & 2u) ? TILE_FLIP_Y : 0u)));
        set_fg_attr(tx, ty, TILE_ATTR_COMP_SATSUB);
    } else {
        set_fg_tile(tx, ty, FG_EMPTY);
        set_fg_attr(tx, ty, TILE_ATTR_COMP_COPY);
    }
}

/* burn a 16x16 mark into whatever open ground is under a wreck */
static void scorch(uint8_t px, uint8_t py) {
    uint8_t q, tx, ty;
    for (q = 0u; q < 4u; ++q) {
        tx = (uint8_t)(((px + 4u) >> 3) + (q & 1u));
        ty = (uint8_t)(((py + 4u) >> 3) + (q >> 1));
        if (tx < MAP_W && ty < MAP_H &&
            (arena[ty][tx] == CELL_OPEN || arena[ty][tx] >= CELL_SCORCH)) {
            arena[ty][tx] = (uint8_t)(CELL_SCORCH + q);
            update_shadow_cell(tx, ty);
        }
    }
}

static void refresh_shadows_around(uint8_t tx, uint8_t ty) {
    update_shadow_cell(tx, ty);
    if (tx > 0u) update_shadow_cell((uint8_t)(tx - 1u), ty);
    if (ty + 1u < MAP_H) update_shadow_cell(tx, (uint8_t)(ty + 1u));
    if (tx > 0u && ty + 1u < MAP_H) update_shadow_cell((uint8_t)(tx - 1u), (uint8_t)(ty + 1u));
}

static void place_cell(uint8_t tx, uint8_t ty, uint8_t cell) {
    uint8_t bg_tile;
    uint8_t fg_tile = FG_EMPTY;
    uint8_t fg_attr = TILE_ATTR_COMP_COPY;

    arena[ty][tx] = cell;
    switch (cell) {
        case CELL_BORDER: bg_tile = BG_BORDER; break;
        case CELL_STONE:  bg_tile = BG_STONE;  break;
        case CELL_BRICK2: bg_tile = BG_BRICK;  break;
        case CELL_BRICK1: bg_tile = BG_BRICK_CRACK; break;
        case CELL_WATER:  bg_tile = BG_WATER;  break;
        case CELL_BUSH:
            bg_tile = (uint8_t)(BG_SAND0 + ((tx * 3u + ty * 5u) & 3u));
            fg_tile = FG_BUSH;
            fg_attr = TILE_ATTR_COMP_BLEND; /* translucent foliage over tanks */
            break;
        default:
            bg_tile = (uint8_t)(BG_SAND0 + ((tx * 3u + ty * 5u) & 3u));
            break;
    }
    set_bg_tile(tx, ty, bg_tile);
    set_fg_tile(tx, ty, fg_tile);
    set_fg_attr(tx, ty, fg_attr);
}

static void build_arena(uint8_t layout) {
    uint8_t x, y;

    for (y = 0u; y < MAP_H; ++y) {
        for (x = 0u; x < MAP_W; ++x) {
            if (y < HUD_ROWS) {
                arena[y][x] = CELL_BORDER;
                set_bg_tile(x, y, BG_BORDER);
                set_fg_tile(x, y, FG_HUD_BG);
                set_fg_attr(x, y, TILE_ATTR_COMP_COPY);
            } else if (y == HUD_ROWS || y == (MAP_H - 1u) || x == 0u || x == (MAP_W - 1u)) {
                place_cell(x, y, CELL_BORDER);
            } else {
                place_cell(x, y, CELL_OPEN);
            }
        }
    }

    if (layout == 0u) {
        for (x = 13u; x <= 18u; ++x) {
            place_cell(x, 14u, CELL_WATER);
            place_cell(x, 15u, CELL_WATER);
        }
        for (x = 5u; x <= 9u; ++x) {
            place_cell(x, 7u, CELL_STONE);
            place_cell(x, 22u, CELL_STONE);
            place_cell((uint8_t)(31u - x), 7u, CELL_STONE);
            place_cell((uint8_t)(31u - x), 22u, CELL_STONE);
        }
        for (y = 8u; y <= 11u; ++y) {
            place_cell(5u, y, CELL_BRICK2);
            place_cell(26u, y, CELL_BRICK2);
            place_cell(5u, (uint8_t)(29u - y), CELL_BRICK2);
            place_cell(26u, (uint8_t)(29u - y), CELL_BRICK2);
        }
        for (y = 12u; y <= 17u; ++y) {
            place_cell(10u, y, CELL_BRICK2);
            place_cell(21u, y, CELL_BRICK2);
        }
        for (x = 14u; x <= 17u; ++x) {
            place_cell(x, 9u, CELL_BUSH);
            place_cell(x, 10u, CELL_BUSH);
            place_cell(x, 19u, CELL_BUSH);
            place_cell(x, 20u, CELL_BUSH);
        }
    } else if (layout == 1u) {
        for (x = 2u; x <= 29u; ++x) {
            if ((x < 7u || x > 9u) && (x < 22u || x > 24u)) {
                place_cell(x, 14u, CELL_WATER);
                place_cell(x, 15u, CELL_WATER);
            }
        }
        for (x = 12u; x <= 19u; ++x) {
            place_cell(x, 7u, CELL_BRICK2);
            place_cell(x, 22u, CELL_BRICK2);
        }
        for (y = 8u; y <= 11u; ++y) {
            place_cell(12u, y, CELL_STONE);
            place_cell(19u, y, CELL_STONE);
            place_cell(12u, (uint8_t)(29u - y), CELL_STONE);
            place_cell(19u, (uint8_t)(29u - y), CELL_STONE);
        }
        for (x = 6u; x <= 10u; ++x) {
            place_cell(x, 11u, CELL_BUSH);
            place_cell(x, 18u, CELL_BUSH);
            place_cell((uint8_t)(31u - x), 11u, CELL_BUSH);
            place_cell((uint8_t)(31u - x), 18u, CELL_BUSH);
        }
    } else {
        for (x = 11u; x <= 20u; ++x) {
            if (x != 15u && x != 16u) {
                place_cell(x, 10u, CELL_STONE);
                place_cell(x, 19u, CELL_STONE);
            }
        }
        for (y = 11u; y <= 18u; ++y) {
            if (y != 14u && y != 15u) {
                place_cell(11u, y, CELL_BRICK2);
                place_cell(20u, y, CELL_BRICK2);
            }
        }
        for (y = 6u; y <= 8u; ++y) {
            place_cell(5u, y, CELL_STONE);
            place_cell(26u, y, CELL_STONE);
            place_cell(5u, (uint8_t)(29u - y), CELL_STONE);
            place_cell(26u, (uint8_t)(29u - y), CELL_STONE);
        }
        for (x = 14u; x <= 17u; ++x) {
            place_cell(x, 14u, CELL_BUSH);
            place_cell(x, 15u, CELL_BUSH);
        }
        place_cell(7u, 14u, CELL_WATER);
        place_cell(7u, 15u, CELL_WATER);
        place_cell(24u, 14u, CELL_WATER);
        place_cell(24u, 15u, CELL_WATER);
    }

    /* Populate cast shadows to the left and below every wall */
    for (y = HUD_ROWS; y < MAP_H; ++y) {
        for (x = 0u; x < MAP_W; ++x) {
            update_shadow_cell(x, y);
        }
    }
}

/* ============================================================================
 * Collision, Explosions, & Spawning
 * ============================================================================ */
static uint8_t cell_blocks_tank(uint8_t tx, uint8_t ty) {
    uint8_t c;
    if (tx >= MAP_W || ty >= MAP_H) return 1u;
    c = arena[ty][tx];
    return (c == CELL_BORDER || c == CELL_STONE ||
            c == CELL_BRICK2 || c == CELL_BRICK1 || c == CELL_WATER);
}

static uint8_t tank_hits_map(uint8_t px, uint8_t py) {
    uint8_t x0 = (uint8_t)((px + 1u) >> 3);
    uint8_t x1 = (uint8_t)((px + 14u) >> 3);
    uint8_t y0 = (uint8_t)((py + 1u) >> 3);
    uint8_t y1 = (uint8_t)((py + 14u) >> 3);

    return cell_blocks_tank(x0, y0) || cell_blocks_tank(x1, y0) ||
           cell_blocks_tank(x0, y1) || cell_blocks_tank(x1, y1);
}

static uint8_t tank_hits_other(uint8_t self_idx, uint8_t px, uint8_t py) {
    uint8_t i;
    for (i = 0u; i < MAX_TANKS; ++i) {
        if (i == self_idx || !tanks[i].active) continue;
        {
            int16_t dx = (int16_t)px - (int16_t)(tanks[i].x >> 8);
            int16_t dy = (int16_t)py - (int16_t)(tanks[i].y >> 8);
            if (dx > -12 && dx < 12 && dy > -12 && dy < 12) {
                return 1u;
            }
        }
    }
    return 0u;
}

static uint16_t clamp_coord(uint16_t cur, int16_t delta) {
    int32_t v = (int32_t)cur + (int32_t)delta;
    if (v < 0x0800L) return 0x0800u; /* 8 px in 8.8 fixed point */
    if (v > 0xE800L) return 0xE800u; /* 232 px in 8.8 fixed point */
    return (uint16_t)v;
}

static void spawn_explosion(uint8_t x, uint8_t y, uint8_t is_big) {
    uint8_t i;
    for (i = 0u; i < MAX_EXPLOSIONS; ++i) {
        if (!explosions[i].active) {
            explosions[i].active = 1u;
            explosions[i].x = x;
            explosions[i].y = y;
            explosions[i].timer = is_big ? 16u : 6u;
            explosions[i].is_big = is_big;
            return;
        }
    }
}

static void fire_bullet(uint8_t owner) {
    uint8_t i;
    Tank *t = &tanks[owner];
    int16_t speed_mul = 2;
    uint16_t cx, cy;

    if (t->fire_cd > 0u) return;

    for (i = 0u; i < MAX_BULLETS; ++i) {
        if (!bullets[i].active) {
            cx = t->x + (8u << 8) + (int16_t)(dir_cos[t->dir] * 8);
            cy = t->y + (8u << 8) + (int16_t)(dir_sin[t->dir] * 8);

            bullets[i].active = 1u;
            bullets[i].owner = owner;
            bullets[i].x = cx;
            bullets[i].y = cy;
            bullets[i].vx = (int16_t)(dir_cos[t->dir] * speed_mul);
            bullets[i].vy = (int16_t)(dir_sin[t->dir] * speed_mul);
            bullets[i].bounces = (owner == 0u || t->type == TANK_STRIKER) ? 1u : 0u;
            bullets[i].life = (owner == 0u) ? 46u :
                              (t->type == TANK_SCOUT) ? 38u : 42u;
            bullets[i].spr_idx = (owner == 0u) ? SPR_BULLET_PLAYER :
                                 (t->type == TANK_HEAVY) ? SPR_BULLET_HEAVY :
                                 SPR_BULLET_ENEMY;

            t->fire_cd = (owner == 0u) ? 24u :
                         (t->type == TANK_SCOUT) ? 85u :
                         (t->type == TANK_STRIKER) ? 105u : 130u;

            spawn_explosion((uint8_t)((cx >> 8) - 4u), (uint8_t)((cy >> 8) - 4u), 0u);
            return;
        }
    }
}

static void start_wave(uint8_t w) {
    uint8_t i, count;
    static const uint8_t spawn_x[4] = { 24u, 216u, 216u, 24u };
    static const uint8_t spawn_y[4] = { 32u,  32u, 184u, 108u };
    static const uint8_t spawn_d[4] = {  4u,  12u,  20u,   0u };

    wave = w;
    wave_banner_timer = 90u;
    pickup.active = 0u;
    fx_flash = 0u;

    for (i = 0u; i < MAX_BULLETS; ++i) bullets[i].active = 0u;
    for (i = 0u; i < MAX_EXPLOSIONS; ++i) explosions[i].active = 0u;

    build_arena((uint8_t)((w - 1u) % NUM_ARENAS));

    tanks[0].active = 1u;
    tanks[0].type = TANK_PLAYER;
    tanks[0].max_hp = PLAYER_MAX_HP;
    if (w == 1u) {
        tanks[0].hp = PLAYER_MAX_HP;
    } else if (tanks[0].hp < tanks[0].max_hp) {
        tanks[0].hp = (uint8_t)(tanks[0].hp + 2u);
        if (tanks[0].hp > tanks[0].max_hp) tanks[0].hp = tanks[0].max_hp;
    }
    tanks[0].x = (uint16_t)24u << 8;
    tanks[0].y = (uint16_t)184u << 8;
    tanks[0].dir = 28u; /* Facing NE */
    tanks[0].turn_cd = 0u;
    tanks[0].fire_cd = 24u;
    tanks[0].invuln = 60u;

    count = (w == 1u) ? 2u : (w == 2u) ? 3u : 4u;
    for (i = 1u; i < MAX_TANKS; ++i) {
        if ((i - 1u) < count) {
            uint8_t etype;
            uint8_t sx = spawn_x[i - 1u];
            uint8_t sy = spawn_y[i - 1u];

            while (tank_hits_map(sx, sy) && sy < 192u) {
                sy = (uint8_t)(sy + 8u);
            }

            if (w >= 3u && i == count) {
                etype = TANK_HEAVY;
            } else if ((i + w) & 1u) {
                etype = TANK_STRIKER;
            } else {
                etype = TANK_SCOUT;
            }
            tanks[i].active = 1u;
            tanks[i].type = etype;
            tanks[i].max_hp = (etype == TANK_HEAVY) ? 3u : (etype == TANK_STRIKER) ? 2u : 1u;
            tanks[i].hp = tanks[i].max_hp;
            tanks[i].x = (uint16_t)sx << 8;
            tanks[i].y = (uint16_t)sy << 8;
            tanks[i].dir = spawn_d[i - 1u];
            tanks[i].turn_cd = 0u;
            tanks[i].fire_cd = (uint8_t)(70u + i * 25u);
            tanks[i].invuln = 30u;
            tanks[i].ai_timer = (uint8_t)(25u + i * 10u);
            tanks[i].ai_goal_dir = spawn_d[i - 1u];
            tanks[i].ai_mode = 0u;
        } else {
            tanks[i].active = 0u;
        }
    }

    draw_hud();
}

/* ============================================================================
 * Tank Movement & AI Logic
 * ============================================================================ */
static uint8_t try_move_tank(uint8_t idx, int16_t dx, int16_t dy) {
    Tank *t = &tanks[idx];
    uint8_t cur_x = (uint8_t)(t->x >> 8);
    uint8_t cur_y = (uint8_t)(t->y >> 8);
    uint8_t moved = 0u;

    if (dx != 0) {
        uint16_t nx = clamp_coord(t->x, dx);
        uint8_t tx = (uint8_t)(nx >> 8);
        if (!tank_hits_map(tx, cur_y) && !tank_hits_other(idx, tx, cur_y)) {
            t->x = nx;
            cur_x = tx;
            moved = 1u;
        }
    }
    if (dy != 0) {
        uint16_t ny = clamp_coord(t->y, dy);
        uint8_t ty = (uint8_t)(ny >> 8);
        if (!tank_hits_map(cur_x, ty) && !tank_hits_other(idx, cur_x, ty)) {
            t->y = ny;
            moved = 1u;
        }
    }
    return moved;
}

static void update_player(void) {
    Tank *p = &tanks[0];
    uint8_t fast_turn = (pad1_state & NES_BTN_B) ? 1u : 0u;
    uint8_t turn_delay = fast_turn ? 1u : 2u;

    if (!p->active) return;
    if (p->turn_cd > 0u) p->turn_cd--;
    if (p->fire_cd > 0u) p->fire_cd--;
    if (p->invuln > 0u)  p->invuln--;

    if (p->turn_cd == 0u) {
        if (pad1_state & NES_BTN_LEFT) {
            p->dir = (uint8_t)((p->dir - 1u) & DIR_MASK);
            p->turn_cd = turn_delay;
        } else if (pad1_state & NES_BTN_RIGHT) {
            p->dir = (uint8_t)((p->dir + 1u) & DIR_MASK);
            p->turn_cd = turn_delay;
        }
    }

    if (pad1_state & NES_BTN_UP) {
        int16_t spd = fast_turn ? 320 : 256;
        try_move_tank(0u,
            (int16_t)((clean_cos(p->dir) * (spd >> 4)) >> 4),
            (int16_t)((clean_sin(p->dir) * (spd >> 4)) >> 4));
    } else if (pad1_state & NES_BTN_DOWN) {
        try_move_tank(0u, -(clean_cos(p->dir) >> 1), -(clean_sin(p->dir) >> 1));
    }

    if (pad1_state & NES_BTN_A) {
        fire_bullet(0u);
    }

    if (pickup.active) {
        int16_t dx = (int16_t)(p->x >> 8) + 4 - (int16_t)pickup.x;
        int16_t dy = (int16_t)(p->y >> 8) + 4 - (int16_t)pickup.y;
        if (dx > -10 && dx < 10 && dy > -10 && dy < 10) {
            pickup.active = 0u;
            if (p->hp < p->max_hp) {
                p->hp = (uint8_t)(p->hp + 2u);
                if (p->hp > p->max_hp) p->hp = p->max_hp;
            } else {
                score += 100u;
            }
            draw_hud();
        }
    }
}

static uint8_t check_los(uint8_t sx, uint8_t sy, uint8_t tx, uint8_t ty) {
    uint8_t step;
    int16_t x = (int16_t)sx << 4;
    int16_t y = (int16_t)sy << 4;
    int16_t dx = ((int16_t)tx - (int16_t)sx) << 1;
    int16_t dy = ((int16_t)ty - (int16_t)sy) << 1;
    uint8_t saw_brick = 0u;

    for (step = 0u; step < 8u; ++step) {
        uint8_t cx, cy, cell;
        x += dx;
        y += dy;
        cx = (uint8_t)((uint16_t)x >> 7);
        cy = (uint8_t)((uint16_t)y >> 7);
        if (cx >= MAP_W || cy >= MAP_H) return 2u;
        cell = arena[cy][cx];
        if (cell == CELL_STONE || cell == CELL_BORDER) return 2u;
        if (cell == CELL_BRICK2 || cell == CELL_BRICK1) saw_brick = 1u;
    }
    return saw_brick;
}

static void update_ai(void) {
    uint8_t i;
    uint8_t px = (uint8_t)((tanks[0].x >> 8) + 8u);
    uint8_t py = (uint8_t)((tanks[0].y >> 8) + 8u);

    for (i = 1u; i < MAX_TANKS; ++i) {
        Tank *t = &tanks[i];
        int16_t dx, dy;
        uint8_t aim_dir, los;
        int8_t diff;
        uint8_t turn_delay;

        if (!t->active) continue;
        if (t->turn_cd > 0u) t->turn_cd--;
        if (t->fire_cd > 0u) t->fire_cd--;
        if (t->invuln > 0u)  t->invuln--;

        dx = (int16_t)px - (int16_t)((t->x >> 8) + 8u);
        dy = (int16_t)py - (int16_t)((t->y >> 8) + 8u);
        aim_dir = atan2_32(dx, dy);
        los = check_los((uint8_t)((t->x >> 8) + 8u), (uint8_t)((t->y >> 8) + 8u), px, py);

        if (t->ai_timer > 0u) {
            t->ai_timer--;
        } else {
            t->ai_mode = 0u;
            if (los < 2u && tanks[0].active) {
                t->ai_goal_dir = aim_dir;
                t->ai_timer = (uint8_t)(24u + (rng8() & 31u));
            } else {
                t->ai_goal_dir = (uint8_t)((aim_dir + ((rng8() & 7u) - 3u)) & DIR_MASK);
                t->ai_timer = (uint8_t)(35u + (rng8() & 31u));
            }
        }

        turn_delay = (t->type == TANK_SCOUT) ? 2u : (t->type == TANK_STRIKER) ? 3u : 4u;
        if (t->turn_cd == 0u && t->dir != t->ai_goal_dir) {
            diff = (int8_t)((t->ai_goal_dir - t->dir) & DIR_MASK);
            if (diff > 16) {
                t->dir = (uint8_t)((t->dir - 1u) & DIR_MASK);
            } else {
                t->dir = (uint8_t)((t->dir + 1u) & DIR_MASK);
            }
            t->turn_cd = turn_delay;
        }

        {
            uint8_t close = (dx > -44 && dx < 44 && dy > -44 && dy < 44);
            if (!(close && los == 0u && t->type != TANK_SCOUT)) {
                int16_t cx = clean_cos(t->dir);
                int16_t sy = clean_sin(t->dir);
                int16_t mvx = (t->type == TANK_SCOUT)   ? (cx - (cx >> 3)) :
                              (t->type == TANK_STRIKER) ? ((cx * 3) >> 2) :
                                                          (cx >> 1);
                int16_t mvy = (t->type == TANK_SCOUT)   ? (sy - (sy >> 3)) :
                              (t->type == TANK_STRIKER) ? ((sy * 3) >> 2) :
                                                          (sy >> 1);
                if (!try_move_tank(i, mvx, mvy)) {
                    (void)try_move_tank(i, -(cx >> 2), -(sy >> 2));
                    t->ai_goal_dir = (uint8_t)((t->dir + 8u + (rng8() & 7u)) & DIR_MASK);
                    t->ai_timer = 28u;
                }
            }
        }

        if (tanks[0].active && los < 2u) {
            diff = (int8_t)((aim_dir - t->dir) & DIR_MASK);
            if (diff > 16) diff -= 32;
            if (diff >= -2 && diff <= 2) {
                fire_bullet(i);
            }
        }
    }
}

/* ============================================================================
 * Projectiles, Damage, & Explosions
 * ============================================================================ */
static void hit_brick(uint8_t tx, uint8_t ty) {
    if (arena[ty][tx] == CELL_BRICK2) {
        arena[ty][tx] = CELL_BRICK1;
        set_bg_tile(tx, ty, BG_BRICK_CRACK);
    } else if (arena[ty][tx] == CELL_BRICK1) {
        arena[ty][tx] = CELL_OPEN;
        set_bg_tile(tx, ty, BG_RUBBLE);
        refresh_shadows_around(tx, ty);
    }
}

static void update_bullets(void) {
    uint8_t i, j;

    for (i = 0u; i < MAX_BULLETS; ++i) {
        Bullet *b = &bullets[i];
        uint16_t nx, ny;
        uint8_t px, py, tx, ty, cell;

        if (!b->active) continue;
        if (b->life == 0u) {
            b->active = 0u;
            continue;
        }
        b->life--;

        nx = (uint16_t)((int16_t)b->x + b->vx);
        ny = (uint16_t)((int16_t)b->y + b->vy);
        px = (uint8_t)(nx >> 8);
        py = (uint8_t)(ny >> 8);
        tx = (uint8_t)(px >> 3);
        ty = (uint8_t)(py >> 3);

        if (tx >= MAP_W || ty >= MAP_H) {
            b->active = 0u;
            continue;
        }

        cell = arena[ty][tx];
        if (cell == CELL_BRICK2 || cell == CELL_BRICK1) {
            hit_brick(tx, ty);
            spawn_explosion((uint8_t)(px - 4u), (uint8_t)(py - 4u), 0u);
            b->active = 0u;
            continue;
        } else if (cell == CELL_STONE || cell == CELL_BORDER) {
            if (b->bounces > 0u) {
                uint8_t old_tx = (uint8_t)((b->x >> 8) >> 3);
                uint8_t old_ty = (uint8_t)((b->y >> 8) >> 3);
                if (old_tx != tx) b->vx = -b->vx;
                if (old_ty != ty) b->vy = -b->vy;
                b->bounces--;
                spawn_explosion((uint8_t)(px - 4u), (uint8_t)(py - 4u), 0u);
                continue;
            } else {
                spawn_explosion((uint8_t)(px - 4u), (uint8_t)(py - 4u), 0u);
                b->active = 0u;
                continue;
            }
        }

        b->x = nx;
        b->y = ny;

        for (j = 0u; j < MAX_TANKS; ++j) {
            Tank *t = &tanks[j];
            int16_t dx, dy;
            if (!t->active || j == b->owner) continue;
            if (b->owner != 0u && j != 0u) continue;

            dx = (int16_t)px - (int16_t)((t->x >> 8) + 8u);
            dy = (int16_t)py - (int16_t)((t->y >> 8) + 8u);
            if (dx > -7 && dx < 7 && dy > -7 && dy < 7) {
                b->active = 0u;
                if (t->invuln == 0u) {
                    uint8_t dmg = (j == 0u && bullets[i].spr_idx == SPR_BULLET_HEAVY) ? 2u : 1u;
                    t->hp = (t->hp > dmg) ? (uint8_t)(t->hp - dmg) : 0u;
                    t->invuln = (j == 0u) ? 40u : 8u;
                    if (t->hp == 0u) {
                        t->active = 0u;
                        spawn_explosion((uint8_t)(t->x >> 8), (uint8_t)(t->y >> 8), 1u);
                        scorch((uint8_t)(t->x >> 8), (uint8_t)(t->y >> 8));
                        if (j == 0u) {
                            game_over = 1u;
                            trigger_flash(10u, FLASH_RED);
                        } else {
                            trigger_flash(6u, FLASH_WARM);
                            score += (t->type == TANK_HEAVY) ? 300u :
                                     (t->type == TANK_STRIKER) ? 200u : 100u;
                            if (!pickup.active && (rng8() < 90u)) {
                                pickup.active = 1u;
                                pickup.x = (uint8_t)((t->x >> 8) + 4u);
                                pickup.y = (uint8_t)((t->y >> 8) + 4u);
                                pickup.timer = 240u;
                            }
                        }
                    } else {
                        if (j == 0u) {
                            trigger_flash(8u, FLASH_RED);
                        }
                        spawn_explosion((uint8_t)(px - 4u), (uint8_t)(py - 4u), 0u);
                    }
                    draw_hud();
                }
                break;
            }
        }
    }
}

static void update_fx(void) {
    uint8_t i;
    if (fx_flash > 0u) fx_flash--;
    for (i = 0u; i < MAX_EXPLOSIONS; ++i) {
        if (explosions[i].active) {
            if (explosions[i].timer > 0u) {
                explosions[i].timer--;
            } else {
                explosions[i].active = 0u;
            }
        }
    }
    if (pickup.active) {
        if (pickup.timer > 0u) {
            pickup.timer--;
        } else {
            pickup.active = 0u;
        }
    }
}

/* ============================================================================
 * Sprite OAM Composition & VBlank Upload
 * ============================================================================ */
static void put_sprite(uint8_t slot, uint8_t art, int16_t x, int16_t y, uint8_t attr) {
    uint8_t *o = &oam_buf[slot << 2];
    if (x < 0) attr |= OAM3_X8;
    if (y < 0) attr |= OAM3_Y8;
    o[0] = OAM0_PACK(1u, art);
    o[1] = (uint8_t)x;
    o[2] = (uint8_t)y;
    o[3] = attr;
}

static void build_oam(void) {
    uint8_t slot = 0u;
    uint8_t i;

    for (i = 0u; i < 64u; ++i) {
        oam_buf[i << 2] = 0u;
    }

    /* 1. Drop shadows, down and left like the wall shadows */
    for (i = 0u; i < MAX_TANKS; ++i) {
        if (!tanks[i].active) continue;
        put_sprite(slot++, SPR_TANK_SHADOW,
                   (int16_t)(tanks[i].x >> 8) - 2, (int16_t)(tanks[i].y >> 8) + 2,
                   OAM3_SIZE_16X16 | OAM3_COMP_SATSUB);
    }

    /* Player headlight: lights the ground ahead, doubles as an aiming aid */
    if (tanks[0].active) {
        put_sprite(slot++, SPR_GLOW_PLAYER,
                   (int16_t)(tanks[0].x >> 8) + (dir_cos[tanks[0].dir] >> 4),
                   (int16_t)(tanks[0].y >> 8) + (dir_sin[tanks[0].dir] >> 4),
                   OAM3_SIZE_16X16 | OAM3_COMP_SATADD);
    }

    /* 2. Tanks on Sprite Layer 1 (under FG shadows & camo bushes) */
    for (i = 0u; i < MAX_TANKS; ++i) {
        Tank *t = &tanks[i];
        uint8_t base_idx, spr_idx, fx, fy, comp;
        if (!t->active) continue;

        base_idx = (uint8_t)(t->type * 20u);
        spr_idx = (uint8_t)(base_idx + (dir_frame[t->dir] << 2));
        fx = dir_fx[t->dir];
        fy = dir_fy[t->dir];
        comp = (t->invuln > 0u && ((t->invuln & 4u) != 0u)) ? OAM3_COMP_BLEND : OAM3_COMP_COPY;

        oam_buf[(slot << 2) + 0u] = OAM0_PACK(1u, spr_idx);
        oam_buf[(slot << 2) + 1u] = (uint8_t)(t->x >> 8);
        oam_buf[(slot << 2) + 2u] = (uint8_t)(t->y >> 8);
        oam_buf[(slot << 2) + 3u] = OAM3_PACK(1u, fx, fy, 0u, 0u, 0u, comp);
        slot++;
    }

    /* 3. Repair pickup on Layer 1 */
    if (pickup.active && ((pickup.timer > 60u) || ((frame_count & 4u) != 0u))) {
        if (frame_count & 16u) {   /* pulsing halo */
            put_sprite(slot++, SPR_GLOW_PICKUP,
                       (int16_t)pickup.x - 4, (int16_t)pickup.y - 4,
                       OAM3_SIZE_16X16 | OAM3_COMP_SATADD);
        }
        oam_buf[(slot << 2) + 0u] = OAM0_PACK(1u, SPR_PICKUP_HP);
        oam_buf[(slot << 2) + 1u] = pickup.x;
        oam_buf[(slot << 2) + 2u] = pickup.y;
        oam_buf[(slot << 2) + 3u] = OAM3_PACK(0u, 0u, 0u, 0u, 0u, 0u, OAM3_COMP_COPY);
        slot++;
    }

    /* 4. Glowing 16x16 bullets on Sprite Layer 2 (above FG bushes & shadows) */
    for (i = 0u; i < MAX_BULLETS; ++i) {
        int16_t bx, by;
        if (!bullets[i].active) continue;
        bx = (int16_t)(bullets[i].x >> 8) - 8;
        by = (int16_t)(bullets[i].y >> 8) - 8;
        oam_buf[(slot << 2) + 0u] = OAM0_PACK(1u, bullets[i].spr_idx);
        oam_buf[(slot << 2) + 1u] = (uint8_t)(bx & 0xFF);
        oam_buf[(slot << 2) + 2u] = (uint8_t)(by & 0xFF);
        oam_buf[(slot << 2) + 3u] = OAM3_PACK(1u, 0u, 0u, (bx < 0), (by < 0), 1u, OAM3_COMP_SATADD);
        slot++;
    }

    /* 5. Additive explosions & sparks on Sprite Layer 2 */
    for (i = 0u; i < MAX_EXPLOSIONS; ++i) {
        Explosion *e = &explosions[i];
        if (!e->active) continue;
        if (e->is_big) {
            uint8_t frame = (uint8_t)((16u - e->timer) >> 2);
            uint8_t ecomp;
            if (frame > 3u) frame = 3u;
            ecomp = (frame < 3u) ? OAM3_COMP_SATADD : OAM3_COMP_BLEND;
            oam_buf[(slot << 2) + 0u] = OAM0_PACK(1u, SPR_EXPLODE_BASE + (frame << 2));
            oam_buf[(slot << 2) + 1u] = e->x;
            oam_buf[(slot << 2) + 2u] = e->y;
            oam_buf[(slot << 2) + 3u] = OAM3_PACK(1u, (frame & 1u), 0u, 0u, 0u, 1u, ecomp);
        } else {
            oam_buf[(slot << 2) + 0u] = OAM0_PACK(1u, SPR_SPARK);
            oam_buf[(slot << 2) + 1u] = e->x;
            oam_buf[(slot << 2) + 2u] = e->y;
            oam_buf[(slot << 2) + 3u] = OAM3_PACK(0u, (e->timer & 1u), 0u, 0u, 0u, 1u, OAM3_COMP_SATADD);
        }
        slot++;
    }
}

/* ============================================================================
 * Water animation: build outside vblank, copy inside
 * ============================================================================ */
static uint8_t water_buf[64];

static void prepare_water(uint8_t phase) {
    uint8_t x, y, u;
    for (y = 0u; y < 8u; ++y) {
        for (x = 0u; x < 8u; ++x) {
            u = (uint8_t)((x + ((y < 4u) ? phase : 8u - (phase & 7u))) & 7u);
            water_buf[(y << 3) + x] =
                (((y == 2u) && u >= 1u && u <= 4u) || ((y == 6u) && u >= 3u && u <= 6u))
                    ? RGB332(3, 7, 3) :
                (((y == 3u) && u >= 2u && u <= 5u) || ((y == 7u) && u >= 4u))
                    ? RGB332(1, 5, 3) :
                ((x + y) & 1u) ? RGB332(0, 3, 3) : RGB332(0, 2, 2);
        }
    }
}

/* ============================================================================
 * Main Entry Point
 * ============================================================================ */
int main(void) {
    uint8_t quit = 0u;
    uint8_t i, alive_enemies;

    controller_init(NES_CONTROLLER_BANK);

    VIDEO_CTRL = VIDEO_CTRL_TILEMODE_MASK;
    vram_set_addr(VRAM_LAYER_CTRL, 1u);
    TILE_DATA = 0u;
    TILE_DATA = FINE_SCROLL_PACK(0u, 0u);
    TILE_DATA = COL_TRANSP;
    TILE_DATA = 0u;
    TILE_DATA = 0u;
    TILE_DATA = FINE_SCROLL_PACK(0u, 0u);
    TILE_DATA = COL_TRANSP;
    TILE_DATA = 0u;
    TILE_DATA = 0u;
    TILE_DATA = 0x00u; /* VRAM_BG_SAT_ADD */
    TILE_DATA = 0x00u; /* VRAM_BG_SAT_SUB */

    vram_fill(VRAM_BG_TILE_MAP, 0u, 957u);
    vram_fill(VRAM_FG_TILE_MAP, 0u, 957u);
    vram_fill(VRAM_FG_TILE_ATTR, TILE_ATTR_COMP_COPY, 957u);
    vram_fill(VRAM_SPR_OAM, 0u, 256u);

    build_bg_tiles();
    build_fg_tiles();
    build_tank_sprites();
    build_fx_sprites();

    score = 0u;
    game_over = 0u;
    fx_flash = 0u;
    fx_flash_type = FLASH_WARM;
    start_wave(1u);

    vram_set_addr(VRAM_LAYER_CTRL, 1u);
    TILE_DATA = (uint8_t)(LAYER_ALL_EN | LAYER_SAT_ORDER);

    controller_init(NES_CONTROLLER_BANK);
    while (!quit) {
        frame_count++;
        controller_poll_update(NES_CONTROLLER_BANK);

        if ((pad1_state & (NES_BTN_SELECT | NES_BTN_START)) ==
            (NES_BTN_SELECT | NES_BTN_START)) {
            quit = 1u;
            break;
        }
        if (UART_STATUS & UART_STATUS_RX_READY) {
            uint8_t ch = UART_DATA;
            if (ch == 'q' || ch == 'Q') {
                quit = 1u;
                break;
            }
        }

        if (game_over) {
            if ((pad1_state & NES_BTN_START) && !(pad1_prev & NES_BTN_START)) {
                score = 0u;
                game_over = 0u;
                start_wave(1u);
            }
        } else {
            if (wave_banner_timer > 0u) {
                wave_banner_timer--;
                if (wave_banner_timer == 0u) {
                    draw_hud();
                }
            }
            update_player();
            update_ai();
            update_bullets();

            alive_enemies = 0u;
            for (i = 1u; i < MAX_TANKS; ++i) {
                if (tanks[i].active) ++alive_enemies;
            }
            if (alive_enemies == 0u) {
                score += 500u;
                start_wave((uint8_t)(wave + 1u));
            }
        }

        update_fx();
        build_oam();
        if ((frame_count & 15u) == 0u) prepare_water((uint8_t)((frame_count >> 4) & 7u));

        wait_vsync();
        flush_frame_fx();
        vram_write_block(VRAM_SPR_OAM, oam_buf, 256u);
        if ((frame_count & 15u) == 0u) {
            vram_write_block(VRAM_BG_TILE_ART + (uint16_t)BG_WATER * 64u, water_buf, 64u);
        }
    }

    vram_set_addr(VRAM_BG_SAT_ADD, 1u);
    TILE_DATA = 0x00u;
    TILE_DATA = 0x00u;
    VIDEO_CTRL = 0u;
    c_clear(' ');
    c_gotoxy(0u, 0u);
    c_puts("Thanks for playing Tank Battle!\n");
    return 0;
}