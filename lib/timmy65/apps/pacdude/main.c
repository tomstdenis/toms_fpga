/* main.c - PacDude (Pac-Man clone) for timmy65 tilemode + NES pad
 *
 * Build with cc65. Override controller bank with -DPAD_BANK=0..3 (default: 3).
 * Controls:
 *   NES D-Pad      : Move PacDude
 *   NES Start      : Pause / Unpause (or Restart on Game Over)
 *   Start + Select : Quit to text mode
 *   UART 'q' / 'Q' : Quit to text mode
 */

#include <stdint.h>
#include "timmy65.h"

#ifdef __CC65__
#pragma static-locals(on)
#endif

#ifndef PAD_BANK
#define PAD_BANK                3u
#endif

#define VRAM_SIZE               20480u
#define TRANSPARENT_PIXEL       0xE3u

/* Maze geometry: 28x27 tiles centered on 32x28 visible screen (row 0 = HUD) */
#define MAZE_W                  28u
#define MAZE_H                  27u
#define MAZE_X0                 2u
#define MAZE_Y0                 1u

/* BG tile indices */
#define BG_EMPTY                0u
#define BG_WALL_BASE            1u   /* 1..16: auto-tiled wall variants */
#define BG_GATE                 17u
#define BG_DOT                  18u
#define BG_PELLET               19u

/* FG tile indices */
#define TILE_LIFE               37u

/* 16x16 sprite art indices (each 16x16 sprite uses 4 slots) */
#define SPR_PAC_CLOSED          0u
#define SPR_PAC_H1              4u
#define SPR_PAC_H2              8u
#define SPR_PAC_V1              12u
#define SPR_PAC_V2              16u
#define SPR_PAC_DIE0            20u
#define SPR_PAC_DIE1            24u
#define SPR_PAC_DIE2            28u
#define SPR_GHOST_BASE          32u  /* 4 ghosts x 2 frames = 32..60 */
#define SPR_GHOST_FRIGHT        64u  /* 2 frames: 64, 68 */
#define SPR_GHOST_FLASH         72u  /* 2 frames: 72, 76 */
#define SPR_GHOST_EYES          80u

/* Directions */
#define DIR_RIGHT               0u
#define DIR_DOWN                1u
#define DIR_LEFT                2u
#define DIR_UP                  3u
#define DIR_NONE                4u

/* Ghost states */
#define G_HOME                  0u
#define G_EXIT                  1u
#define G_NORMAL                2u
#define G_FRIGHT                3u
#define G_EATEN                 4u

#define NUM_GHOSTS              4u

static const int8_t dir_dx[4] = { 1, 0, -1, 0 };
static const int8_t dir_dy[4] = { 0, 1, 0, -1 };
static const uint8_t opp_dir[4] = { DIR_LEFT, DIR_UP, DIR_RIGHT, DIR_DOWN };

/* 28x27 maze template: '#' wall, '.' dot, 'o' pellet, '-' gate, ' ' empty */
static const char * const maze_init[MAZE_H] = {
    "############################",
    "#............##............#",
    "#.####.#####.##.#####.####.#",
    "#o####.#####.##.#####.####o#",
    "#.####.#####.##.#####.####.#",
    "#..........................#",
    "#.####.##.########.##.####.#",
    "#.####.##.########.##.####.#",
    "#......##....##....##......#",
    "######.##### ## #####.######",
    "     #.##### ## #####.#     ",
    "     #.##          ##.#     ",
    "     #.## ###--### ##.#     ",
    "######.## #      # ##.######",
    "      .   #      #   .      ",
    "######.## #      # ##.######",
    "     #.## ######## ##.#     ",
    "     #.##          ##.#     ",
    "     #.## ######## ##.#     ",
    "######.## ######## ##.######",
    "#............##............#",
    "#.####.#####.##.#####.####.#",
    "#o..##.......  .......##..o#",
    "#.####.##.########.##.####.#",
    "#.####.##.########.##.####.#",
    "#..........................#",
    "############################"
};

/* Runtime maze copy (756 bytes) */
static uint8_t maze[MAZE_H][MAZE_W];

/* Player state (pixel coords are maze-relative: tx*8, ty*8) */
static uint8_t pac_x, pac_y;
static uint8_t pac_dir, pac_want;
static uint8_t pac_anim;

/* Ghost state */
static uint8_t gh_x[NUM_GHOSTS];
static uint8_t gh_y[NUM_GHOSTS];
static uint8_t gh_dir[NUM_GHOSTS];
static uint8_t gh_state[NUM_GHOSTS];
static uint8_t gh_timer[NUM_GHOSTS];
static uint8_t gh_spd_cnt;

/* Game state */
static uint8_t  lives;
static uint8_t  level;
static uint16_t dots_left;
static uint8_t  fright_timer;
static uint8_t  eat_combo;
static uint8_t  ready_timer;
static uint8_t  die_timer;
static uint8_t  clear_timer;
static uint8_t  paused;
static uint8_t  game_over;
static uint8_t  hud_dirty;
static uint8_t  score_dig[5];
static uint8_t  rng_state = 0x5Du;

/* 8x8 1-bit arcade font: 0..9 (tiles 1..10), A..Z (tiles 11..36) */
static const uint8_t hud_font[36][8] = {
    {0x3C,0x66,0x6E,0x76,0x66,0x66,0x3C,0x00}, /* 0 */
    {0x18,0x38,0x18,0x18,0x18,0x18,0x7E,0x00}, /* 1 */
    {0x3C,0x66,0x06,0x1C,0x30,0x60,0x7E,0x00}, /* 2 */
    {0x3C,0x66,0x06,0x1C,0x06,0x66,0x3C,0x00}, /* 3 */
    {0x0C,0x1C,0x3C,0x6C,0x7E,0x0C,0x0C,0x00}, /* 4 */
    {0x7E,0x60,0x7C,0x06,0x06,0x66,0x3C,0x00}, /* 5 */
    {0x3C,0x60,0x7C,0x66,0x66,0x66,0x3C,0x00}, /* 6 */
    {0x7E,0x06,0x0C,0x18,0x30,0x30,0x30,0x00}, /* 7 */
    {0x3C,0x66,0x66,0x3C,0x66,0x66,0x3C,0x00}, /* 8 */
    {0x3C,0x66,0x66,0x3E,0x06,0x0C,0x38,0x00}, /* 9 */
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
    {0x7E,0x06,0x0C,0x18,0x30,0x60,0x7E,0x00}  /* Z */
};

/* 16x16 PacDude sprites (full 16-char rows) */
static const char * const art_pac_closed[16] = {
    "................",
    ".....YYYYYY.....",
    "...YYYYYYYYYY...",
    "..YYYYYYYYYYYY..",
    "..YYYYYYYYYYYY..",
    ".YYYYYYYYYYYYYY.",
    ".YYYYYYYYYYYYYY.",
    ".YYYYYYYYYYYYYY.",
    ".YYYYYYYYYYYYYY.",
    ".YYYYYYYYYYYYYY.",
    ".YYYYYYYYYYYYYY.",
    "..YYYYYYYYYYYY..",
    "..YYYYYYYYYYYY..",
    "...YYYYYYYYYY...",
    ".....YYYYYY.....",
    "................"
};
static const char * const art_pac_h1[16] = {
    "................",
    ".....YYYYYY.....",
    "...YYYYYYYYYY...",
    "..YYYYYYYYYYYY..",
    "..YYYYYYYYYYYY..",
    ".YYYYYYYYYYYY...",
    ".YYYYYYYYY......",
    ".YYYYYYY........",
    ".YYYYYYY........",
    ".YYYYYYYYY......",
    ".YYYYYYYYYYYY...",
    "..YYYYYYYYYYYY..",
    "..YYYYYYYYYYYY..",
    "...YYYYYYYYYY...",
    ".....YYYYYY.....",
    "................"
};
static const char * const art_pac_h2[16] = {
    "................",
    ".....YYYYYY.....",
    "...YYYYYYYYYY...",
    "..YYYYYYYYYY....",
    "..YYYYYYYY......",
    ".YYYYYYY........",
    ".YYYYYY.........",
    ".YYYYY..........",
    ".YYYYY..........",
    ".YYYYYY.........",
    ".YYYYYYY........",
    "..YYYYYYYY......",
    "..YYYYYYYYYY....",
    "...YYYYYYYYYY...",
    ".....YYYYYY.....",
    "................"
};
static const char * const art_pac_v1[16] = {
    "................",
    ".....YYYYYY.....",
    "...YYYYYYYYYY...",
    "..YYYYYYYYYYYY..",
    "..YYYYYYYYYYYY..",
    ".YYYYYYYYYYYYYY.",
    ".YYYYYYYYYYYYYY.",
    ".YYYYYY..YYYYYY.",
    ".YYYYYY..YYYYYY.",
    ".YYYYY....YYYYY.",
    ".YYYYY....YYYYY.",
    "..YYYY....YYYY..",
    "..YYY......YYY..",
    "...YY......YY...",
    "................",
    "................"
};
static const char * const art_pac_v2[16] = {
    "................",
    ".....YYYYYY.....",
    "...YYYYYYYYYY...",
    "..YYYYYYYYYYYY..",
    "..YYYYYYYYYYYY..",
    ".YYYYYY..YYYYYY.",
    ".YYYYY....YYYYY.",
    ".YYYY......YYYY.",
    ".YYYY......YYYY.",
    ".YYY........YYY.",
    ".YY..........YY.",
    "..Y..........Y..",
    "................",
    "................",
    "................",
    "................"
};
static const char * const art_pac_die0[16] = {
    "................",
    "................",
    "..Y..........Y..",
    "..YY........YY..",
    ".YYYY......YYYY.",
    ".YYYYY....YYYYY.",
    ".YYYYYY..YYYYYY.",
    ".YYYYYYYYYYYYYY.",
    ".YYYYYYYYYYYYYY.",
    ".YYYYYYYYYYYYYY.",
    "..YYYYYYYYYYYY..",
    "..YYYYYYYYYYYY..",
    "...YYYYYYYYYY...",
    ".....YYYYYY.....",
    "................",
    "................"
};
static const char * const art_pac_die1[16] = {
    "................",
    "................",
    "................",
    "................",
    "................",
    "................",
    ".Y............Y.",
    ".YYY........YYY.",
    ".YYYYY....YYYYY.",
    "..YYYYYYYYYYYY..",
    "..YYYYYYYYYYYY..",
    "...YYYYYYYYYY...",
    "....YYYYYYYY....",
    "......YYYY......",
    "................",
    "................"
};
static const char * const art_pac_die2[16] = {
    "................",
    ".......Y........",
    "..Y....Y....Y...",
    "...Y.......Y....",
    "................",
    "................",
    ".YY..........YY.",
    "................",
    "................",
    "...Y.......Y....",
    "..Y....Y....Y...",
    ".......Y........",
    "................",
    "................",
    "................",
    "................"
};

/* 16x16 Ghost templates: 'B'=body, 'W'=eye white, 'P'=pupil */
static const char * const art_ghost0[16] = {
    "................",
    ".....BBBBBB.....",
    "...BBBBBBBBBB...",
    "..BBBBBBBBBBBB..",
    "..BBWWBBBBWWBB..",
    ".BBWWWWBBWWWWBB.",
    ".BBWWPPBBWWPPBB.",
    ".BBWWPPBBWWPPBB.",
    ".BBBBBBBBBBBBBB.",
    ".BBBBBBBBBBBBBB.",
    ".BBBBBBBBBBBBBB.",
    ".BBBBBBBBBBBBBB.",
    ".BBBBBBBBBBBBBB.",
    ".BBB.BBBBBB.BBB.",
    ".BB...BBBB...BB.",
    "................"
};
static const char * const art_ghost1[16] = {
    "................",
    ".....BBBBBB.....",
    "...BBBBBBBBBB...",
    "..BBBBBBBBBBBB..",
    "..BBWWBBBBWWBB..",
    ".BBWWWWBBWWWWBB.",
    ".BBWWPPBBWWPPBB.",
    ".BBWWPPBBWWPPBB.",
    ".BBBBBBBBBBBBBB.",
    ".BBBBBBBBBBBBBB.",
    ".BBBBBBBBBBBBBB.",
    ".BBBBBBBBBBBBBB.",
    ".BBBBBBBBBBBBBB.",
    ".BBBB.BBBB.BBBB.",
    "..BB...BB...BB..",
    "................"
};
static const char * const art_fright0[16] = {
    "................",
    ".....BBBBBB.....",
    "...BBBBBBBBBB...",
    "..BBBBBBBBBBBB..",
    "..BBBBBBBBBBBB..",
    ".BBBBWWBBWWBBBB.",
    ".BBBBWWBBWWBBBB.",
    ".BBBBBBBBBBBBBB.",
    ".BBBBBBBBBBBBBB.",
    ".BBW..W..W..WBB.",
    ".B..WW.WW.WW..B.",
    ".BBBBBBBBBBBBBB.",
    ".BBBBBBBBBBBBBB.",
    ".BBB.BBBBBB.BBB.",
    ".BB...BBBB...BB.",
    "................"
};
static const char * const art_fright1[16] = {
    "................",
    ".....BBBBBB.....",
    "...BBBBBBBBBB...",
    "..BBBBBBBBBBBB..",
    "..BBBBBBBBBBBB..",
    ".BBBBWWBBWWBBBB.",
    ".BBBBWWBBWWBBBB.",
    ".BBBBBBBBBBBBBB.",
    ".BBBBBBBBBBBBBB.",
    ".BBW..W..W..WBB.",
    ".B..WW.WW.WW..B.",
    ".BBBBBBBBBBBBBB.",
    ".BBBBBBBBBBBBBB.",
    ".BBBB.BBBB.BBBB.",
    "..BB...BB...BB..",
    "................"
};
static const char * const art_eyes[16] = {
    "................",
    "................",
    "................",
    "................",
    "....WW....WW....",
    "...WWWW..WWWW...",
    "...WWPP..WWPP...",
    "...WWPP..WWPP...",
    "................",
    "................",
    "................",
    "................",
    "................",
    "................",
    "................",
    "................"
};

static uint8_t rng_next(void)
{
    uint8_t b = (uint8_t)((rng_state >> 7) & 1u);
    rng_state = (uint8_t)(rng_state << 1);
    if (b) rng_state ^= 0x1Du;
    return rng_state;
}

static void uart_puts(const char *s)
{
    while (*s) uart_putc_blocking(*s++);
}

static void vram_set_addr(uint16_t addr)
{
    TILE_ADDR_LO = (uint8_t)(addr & 0xFFu);
    TILE_ADDR_HI = (uint8_t)(addr >> 8);
}

static void vram_poke(uint16_t addr, uint8_t val)
{
    TILE_ADDR_STRIDE = 1;
    vram_set_addr(addr);
    TILE_DATA = val;
}

static void wait_vsync(void)
{
    INT_PENDING = INT_VGA_VSYNC_MASK;
    while ((INT_PENDING & INT_VGA_VSYNC_MASK) == 0u) {
        /* wait */
    }
    INT_PENDING = INT_VGA_VSYNC_MASK;
}

static uint8_t char_to_tile(char c)
{
    if (c >= '0' && c <= '9') return (uint8_t)(1u + (c - '0'));
    if (c >= 'A' && c <= 'Z') return (uint8_t)(11u + (c - 'A'));
    if (c >= 'a' && c <= 'z') return (uint8_t)(11u + (c - 'a'));
    return 0u;
}

static void fg_puts(uint8_t col, uint8_t row, const char *s)
{
    TILE_ADDR_STRIDE = 1;
    vram_set_addr((uint16_t)(VRAM_FG_TILE_MAP + ((uint16_t)row * 33u) + col));
    while (*s) TILE_DATA = char_to_tile(*s++);
}

static void fg_clear_row(uint8_t row)
{
    uint8_t x;
    TILE_ADDR_STRIDE = 1;
    vram_set_addr((uint16_t)(VRAM_FG_TILE_MAP + ((uint16_t)row * 33u)));
    for (x = 0u; x < 33u; ++x) TILE_DATA = 0u;
}

static void bg_set_tile(uint8_t tx, uint8_t ty, uint8_t tile)
{
    vram_poke((uint16_t)(VRAM_BG_TILE_MAP + (uint16_t)(MAZE_Y0 + ty) * 33u + (MAZE_X0 + tx)), tile);
}

static void add_score(uint8_t tens)
{
    uint8_t carry = tens;
    int8_t i;
    for (i = 3; i >= 0 && carry > 0u; --i) {
        uint8_t sum = (uint8_t)(score_dig[i] + carry);
        carry = 0u;
        while (sum >= 10u) {
            sum -= 10u;
            ++carry;
        }
        score_dig[i] = sum;
    }
    hud_dirty = 1u;
}

static void upload_spr16(uint8_t idx, const char * const *art,
                         uint8_t c_body, uint8_t c_white, uint8_t c_pupil)
{
    uint8_t y, x;
    char ch;

    TILE_ADDR_STRIDE = 1;
    vram_set_addr((uint16_t)(VRAM_SPR_ART + ((uint16_t)idx << 6)));
    for (y = 0u; y < 16u; ++y) {
        for (x = 0u; x < 16u; ++x) {
            ch = art[y][x];
            if (ch == 'Y' || ch == 'B')      TILE_DATA = c_body;
            else if (ch == 'W')              TILE_DATA = c_white;
            else if (ch == 'P')              TILE_DATA = c_pupil;
            else                             TILE_DATA = TRANSPARENT_PIXEL;
        }
    }
}

static void load_assets(void)
{
    static const uint8_t ghost_col[NUM_GHOSTS] = { 0xE0u, 0xF3u, 0x1Fu, 0xF4u };
    static const uint8_t grad[8] = { 0xFF, 0xFF, 0xFE, 0xFC, 0xFC, 0xF8, 0xF4, 0xF0 };
    uint16_t i;
    uint8_t t, y, x, bits, edge;

    TILE_ADDR_STRIDE = 1;
    vram_set_addr(0x0000u);
    for (i = 0u; i < VRAM_SIZE; ++i) TILE_DATA = 0x00u;

    /* BG tiles 1..16: 16 auto-tiled wall variants (mask: bit0=U, 1=R, 2=D, 3=L) */
    for (t = 0u; t < 16u; ++t) {
        vram_set_addr((uint16_t)(VRAM_BG_TILE_ART + ((uint16_t)(BG_WALL_BASE + t) << 6)));
        for (y = 0u; y < 8u; ++y) {
            for (x = 0u; x < 8u; ++x) {
                edge = 0u;
                if (!(t & 1u) && y < 2u) edge = 1u;
                if (!(t & 2u) && x > 5u) edge = 1u;
                if (!(t & 4u) && y > 5u) edge = 1u;
                if (!(t & 8u) && x < 2u) edge = 1u;
                TILE_DATA = edge ? 0x03u : 0x01u;
            }
        }
    }

    /* BG tile 17: Ghost house gate */
    vram_set_addr((uint16_t)(VRAM_BG_TILE_ART + ((uint16_t)BG_GATE << 6)));
    for (y = 0u; y < 8u; ++y)
        for (x = 0u; x < 8u; ++x)
            TILE_DATA = (y == 3u || y == 4u) ? 0xF3u : 0x00u;

    /* BG tile 18: Dot */
    vram_set_addr((uint16_t)(VRAM_BG_TILE_ART + ((uint16_t)BG_DOT << 6)));
    for (y = 0u; y < 8u; ++y)
        for (x = 0u; x < 8u; ++x)
            TILE_DATA = (x >= 3u && x <= 4u && y >= 3u && y <= 4u) ? 0xFEu : 0x00u;

    /* BG tile 19: Power pellet */
    vram_set_addr((uint16_t)(VRAM_BG_TILE_ART + ((uint16_t)BG_PELLET << 6)));
    for (y = 0u; y < 8u; ++y) {
        for (x = 0u; x < 8u; ++x) {
            if ((x >= 2u && x <= 5u && y >= 1u && y <= 6u) ||
                (y >= 2u && y <= 5u && x >= 1u && x <= 6u))
                TILE_DATA = 0xFCu;
            else
                TILE_DATA = 0x00u;
        }
    }

    /* FG tile 0 transparent, 1..36 font */
    vram_set_addr(VRAM_FG_TILE_ART);
    for (i = 0u; i < 64u; ++i) TILE_DATA = TRANSPARENT_PIXEL;
    for (t = 0u; t < 36u; ++t) {
        vram_set_addr((uint16_t)(VRAM_FG_TILE_ART + ((uint16_t)(t + 1u) << 6)));
        for (y = 0u; y < 8u; ++y) {
            bits = hud_font[t][y];
            for (x = 0u; x < 8u; ++x) {
                TILE_DATA = (bits & 0x80u) ? grad[y] : TRANSPARENT_PIXEL;
                bits = (uint8_t)(bits << 1);
            }
        }
    }

    /* FG life icon: mini PacDude */
    vram_set_addr((uint16_t)(VRAM_FG_TILE_ART + ((uint16_t)TILE_LIFE << 6)));
    for (y = 0u; y < 8u; ++y) {
        static const char * const icon[8] = {
            "..YYYY..", ".YYYYYY.", "YYYYY...", "YYYY....",
            "YYYY....", "YYYYY...", ".YYYYYY.", "..YYYY.."
        };
        for (x = 0u; x < 8u; ++x)
            TILE_DATA = (icon[y][x] == 'Y') ? 0xFCu : TRANSPARENT_PIXEL;
    }

    /* Upload 16x16 sprites */
    upload_spr16(SPR_PAC_CLOSED, art_pac_closed, 0xFCu, 0xFFu, 0x03u);
    upload_spr16(SPR_PAC_H1,     art_pac_h1,     0xFCu, 0xFFu, 0x03u);
    upload_spr16(SPR_PAC_H2,     art_pac_h2,     0xFCu, 0xFFu, 0x03u);
    upload_spr16(SPR_PAC_V1,     art_pac_v1,     0xFCu, 0xFFu, 0x03u);
    upload_spr16(SPR_PAC_V2,     art_pac_v2,     0xFCu, 0xFFu, 0x03u);
    upload_spr16(SPR_PAC_DIE0,   art_pac_die0,   0xFCu, 0xFFu, 0x03u);
    upload_spr16(SPR_PAC_DIE1,   art_pac_die1,   0xFCu, 0xFFu, 0x03u);
    upload_spr16(SPR_PAC_DIE2,   art_pac_die2,   0xFCu, 0xFFu, 0x03u);

    for (t = 0u; t < NUM_GHOSTS; ++t) {
        upload_spr16((uint8_t)(SPR_GHOST_BASE + t * 8u),      art_ghost0, ghost_col[t], 0xFFu, 0x03u);
        upload_spr16((uint8_t)(SPR_GHOST_BASE + t * 8u + 4u), art_ghost1, ghost_col[t], 0xFFu, 0x03u);
    }
    upload_spr16(SPR_GHOST_FRIGHT,      art_fright0, 0x03u, 0xFEu, 0x03u);
    upload_spr16(SPR_GHOST_FRIGHT + 4u, art_fright1, 0x03u, 0xFEu, 0x03u);
    upload_spr16(SPR_GHOST_FLASH,       art_fright0, 0xFFu, 0xE0u, 0x03u);
    upload_spr16(SPR_GHOST_FLASH + 4u,  art_fright1, 0xFFu, 0xE0u, 0x03u);
    upload_spr16(SPR_GHOST_EYES,        art_eyes,    0x00u, 0xFFu, 0x03u);

    vram_poke(VRAM_BG_DEF_COLOR, 0x00u);
    vram_poke(VRAM_FG_DEF_COLOR, 0x00u);
    vram_poke(VRAM_LAYER_CTRL,   LAYER_ALL_EN);
}

static uint8_t is_wall_init(int8_t tx, int8_t ty)
{
    if (tx < 0 || tx >= (int8_t)MAZE_W || ty < 0 || ty >= (int8_t)MAZE_H) return 0u;
    return (maze_init[ty][tx] == '#') ? 1u : 0u;
}

static void load_maze(void)
{
    uint8_t x, y, mask, tile;
    char c;

    dots_left = 0u;
    TILE_ADDR_STRIDE = 1;
    vram_set_addr(VRAM_BG_TILE_MAP);
    for (y = 0u; y < 29u; ++y)
        for (x = 0u; x < 33u; ++x)
            TILE_DATA = BG_EMPTY;

    for (y = 0u; y < MAZE_H; ++y) {
        for (x = 0u; x < MAZE_W; ++x) {
            c = maze_init[y][x];
            maze[y][x] = (uint8_t)c;
            if (c == '#') {
                mask = 0u;
                if (is_wall_init((int8_t)x, (int8_t)y - 1)) mask |= 1u;
                if (is_wall_init((int8_t)x + 1, (int8_t)y)) mask |= 2u;
                if (is_wall_init((int8_t)x, (int8_t)y + 1)) mask |= 4u;
                if (is_wall_init((int8_t)x - 1, (int8_t)y)) mask |= 8u;
                tile = (uint8_t)(BG_WALL_BASE + mask);
            } else if (c == '-') {
                tile = BG_GATE;
            } else if (c == '.') {
                tile = BG_DOT;
                ++dots_left;
            } else if (c == 'o') {
                tile = BG_PELLET;
                ++dots_left;
            } else {
                tile = BG_EMPTY;
            }
            bg_set_tile(x, y, tile);
        }
    }
}

static void reset_positions(void)
{
    static const uint8_t gx0[NUM_GHOSTS] = { 13u, 13u, 11u, 15u };
    static const uint8_t gy0[NUM_GHOSTS] = { 11u, 14u, 14u, 14u };
    /* Release timers ticked at 15 Hz: 0s, 4s, 9s, 14s */
    static const uint8_t rel[NUM_GHOSTS] = { 0u, 60u, 135u, 210u };
    uint8_t i;

    pac_x    = 13u * 8u;
    pac_y    = 22u * 8u;
    pac_dir  = DIR_LEFT;
    pac_want = DIR_LEFT;
    pac_anim = 0u;

    for (i = 0u; i < NUM_GHOSTS; ++i) {
        gh_x[i]     = (uint8_t)(gx0[i] * 8u);
        gh_y[i]     = (uint8_t)(gy0[i] * 8u);
        gh_dir[i]   = (i == 0u) ? DIR_LEFT : DIR_UP;
        gh_state[i] = (i == 0u) ? G_NORMAL : G_HOME;
        gh_timer[i] = (level > 3u) ? (uint8_t)(rel[i] >> 1) : rel[i];
    }

    gh_spd_cnt   = 0u;
    fright_timer = 0u;
    eat_combo    = 0u;
    ready_timer  = 90u;
    die_timer    = 0u;
    hud_dirty    = 1u;
}

static void reset_game(void)
{
    uint8_t i;
    lives       = 3u;
    level       = 1u;
    paused      = 0u;
    game_over   = 0u;
    clear_timer = 0u;
    for (i = 0u; i < 5u; ++i) score_dig[i] = 0u;
    load_maze();
    reset_positions();
}

static void put_2digits(uint8_t col, uint8_t row, uint8_t v)
{
    char buf[3];
    buf[0] = (char)('0' + ((v / 10u) % 10u));
    buf[1] = (char)('0' + (v % 10u));
    buf[2] = '\0';
    fg_puts(col, row, buf);
}

static void update_hud(void)
{
    char buf[6];
    uint8_t i;

    fg_puts(1u, 0u, "SCORE ");
    for (i = 0u; i < 5u; ++i) buf[i] = (char)('0' + score_dig[i]);
    buf[5] = '\0';
    fg_puts(7u, 0u, buf);

    fg_puts(15u, 0u, "LVL ");
    put_2digits(19u, 0u, level);

    vram_set_addr(VRAM_FG_TILE_MAP + 27u);
    for (i = 0u; i < 3u; ++i) TILE_DATA = (i < lives) ? TILE_LIFE : 0u;

    fg_clear_row(15u);
    fg_clear_row(17u);
    if (game_over) {
        fg_puts(11u, 15u, "GAME OVER");
        fg_puts(10u, 17u, "PRESS START");
    } else if (paused) {
        fg_puts(13u, 15u, "PAUSED");
        fg_puts(10u, 17u, "PRESS START");
    } else if (clear_timer) {
        fg_puts(10u, 15u, "LEVEL CLEAR");
    } else if (ready_timer) {
        fg_puts(13u, 15u, "READY");
    }

    hud_dirty = 0u;
}

static uint8_t can_enter(int8_t tx, int8_t ty, uint8_t allow_gate)
{
    uint8_t c;
    if (ty < 0 || ty >= (int8_t)MAZE_H) return 0u;
    if (tx < 0 || tx >= (int8_t)MAZE_W) return (ty == 14) ? 1u : 0u;
    c = maze[ty][tx];
    if (c == '#') return 0u;
    if (c == '-' && !allow_gate) return 0u;
    return 1u;
}

static void step_entity(uint8_t *x, uint8_t *y, uint8_t dir)
{
    int16_t nx = (int16_t)(*x) + dir_dx[dir];
    int16_t ny = (int16_t)(*y) + dir_dy[dir];
    if (nx < 0) nx = (int16_t)((MAZE_W - 1u) * 8u);
    else if (nx >= (int16_t)(MAZE_W * 8u)) nx = 0;
    *x = (uint8_t)nx;
    *y = (uint8_t)ny;
}

static void update_pac(void)
{
    uint8_t tx, ty, c, i;

    /* Instant 180-degree reversal mid-tile */
    if (pac_want == opp_dir[pac_dir]) {
        pac_dir = pac_want;
    }

    if ((pac_x & 7u) == 0u && (pac_y & 7u) == 0u) {
        tx = (uint8_t)(pac_x >> 3);
        ty = (uint8_t)(pac_y >> 3);

        /* Eat dot or power pellet */
        c = maze[ty][tx];
        if (c == '.' || c == 'o') {
            maze[ty][tx] = ' ';
            bg_set_tile(tx, ty, BG_EMPTY);
            if (dots_left > 0u) --dots_left;
            if (c == '.') {
                add_score(1u); /* +10 */
            } else {
                add_score(5u); /* +50 */
                fright_timer = (level >= 6u) ? 120u : (uint8_t)(240u - level * 20u);
                eat_combo    = 0u;
                for (i = 0u; i < NUM_GHOSTS; ++i) {
                    if (gh_state[i] == G_NORMAL || gh_state[i] == G_FRIGHT) {
                        gh_state[i] = G_FRIGHT;
                        gh_dir[i]   = opp_dir[gh_dir[i]];
                    }
                }
            }
            if (dots_left == 0u) {
                clear_timer = 120u;
                hud_dirty   = 1u;
                return;
            }
        }

        if (can_enter((int8_t)tx + dir_dx[pac_want], (int8_t)ty + dir_dy[pac_want], 0u)) {
            pac_dir = pac_want;
        }
        if (!can_enter((int8_t)tx + dir_dx[pac_dir], (int8_t)ty + dir_dy[pac_dir], 0u)) {
            return;
        }
    }

    step_entity(&pac_x, &pac_y, pac_dir);
    ++pac_anim;
}

static uint8_t choose_ghost_dir(uint8_t g, uint8_t tx, uint8_t ty,
                                uint8_t targ_x, uint8_t targ_y, uint8_t allow_gate)
{
    uint8_t d, best_d = DIR_NONE, avail = 0u;
    uint16_t best_dist = 0xFFFFu, dist;
    int8_t nx, ny;
    uint8_t dx, dy;

    if (gh_state[g] == G_FRIGHT) {
        uint8_t opts[4];
        for (d = 0u; d < 4u; ++d) {
            if (d == opp_dir[gh_dir[g]]) continue;
            if (can_enter((int8_t)tx + dir_dx[d], (int8_t)ty + dir_dy[d], allow_gate)) {
                opts[avail++] = d;
            }
        }
        if (avail > 0u) return opts[rng_next() % avail];
        return opp_dir[gh_dir[g]];
    }

    for (d = 0u; d < 4u; ++d) {
        if (d == opp_dir[gh_dir[g]]) continue;
        nx = (int8_t)tx + dir_dx[d];
        ny = (int8_t)ty + dir_dy[d];
        if (!can_enter(nx, ny, allow_gate)) continue;
        dx = (nx > (int8_t)targ_x) ? (uint8_t)(nx - (int8_t)targ_x) : (uint8_t)((int8_t)targ_x - nx);
        dy = (ny > (int8_t)targ_y) ? (uint8_t)(ny - (int8_t)targ_y) : (uint8_t)((int8_t)targ_y - ny);
        dist = (uint16_t)dx * dx + (uint16_t)dy * dy;
        if (dist < best_dist) {
            best_dist = dist;
            best_d    = d;
        }
    }
    return (best_d != DIR_NONE) ? best_d : opp_dir[gh_dir[g]];
}

static void update_ghosts(uint8_t frame)
{
    uint8_t i, tx, ty, targ_x, targ_y, steps, s;
    uint8_t ptx = (uint8_t)(pac_x >> 3);
    uint8_t pty = (uint8_t)(pac_y >> 3);
    uint8_t scatter = ((frame & 0xC0u) == 0xC0u) ? 1u : 0u;
    uint8_t skip_period = (level >= 4u) ? 6u : (uint8_t)(2u + level);
    uint8_t normal_move = 1u;

    /* Normal ghosts move 3/4 frames on lvl 1 (75%), up to 6/7 frames on lvl 4+ (86%) */
    if (++gh_spd_cnt > skip_period) {
        gh_spd_cnt  = 0u;
        normal_move = 0u;
    }

    for (i = 0u; i < NUM_GHOSTS; ++i) {
        if (gh_state[i] == G_HOME) {
            /* Bob up and down inside the ghost house */
            if (gh_y[i] <= 13u * 8u + 4u) gh_dir[i] = DIR_DOWN;
            if (gh_y[i] >= 15u * 8u - 4u) gh_dir[i] = DIR_UP;
            if ((frame & 1u) == 0u) step_entity(&gh_x[i], &gh_y[i], gh_dir[i]);
            if ((frame & 3u) == 0u) {
                if (gh_timer[i] > 0u) {
                    --gh_timer[i];
                } else {
                    gh_state[i] = G_EXIT;
                }
            }
            continue;
        }

        if (gh_state[i] == G_EXIT) {
            if ((frame & 1u) == 0u) {
                if (gh_x[i] < 13u * 8u)      ++gh_x[i];
                else if (gh_x[i] > 13u * 8u) --gh_x[i];
                else if (gh_y[i] > 11u * 8u) --gh_y[i];
                else {
                    gh_state[i] = fright_timer ? G_FRIGHT : G_NORMAL;
                    gh_dir[i]   = (rng_next() & 1u) ? DIR_LEFT : DIR_RIGHT;
                }
            }
            continue;
        }

        /* Speed control */
        if (gh_state[i] == G_EATEN) {
            steps = 2u;
        } else if (gh_state[i] == G_FRIGHT) {
            steps = (frame & 1u) ? 0u : 1u;
        } else {
            steps = normal_move;
        }

        for (s = 0u; s < steps; ++s) {
            if ((gh_x[i] & 7u) == 0u && (gh_y[i] & 7u) == 0u) {
                tx = (uint8_t)(gh_x[i] >> 3);
                ty = (uint8_t)(gh_y[i] >> 3);

                if (gh_state[i] == G_EATEN && tx == 13u && ty == 11u) {
                    gh_state[i] = G_NORMAL;
                    gh_dir[i]   = DIR_LEFT;
                }

                if (gh_state[i] == G_EATEN) {
                    targ_x = 13u;
                    targ_y = 11u;
                } else if (scatter) {
                    targ_x = (i & 1u) ? 26u : 1u;
                    targ_y = (i & 2u) ? 25u : 1u;
                } else if (i == 0u) {
                    targ_x = ptx;
                    targ_y = pty;
                } else if (i == 1u) {
                    targ_x = (uint8_t)(ptx + dir_dx[pac_dir] * 4);
                    targ_y = (uint8_t)(pty + dir_dy[pac_dir] * 4);
                } else if (i == 2u) {
                    targ_x = (uint8_t)(ptx + dir_dx[pac_dir] * 2);
                    targ_y = (uint8_t)(pty + dir_dy[pac_dir] * 2);
                } else {
                    uint8_t dx = (tx > ptx) ? (uint8_t)(tx - ptx) : (uint8_t)(ptx - tx);
                    uint8_t dy = (ty > pty) ? (uint8_t)(ty - pty) : (uint8_t)(pty - ty);
                    if ((uint8_t)(dx + dy) < 8u) { targ_x = 1u; targ_y = 25u; }
                    else                         { targ_x = ptx; targ_y = pty; }
                }

                gh_dir[i] = choose_ghost_dir(i, tx, ty, targ_x, targ_y, 0u);
            }
            step_entity(&gh_x[i], &gh_y[i], gh_dir[i]);
        }

        /* Collision with PacDude */
        if (gh_state[i] != G_EATEN) {
            uint8_t dx = (pac_x > gh_x[i]) ? (uint8_t)(pac_x - gh_x[i]) : (uint8_t)(gh_x[i] - pac_x);
            uint8_t dy = (pac_y > gh_y[i]) ? (uint8_t)(pac_y - gh_y[i]) : (uint8_t)(gh_y[i] - pac_y);
            if (dx < 6u && dy < 6u) {
                if (gh_state[i] == G_FRIGHT) {
                    gh_state[i] = G_EATEN;
                    if (eat_combo < 3u) ++eat_combo;
                    add_score((uint8_t)(20u << (eat_combo - 1u))); /* 200..1600 */
                } else {
                    die_timer = 45u;
                    return;
                }
            }
        }
    }
}

static void blink_pellets(uint8_t on)
{
    static const uint8_t px_pos[4] = { 1u, 26u, 1u, 26u };
    static const uint8_t py_pos[4] = { 3u, 3u, 22u, 22u };
    uint8_t i;

    for (i = 0u; i < 4u; ++i) {
        if (maze[py_pos[i]][px_pos[i]] == 'o') {
            bg_set_tile(px_pos[i], py_pos[i], on ? BG_PELLET : BG_EMPTY);
        }
    }
}

static void flush_oam(uint8_t frame)
{
    uint8_t i, art, fx, fy, sx, sy, cel;

    TILE_ADDR_STRIDE = 1;
    vram_set_addr(VRAM_SPR_OAM);

    /* Slot 0: PacDude */
    if (!game_over) {
        sx = (uint8_t)(MAZE_X0 * 8u + pac_x - 4u);
        sy = (uint8_t)(MAZE_Y0 * 8u + pac_y - 4u);
        fx = 0u;
        fy = 0u;

        if (die_timer > 0u) {
            art = (die_timer > 30u) ? SPR_PAC_DIE0
                : (die_timer > 15u) ? SPR_PAC_DIE1 : SPR_PAC_DIE2;
        } else {
            cel = (uint8_t)((pac_anim >> 2) & 3u);
            if (cel == 0u) {
                art = SPR_PAC_CLOSED;
            } else if (pac_dir == DIR_LEFT || pac_dir == DIR_RIGHT) {
                art = (cel == 2u) ? SPR_PAC_H2 : SPR_PAC_H1;
                fx  = (pac_dir == DIR_LEFT) ? 1u : 0u;
            } else {
                art = (cel == 2u) ? SPR_PAC_V2 : SPR_PAC_V1;
                fy  = (pac_dir == DIR_UP) ? 1u : 0u;
            }
        }

        TILE_DATA = OAM0_PACK(1u, art);
        TILE_DATA = sx;
        TILE_DATA = sy;
        TILE_DATA = OAM3_PACK(1u, fx, fy, 0u);
    } else {
        TILE_DATA = 0u; TILE_DATA = 0u; TILE_DATA = 0u; TILE_DATA = 0u;
    }

    /* Slots 1..4: Ghosts */
    cel = (uint8_t)((frame >> 3) & 1u);
    for (i = 0u; i < NUM_GHOSTS; ++i) {
        if (!game_over && die_timer == 0u) {
            sx = (uint8_t)(MAZE_X0 * 8u + gh_x[i] - 4u);
            sy = (uint8_t)(MAZE_Y0 * 8u + gh_y[i] - 4u);
            fx = (gh_dir[i] == DIR_LEFT) ? 1u : 0u;

            if (gh_state[i] == G_EATEN) {
                art = SPR_GHOST_EYES;
            } else if (gh_state[i] == G_FRIGHT) {
                if (fright_timer < 60u && (frame & 8u)) {
                    art = (uint8_t)(SPR_GHOST_FLASH + (cel ? 4u : 0u));
                } else {
                    art = (uint8_t)(SPR_GHOST_FRIGHT + (cel ? 4u : 0u));
                }
                fx = 0u;
            } else {
                art = (uint8_t)(SPR_GHOST_BASE + i * 8u + (cel ? 4u : 0u));
            }

            TILE_DATA = OAM0_PACK(1u, art);
            TILE_DATA = sx;
            TILE_DATA = sy;
            TILE_DATA = OAM3_PACK(1u, fx, 0u, 0u);
        } else {
            TILE_DATA = 0u; TILE_DATA = 0u; TILE_DATA = 0u; TILE_DATA = 0u;
        }
    }
}

int main(void)
{
    uint8_t  frame = 0u, ch, i;
    uint16_t prev_pad = 0u, pressed;

    VIDEO_CTRL = 0x00u;
    c_puts("PacDude Tilemode (PAD bank ");
    c_put_hex8(PAD_BANK);
    c_puts(")\nSTART=Pause/Restart, START+SELECT or 'q'=Quit.\n");
    uart_puts("PacDude Tilemode running. Send 'q' or press Start+Select to quit.\r\n");

    controller_init(PAD_BANK);
    controller_poll_update(PAD_BANK);
    prev_pad = pad1_state;

    load_assets();
    reset_game();
    update_hud();
    flush_oam(0u);

    VIDEO_CTRL = 0x01u;

    for (;;) {
        wait_vsync();

        flush_oam(frame);
        if ((frame & 15u) == 0u) blink_pellets((uint8_t)((frame >> 4) & 1u));
        if (hud_dirty) update_hud();

        controller_poll_update(PAD_BANK);
        pressed  = (uint16_t)(pad1_state & (uint16_t)~prev_pad);
        prev_pad = pad1_state;

        /* Quit on UART 'q'/'Q' or NES Start+Select */
        if (UART_STATUS & UART_STATUS_RX_READY) {
            ch = UART_DATA;
            if (ch == 'q' || ch == 'Q') break;
        }
        if ((pad1_state & (NES_BTN_START | NES_BTN_SELECT)) ==
            (NES_BTN_START | NES_BTN_SELECT)) {
            break;
        }

        if (pressed & NES_BTN_START) {
            if (game_over) {
                reset_game();
            } else {
                paused    = (uint8_t)!paused;
                hud_dirty = 1u;
            }
        }

        if (paused || game_over) continue;

        ++frame;

        /* Buffer D-pad direction */
        if (pad1_state & NES_BTN_RIGHT)     pac_want = DIR_RIGHT;
        else if (pad1_state & NES_BTN_LEFT) pac_want = DIR_LEFT;
        else if (pad1_state & NES_BTN_UP)   pac_want = DIR_UP;
        else if (pad1_state & NES_BTN_DOWN) pac_want = DIR_DOWN;

        if (clear_timer > 0u) {
            if (--clear_timer == 0u) {
                ++level;
                load_maze();
                reset_positions();
            }
            continue;
        }

        if (ready_timer > 0u) {
            if (--ready_timer == 0u) hud_dirty = 1u;
            continue;
        }

        if (die_timer > 0u) {
            if (--die_timer == 0u) {
                if (lives > 0u) --lives;
                if (lives == 0u) {
                    game_over = 1u;
                    hud_dirty = 1u;
                } else {
                    reset_positions();
                }
            }
            continue;
        }

        if (fright_timer > 0u) {
            if (--fright_timer == 0u) {
                for (i = 0u; i < NUM_GHOSTS; ++i) {
                    if (gh_state[i] == G_FRIGHT) gh_state[i] = G_NORMAL;
                }
            }
        }

        update_pac();
        if (clear_timer == 0u) {
            update_ghosts(frame);
        }
    }

    VIDEO_CTRL = 0x00u;
    c_puts("Returned to text mode.\n");
    uart_puts("Returned to text mode.\r\n");
    return 0;
}