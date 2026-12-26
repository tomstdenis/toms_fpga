/* main.c - Game Boy Tetris for timmy65 tilemode + NES pad
 *
 * Build with cc65. Override controller bank with -DPAD_BANK=0..3 (default: 3).
 * Controls:
 *   NES Left/Right : Move piece (DAS/ARR)
 *   NES Down       : Soft drop
 *   NES A / B      : Rotate CW / CCW (with wall kicks)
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

/* Muted Game Boy DMG olive palette in RGB332 (rrrgggbb) */
#define GB_DARKEST              0x24u
#define GB_DARK                 0x48u
#define GB_LIGHT                0x6Cu
#define GB_LIGHTEST             0x91u
#define GB_PAPER                GB_LIGHTEST

/* Board dimensions (10x20 visible playfield) */
#define BOARD_W                 10u
#define BOARD_H                 20u
#define BOARD_X0                2u
#define BOARD_Y0                3u

/* BG tile indices */
#define BG_PAPER                0u   /* DMG olive paper */
#define BG_GRID                 1u   /* subtle playfield cell */
#define BG_BORDER_CORNER        2u   /* top-left corner, X/Y flipped for all 4 */
#define BG_BORDER_H             3u
#define BG_BORDER_V             4u
#define BG_BLOCK_BASE           5u   /* 5..11: 7 tetromino block tiles */
#define BG_LOCKED_BASE          12u  /* 12..18: slightly shaded locked blocks */
#define BG_BLACK                19u  /* solid black margin trim */

/* 8x8 sprite art indices (used for active piece, ghost, and next preview) */
#define SPR_MINO_BASE           0u   /* 0..6: active piece mino art */
#define SPR_GHOST_MINO          7u   /* hollow outline for ghost piece */

/* Game states */
#define ST_PLAYING              0u
#define ST_PAUSED               1u
#define ST_GAMEOVER             2u

/* Tetromino IDs */
#define PIECE_I                 0u
#define PIECE_O                 1u
#define PIECE_T                 2u
#define PIECE_S                 3u
#define PIECE_Z                 4u
#define PIECE_J                 5u
#define PIECE_L                 6u

/* Board storage: 0 = empty, 1..7 = piece+1 */
static uint8_t board[BOARD_H][BOARD_W];

/* Active piece state (avoid cur_x/cur_y from timmy65_console.h) */
static uint8_t  piece_type;
static uint8_t  piece_rot;
static int8_t   piece_x;
static int8_t   piece_y;
static uint8_t  next_type;
static uint8_t  bag[7];
static uint8_t  bag_idx;

/* Timing & input repeat */
static uint8_t  state;
static uint8_t  hud_dirty;
static uint8_t  board_dirty;
static uint8_t  drop_cnt;
static uint8_t  lock_delay;
static uint8_t  das_timer;
static uint8_t  arr_timer;
static uint8_t  last_lr;
static uint8_t  rng_state = 0x9Bu;

/* Score & stats */
static uint16_t lines_total;
static uint8_t  level;
static uint8_t  score_dig[6]; /* 6 digits: 000000..999999 */

/* 4x4 rotation masks: pieces[type][rot][row] (bits 3..0 = cols 0..3) */
static const uint8_t pieces[7][4][4] = {
    /* I */
    {
        {0x00, 0x0F, 0x00, 0x00},
        {0x02, 0x02, 0x02, 0x02},
        {0x00, 0x00, 0x0F, 0x00},
        {0x04, 0x04, 0x04, 0x04}
    },
    /* O */
    {
        {0x06, 0x06, 0x00, 0x00},
        {0x06, 0x06, 0x00, 0x00},
        {0x06, 0x06, 0x00, 0x00},
        {0x06, 0x06, 0x00, 0x00}
    },
    /* T */
    {
        {0x02, 0x07, 0x00, 0x00},
        {0x02, 0x06, 0x02, 0x00},
        {0x00, 0x07, 0x02, 0x00},
        {0x02, 0x03, 0x02, 0x00}
    },
    /* S */
    {
        {0x03, 0x06, 0x00, 0x00},
        {0x04, 0x06, 0x02, 0x00},
        {0x00, 0x03, 0x06, 0x00},
        {0x02, 0x03, 0x01, 0x00}
    },
    /* Z */
    {
        {0x06, 0x03, 0x00, 0x00},
        {0x02, 0x06, 0x04, 0x00},
        {0x00, 0x06, 0x03, 0x00},
        {0x01, 0x03, 0x02, 0x00}
    },
    /* J */
    {
        {0x04, 0x07, 0x00, 0x00},
        {0x03, 0x02, 0x02, 0x00},
        {0x00, 0x07, 0x01, 0x00},
        {0x02, 0x02, 0x06, 0x00}
    },
    /* L */
    {
        {0x01, 0x07, 0x00, 0x00},
        {0x02, 0x02, 0x03, 0x00},
        {0x00, 0x07, 0x04, 0x00},
        {0x06, 0x02, 0x02, 0x00}
    }
};

/* Full 8x8 1-bit arcade font: 0..9 (tiles 1..10), A..Z (tiles 11..36) */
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

static void fg_clear_rect(uint8_t col, uint8_t row, uint8_t w, uint8_t h)
{
    uint8_t r, c;
    TILE_ADDR_STRIDE = 1;
    for (r = 0u; r < h; ++r) {
        vram_set_addr((uint16_t)(VRAM_FG_TILE_MAP + ((uint16_t)(row + r) * 33u) + col));
        for (c = 0u; c < w; ++c) TILE_DATA = 0u;
    }
}

static void upload_block_tile(uint16_t vram_addr, uint8_t hi, uint8_t mid, uint8_t lo, uint8_t dark)
{
    uint8_t y, x, c;
    TILE_ADDR_STRIDE = 1;
    vram_set_addr(vram_addr);
    for (y = 0u; y < 8u; ++y) {
        for (x = 0u; x < 8u; ++x) {
            if (y == 0u || x == 0u)      c = hi;
            else if (y == 7u || x == 7u) c = dark;
            else if (x == 6u || y == 6u) c = lo;
            else                         c = mid;
            TILE_DATA = c;
        }
    }
}

static void upload_ghost_tile(uint16_t vram_addr)
{
    uint8_t y, x, edge;
    TILE_ADDR_STRIDE = 1;
    vram_set_addr(vram_addr);
    for (y = 0u; y < 8u; ++y) {
        for (x = 0u; x < 8u; ++x) {
            edge = (y == 0u || y == 7u || x == 0u || x == 7u);
            if (edge && ((x + y) & 1u) == 0u) TILE_DATA = GB_DARK;
            else                               TILE_DATA = TRANSPARENT_PIXEL;
        }
    }
}

static void load_assets(void)
{
    /* Per-piece DMG shade triples: {hi, mid, lo} */
    static const uint8_t shade[7][3] = {
        { GB_LIGHTEST, GB_LIGHT,    GB_DARK     }, /* I */
        { GB_LIGHTEST, GB_LIGHTEST, GB_LIGHT    }, /* O */
        { GB_LIGHT,    GB_DARK,     GB_DARKEST  }, /* T */
        { GB_LIGHT,    GB_LIGHT,    GB_DARK     }, /* S */
        { GB_DARK,     GB_DARKEST,  GB_DARKEST  }, /* Z */
        { GB_LIGHTEST, GB_DARK,     GB_DARKEST  }, /* J */
        { GB_LIGHT,    GB_LIGHT,    GB_DARKEST  }  /* L */
    };
    uint16_t i;
    uint8_t t, y, x, bits, c;

    TILE_ADDR_STRIDE = 1;
    vram_set_addr(0x0000u);
    for (i = 0u; i < VRAM_SIZE; ++i) TILE_DATA = 0x00u;

    /* BG 0: paper */
    vram_set_addr(VRAM_BG_TILE_ART);
    for (i = 0u; i < 64u; ++i) TILE_DATA = GB_PAPER;

    /* BG 1: subtle DMG playfield grid */
    vram_set_addr(VRAM_BG_TILE_ART + 64u);
    for (y = 0u; y < 8u; ++y)
        for (x = 0u; x < 8u; ++x)
            TILE_DATA = (x == 0u || y == 0u) ? GB_LIGHT : GB_PAPER;

    /* BG 2: rounded top-left corner (flipped via TILE_PACK for all 4 corners) */
    vram_set_addr(VRAM_BG_TILE_ART + 2u * 64u);
    for (y = 0u; y < 8u; ++y) {
        for (x = 0u; x < 8u; ++x) {
            if (x == 0u && y == 0u)          c = GB_PAPER;
            else if (x < 2u || y < 2u)       c = GB_DARKEST;
            else if (x > 5u && y > 5u)       c = GB_DARKEST;
            else                             c = GB_DARK;
            TILE_DATA = c;
        }
    }

    /* BG 3: horizontal border */
    vram_set_addr(VRAM_BG_TILE_ART + 3u * 64u);
    for (y = 0u; y < 8u; ++y)
        for (x = 0u; x < 8u; ++x)
            TILE_DATA = (y < 2u || y > 5u) ? GB_DARKEST : GB_DARK;

    /* BG 4: vertical border */
    vram_set_addr(VRAM_BG_TILE_ART + 4u * 64u);
    for (y = 0u; y < 8u; ++y)
        for (x = 0u; x < 8u; ++x)
            TILE_DATA = (x < 2u || x > 5u) ? GB_DARKEST : GB_DARK;

    /* BG 5..11 active block art, BG 12..18 locked block art, SPR 0..6 sprite minos */
    for (t = 0u; t < 7u; ++t) {
        upload_block_tile((uint16_t)(VRAM_BG_TILE_ART + (uint16_t)(BG_BLOCK_BASE + t) * 64u),
                          shade[t][0], shade[t][1], shade[t][2], GB_DARKEST);
        upload_block_tile((uint16_t)(VRAM_BG_TILE_ART + (uint16_t)(BG_LOCKED_BASE + t) * 64u),
                          shade[t][1], shade[t][2], GB_DARKEST, GB_DARKEST);
        upload_block_tile((uint16_t)(VRAM_SPR_ART + (uint16_t)(SPR_MINO_BASE + t) * 64u),
                          shade[t][0], shade[t][1], shade[t][2], GB_DARKEST);
    }
    upload_ghost_tile((uint16_t)(VRAM_SPR_ART + (uint16_t)SPR_GHOST_MINO * 64u));

    /* BG 19: solid black for trimming right/bottom margins */
    vram_set_addr((uint16_t)(VRAM_BG_TILE_ART + (uint16_t)BG_BLACK * 64u));
    for (i = 0u; i < 64u; ++i) TILE_DATA = 0x00u;

    /* FG 0: transparent, FG 1..36: DMG dark-olive arcade font */
    vram_set_addr(VRAM_FG_TILE_ART);
    for (i = 0u; i < 64u; ++i) TILE_DATA = TRANSPARENT_PIXEL;
    for (t = 0u; t < 36u; ++t) {
        vram_set_addr((uint16_t)(VRAM_FG_TILE_ART + ((uint16_t)(t + 1u) << 6)));
        for (y = 0u; y < 8u; ++y) {
            bits = hud_font[t][y];
            for (x = 0u; x < 8u; ++x) {
                TILE_DATA = (bits & 0x80u) ? GB_DARKEST : TRANSPARENT_PIXEL;
                bits = (uint8_t)(bits << 1);
            }
        }
    }

    vram_poke(VRAM_BG_DEF_COLOR, GB_PAPER);
    vram_poke(VRAM_FG_DEF_COLOR, 0x00u);
    vram_poke(VRAM_LAYER_CTRL,   LAYER_ALL_EN);
}

static void draw_box(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1)
{
    uint8_t x, y;

    vram_poke((uint16_t)(VRAM_BG_TILE_MAP + (uint16_t)y0 * 33u + x0), TILE_PACK(BG_BORDER_CORNER, 0u, 0u));
    vram_poke((uint16_t)(VRAM_BG_TILE_MAP + (uint16_t)y0 * 33u + x1), TILE_PACK(BG_BORDER_CORNER, 1u, 0u));
    vram_poke((uint16_t)(VRAM_BG_TILE_MAP + (uint16_t)y1 * 33u + x0), TILE_PACK(BG_BORDER_CORNER, 0u, 1u));
    vram_poke((uint16_t)(VRAM_BG_TILE_MAP + (uint16_t)y1 * 33u + x1), TILE_PACK(BG_BORDER_CORNER, 1u, 1u));

    TILE_ADDR_STRIDE = 1;
    vram_set_addr((uint16_t)(VRAM_BG_TILE_MAP + (uint16_t)y0 * 33u + x0 + 1u));
    for (x = (uint8_t)(x0 + 1u); x < x1; ++x) TILE_DATA = BG_BORDER_H;

    vram_set_addr((uint16_t)(VRAM_BG_TILE_MAP + (uint16_t)y1 * 33u + x0 + 1u));
    for (x = (uint8_t)(x0 + 1u); x < x1; ++x) TILE_DATA = BG_BORDER_H;

    for (y = (uint8_t)(y0 + 1u); y < y1; ++y) {
        vram_poke((uint16_t)(VRAM_BG_TILE_MAP + (uint16_t)y * 33u + x0), BG_BORDER_V);
        vram_poke((uint16_t)(VRAM_BG_TILE_MAP + (uint16_t)y * 33u + x1), BG_BORDER_V);
    }
}

static void draw_frame_bg(void)
{
    uint8_t x, y;

    TILE_ADDR_STRIDE = 1;
    vram_set_addr(VRAM_BG_TILE_MAP);
    for (y = 0u; y < 29u; ++y) {
        for (x = 0u; x < 33u; ++x) {
            if (x >= BOARD_X0 && x < BOARD_X0 + BOARD_W &&
                y >= BOARD_Y0 && y < BOARD_Y0 + BOARD_H) {
                TILE_DATA = BG_GRID;
            } else if (x >= 22u || y >= 25u) {
                TILE_DATA = BG_BLACK;
            } else {
                TILE_DATA = BG_PAPER;
            }
        }
    }

    draw_box(BOARD_X0 - 1u, BOARD_Y0 - 1u, BOARD_X0 + BOARD_W, BOARD_Y0 + BOARD_H);
    draw_box(15u, 3u, 20u, 8u); /* 6x6 NEXT box (interior 4x4: x=16..19, y=4..7) */
}

static void refill_bag(void)
{
    uint8_t i, j, tmp;
    for (i = 0u; i < 7u; ++i) bag[i] = i;
    for (i = 6u; i > 0u; --i) {
        j = (uint8_t)(rng_next() % (i + 1u));
        tmp = bag[i];
        bag[i] = bag[j];
        bag[j] = tmp;
    }
    bag_idx = 0u;
}

static uint8_t draw_from_bag(void)
{
    if (bag_idx >= 7u) refill_bag();
    return bag[bag_idx++];
}

static uint8_t collides(uint8_t type, uint8_t rot, int8_t px, int8_t py)
{
    uint8_t r, c, mask;
    int16_t bx, by;

    for (r = 0u; r < 4u; ++r) {
        mask = pieces[type][rot][r];
        if (!mask) continue;
        for (c = 0u; c < 4u; ++c) {
            if (!(mask & (uint8_t)(0x08u >> c))) continue;
            bx = (int16_t)px + (int16_t)c;
            by = (int16_t)py + (int16_t)r;
            if (bx < 0 || bx >= (int16_t)BOARD_W || by >= (int16_t)BOARD_H) return 1u;
            if (by >= 0 && board[by][bx] != 0u) return 1u;
        }
    }
    return 0u;
}

static void add_score(uint16_t pts)
{
    int8_t i;
    uint16_t carry = pts;
    for (i = 5; i >= 0 && carry > 0u; --i) {
        uint16_t sum = (uint16_t)score_dig[i] + (carry % 10u);
        carry /= 10u;
        if (sum >= 10u) {
            sum -= 10u;
            ++carry;
        }
        score_dig[i] = (uint8_t)sum;
    }
    hud_dirty = 1u;
}

static void spawn_piece(void)
{
    piece_type = next_type;
    next_type  = draw_from_bag();
    piece_rot  = 0u;
    piece_x    = 3;
    piece_y    = -1;
    drop_cnt   = 0u;
    lock_delay = 0u;
    hud_dirty  = 1u;

    if (collides(piece_type, piece_rot, piece_x, piece_y)) {
        state     = ST_GAMEOVER;
        hud_dirty = 1u;
    }
}

static void clear_lines_and_lock(void)
{
    uint8_t r, c, mask, cleared = 0u;
    int8_t dst, src;

    for (r = 0u; r < 4u; ++r) {
        mask = pieces[piece_type][piece_rot][r];
        for (c = 0u; c < 4u; ++c) {
            if (mask & (uint8_t)(0x08u >> c)) {
                int8_t bx = (int8_t)(piece_x + (int8_t)c);
                int8_t by = (int8_t)(piece_y + (int8_t)r);
                if (bx >= 0 && bx < (int8_t)BOARD_W && by >= 0 && by < (int8_t)BOARD_H) {
                    board[by][bx] = (uint8_t)(piece_type + 1u);
                }
            }
        }
    }

    dst = (int8_t)BOARD_H - 1;
    for (src = (int8_t)BOARD_H - 1; src >= 0; --src) {
        uint8_t full = 1u;
        for (c = 0u; c < BOARD_W; ++c) {
            if (board[src][c] == 0u) { full = 0u; break; }
        }
        if (full) {
            ++cleared;
        } else {
            if (dst != src) {
                for (c = 0u; c < BOARD_W; ++c) board[dst][c] = board[src][c];
            }
            --dst;
        }
    }
    while (dst >= 0) {
        for (c = 0u; c < BOARD_W; ++c) board[dst][c] = 0u;
        --dst;
    }

    if (cleared > 0u) {
        static const uint16_t line_pts[4] = { 40u, 100u, 300u, 1200u };
        add_score((uint16_t)(line_pts[cleared - 1u] * (uint16_t)level));
        lines_total = (uint16_t)(lines_total + cleared);
        level = (uint8_t)(1u + (lines_total / 10u));
        if (level > 20u) level = 20u;
    }

    board_dirty = 1u;
    spawn_piece();
}

static void reset_game(void)
{
    uint8_t r, c;
    for (r = 0u; r < BOARD_H; ++r)
        for (c = 0u; c < BOARD_W; ++c)
            board[r][c] = 0u;
    for (r = 0u; r < 6u; ++r) score_dig[r] = 0u;

    lines_total = 0u;
    level       = 1u;
    state       = ST_PLAYING;
    last_lr     = 0u;
    das_timer   = 0u;
    arr_timer   = 0u;

    refill_bag();
    next_type = draw_from_bag();
    draw_frame_bg();
    spawn_piece();
    board_dirty = 1u;
    hud_dirty   = 1u;
}

static void flush_board(void)
{
    uint8_t r, c, v;
    TILE_ADDR_STRIDE = 1;
    for (r = 0u; r < BOARD_H; ++r) {
        vram_set_addr((uint16_t)(VRAM_BG_TILE_MAP + (uint16_t)(BOARD_Y0 + r) * 33u + BOARD_X0));
        for (c = 0u; c < BOARD_W; ++c) {
            v = board[r][c];
            TILE_DATA = v ? (uint8_t)(BG_LOCKED_BASE + (v - 1u)) : BG_GRID;
        }
    }
    board_dirty = 0u;
}

static void update_hud(void)
{
    char buf[7];
    uint8_t i;

    fg_clear_rect(14u, 0u, 18u, 25u);
    fg_clear_rect(BOARD_X0, 11u, BOARD_W, 3u);

    fg_puts(16u, 2u, "NEXT");

    fg_puts(15u, 10u, "SCORE");
    for (i = 0u; i < 6u; ++i) buf[i] = (char)('0' + score_dig[i]);
    buf[6] = '\0';
    fg_puts(15u, 11u, buf);

    fg_puts(15u, 13u, "LINES");
    buf[0] = (char)('0' + ((lines_total / 100u) % 10u));
    buf[1] = (char)('0' + ((lines_total / 10u) % 10u));
    buf[2] = (char)('0' + (lines_total % 10u));
    buf[3] = '\0';
    fg_puts(15u, 14u, buf);

    fg_puts(15u, 16u, "LEVEL");
    buf[0] = (char)('0' + ((level / 10u) % 10u));
    buf[1] = (char)('0' + (level % 10u));
    buf[2] = '\0';
    fg_puts(15u, 17u, buf);

    if (state == ST_PAUSED) {
        fg_puts(4u, 12u, "PAUSED");
    } else if (state == ST_GAMEOVER) {
        fg_puts(3u, 11u, "GAME OVER");
        fg_puts(3u, 13u, "START:NEW");
    }

    hud_dirty = 0u;
}

static void flush_oam(void)
{
    uint8_t slot = 0u, r, c, mask, nx, ny;
    int8_t gy;

    TILE_ADDR_STRIDE = 1;
    vram_set_addr(VRAM_SPR_OAM);

    if (state == ST_PLAYING) {
        /* Ghost piece */
        gy = piece_y;
        while (!collides(piece_type, piece_rot, piece_x, (int8_t)(gy + 1))) ++gy;
        for (r = 0u; r < 4u; ++r) {
            mask = pieces[piece_type][piece_rot][r];
            for (c = 0u; c < 4u; ++c) {
                if (!(mask & (uint8_t)(0x08u >> c))) continue;
                if (gy + (int8_t)r < 0) continue;
                TILE_DATA = OAM0_PACK(1u, SPR_GHOST_MINO);
                TILE_DATA = (uint8_t)((BOARD_X0 + (uint8_t)(piece_x + (int8_t)c)) * 8u);
                TILE_DATA = (uint8_t)((BOARD_Y0 + (uint8_t)(gy + (int8_t)r)) * 8u);
                TILE_DATA = OAM3_PACK(0u, 0u, 0u, 0u);
                ++slot;
            }
        }

        /* Active piece */
        for (r = 0u; r < 4u; ++r) {
            mask = pieces[piece_type][piece_rot][r];
            for (c = 0u; c < 4u; ++c) {
                if (!(mask & (uint8_t)(0x08u >> c))) continue;
                if (piece_y + (int8_t)r < 0) continue;
                TILE_DATA = OAM0_PACK(1u, (uint8_t)(SPR_MINO_BASE + piece_type));
                TILE_DATA = (uint8_t)((BOARD_X0 + (uint8_t)(piece_x + (int8_t)c)) * 8u);
                TILE_DATA = (uint8_t)((BOARD_Y0 + (uint8_t)(piece_y + (int8_t)r)) * 8u);
                TILE_DATA = OAM3_PACK(0u, 0u, 0u, 1u);
                ++slot;
            }
        }
    }

    /* NEXT piece centered to the pixel inside x=16..19 (128..160), y=4..7 (32..64) */
    if (next_type == PIECE_I) {
        nx = 128u; ny = 36u;
    } else if (next_type == PIECE_O) {
        nx = 128u; ny = 40u;
    } else {
        nx = 124u; ny = 40u;
    }
    for (r = 0u; r < 4u; ++r) {
        mask = pieces[next_type][0][r];
        for (c = 0u; c < 4u; ++c) {
            if (!(mask & (uint8_t)(0x08u >> c))) continue;
            TILE_DATA = OAM0_PACK(1u, (uint8_t)(SPR_MINO_BASE + next_type));
            TILE_DATA = (uint8_t)(nx + c * 8u);
            TILE_DATA = (uint8_t)(ny + r * 8u);
            TILE_DATA = OAM3_PACK(0u, 0u, 0u, 1u);
            ++slot;
        }
    }

    while (slot < 16u) {
        TILE_DATA = 0u; TILE_DATA = 0u; TILE_DATA = 0u; TILE_DATA = 0u;
        ++slot;
    }
}

static void try_rotate(int8_t delta)
{
    static const int8_t kicks[3] = { 0, -1, 1 };
    uint8_t nrot = (uint8_t)((piece_rot + (delta > 0 ? 1u : 3u)) & 3u);
    uint8_t k;
    for (k = 0u; k < 3u; ++k) {
        if (!collides(piece_type, nrot, (int8_t)(piece_x + kicks[k]), piece_y)) {
            piece_x = (int8_t)(piece_x + kicks[k]);
            piece_rot = nrot;
            return;
        }
    }
}

static uint8_t gravity_frames(void)
{
    if (level >= 15u) return 2u;
    return (uint8_t)(32u - (level * 2u));
}

int main(void)
{
    uint8_t  ch, lr, grav;
    uint16_t prev_pad = 0u, pressed;

    VIDEO_CTRL = 0x00u;
    c_puts("GB Tetris Tilemode (PAD bank ");
    c_put_hex8(PAD_BANK);
    c_puts(")\nSTART=Pause/Restart, START+SELECT or 'q'=Quit.\n");
    uart_puts("GB Tetris Tilemode running. Send 'q' or press Start+Select to quit.\r\n");

    controller_init(PAD_BANK);
    controller_poll_update(PAD_BANK);
    prev_pad = pad1_state;

    load_assets();
    reset_game();
    flush_board();
    update_hud();
    flush_oam();

    VIDEO_CTRL = 0x01u;

    for (;;) {
        wait_vsync();

        flush_oam();
        if (board_dirty) flush_board();
        if (hud_dirty)   update_hud();

        controller_poll_update(PAD_BANK);
        pressed  = (uint16_t)(pad1_state & (uint16_t)~prev_pad);
        prev_pad = pad1_state;

        if (UART_STATUS & UART_STATUS_RX_READY) {
            ch = UART_DATA;
            if (ch == 'q' || ch == 'Q') break;
        }
        if ((pad1_state & (NES_BTN_START | NES_BTN_SELECT)) ==
            (NES_BTN_START | NES_BTN_SELECT)) {
            break;
        }

        if (pressed & NES_BTN_START) {
            if (state == ST_GAMEOVER) {
                reset_game();
            } else {
                state     = (state == ST_PAUSED) ? ST_PLAYING : ST_PAUSED;
                hud_dirty = 1u;
            }
        }

        if (state != ST_PLAYING) continue;

        /* Rotation */
        if (pressed & NES_BTN_A) try_rotate(1);
        if (pressed & NES_BTN_B) try_rotate(-1);

        /* Horizontal DAS/ARR */
        lr = 0u;
        if (pad1_state & NES_BTN_LEFT)  lr = 1u;
        if (pad1_state & NES_BTN_RIGHT) lr = 2u;

        if (lr != last_lr) {
            last_lr   = lr;
            das_timer = 12u;
            arr_timer = 0u;
            if (lr == 1u && !collides(piece_type, piece_rot, (int8_t)(piece_x - 1), piece_y)) --piece_x;
            if (lr == 2u && !collides(piece_type, piece_rot, (int8_t)(piece_x + 1), piece_y)) ++piece_x;
        } else if (lr != 0u) {
            if (das_timer > 0u) {
                --das_timer;
            } else if (arr_timer == 0u) {
                arr_timer = 3u;
                if (lr == 1u && !collides(piece_type, piece_rot, (int8_t)(piece_x - 1), piece_y)) --piece_x;
                if (lr == 2u && !collides(piece_type, piece_rot, (int8_t)(piece_x + 1), piece_y)) ++piece_x;
            } else {
                --arr_timer;
            }
        }

        /* Gravity & soft drop */
        if (collides(piece_type, piece_rot, piece_x, (int8_t)(piece_y + 1))) {
            if ((pad1_state & NES_BTN_DOWN) || ++lock_delay >= 15u) {
                clear_lines_and_lock();
            }
        } else {
            lock_delay = 0u;
            grav = (pad1_state & NES_BTN_DOWN) ? 2u : gravity_frames();
            if (++drop_cnt >= grav) {
                drop_cnt = 0u;
                ++piece_y;
                if (pad1_state & NES_BTN_DOWN) add_score(1u);
            }
        }
    }

    VIDEO_CTRL = 0x00u;
    c_puts("Returned to text mode.\n");
    uart_puts("Returned to text mode.\r\n");
    return 0;
}