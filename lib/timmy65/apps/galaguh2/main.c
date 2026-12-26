/* main.c - Galaga clone for timmy65 tilemode + NES pad
 *
 * Build with cc65. Override controller bank with -DPAD_BANK=0..3 (default: 3).
 * Controls:
 *   NES Left/Right : Move ship
 *   NES A / B      : Fire
 *   NES Start      : Pause / Unpause (or Restart on Game Over)
 *   Start + Select : Quit to text mode
 *   UART 'q' / 'Q' : Quit to text mode
 */

#include <stdint.h>
#include "timmy65.h"

#ifndef PAD_BANK
#define PAD_BANK                3u
#endif

#define VRAM_SIZE               20480u
#define TRANSPARENT_PIXEL       0xE3u

/* Fallback macros if not yet in timmy65_regs.h */
#ifndef OAM0_PACK
#define OAM0_PACK(en, idx)      ((uint8_t)((((en) ? 1u : 0u) << 7) | ((uint8_t)(idx) & 0x7Fu)))
#endif
#ifndef OAM3_PACK
#define OAM3_PACK(s16, fx, fy, l2) \
    ((uint8_t)((((s16) ? 1u : 0u) << 0) | (((fx) ? 1u : 0u) << 1) | \
               (((fy)  ? 1u : 0u) << 2) | (((l2) ? 1u : 0u) << 5)))
#endif
#ifndef FINE_SCROLL_PACK
#define FINE_SCROLL_PACK(x, y)  ((uint8_t)((((uint8_t)(y) & 0x07u) << 3) | ((uint8_t)(x) & 0x07u)))
#endif
#ifndef LAYER_ALL_EN
#define LAYER_ALL_EN            0x0Fu
#endif

/* Sprite art indices (64-byte aligned in 0x3000..0x4FFF) */
#define SPR_ART_PLAYER          0u   /* 16x16 */
#define SPR_ART_BEE_0           4u   /* 16x16 */
#define SPR_ART_BEE_1           8u   /* 16x16 */
#define SPR_ART_BOSS_0          12u  /* 16x16 */
#define SPR_ART_BOSS_1          16u  /* 16x16 */
#define SPR_ART_EXPL_0          20u  /* 16x16 */
#define SPR_ART_EXPL_1          24u  /* 16x16 */
#define SPR_ART_PBULLET         28u  /* 8x8   */
#define SPR_ART_EBULLET         29u  /* 8x8   */

/* Game limits (35 of 64 OAM slots used) */
#define MAX_PBULLETS            4u
#define MAX_ENEMIES             18u  /* 3 rows x 6 cols */
#define MAX_EBULLETS            6u
#define MAX_EXPL                6u

#define EN_DEAD                 0u
#define EN_FORM                 1u
#define EN_WINDUP               2u
#define EN_DIVE                 3u

typedef struct {
    uint8_t active;
    uint8_t x;
    uint8_t y;
} Bullet;

typedef struct {
    uint8_t active;
    uint8_t x;
    uint8_t y;
    int8_t  vx;
} EBullet;

typedef struct {
    uint8_t state;
    uint8_t type;    /* 0 = bee (1 HP), 1 = boss (2 HP) */
    uint8_t hp;
    uint8_t col;
    uint8_t row;
    uint8_t x;
    uint8_t y;
    int8_t  vx;
    uint8_t fired;
    uint8_t timer;
} Enemy;

typedef struct {
    uint8_t timer;
    uint8_t x;
    uint8_t y;
} Explosion;

/* Static game state */
static Bullet    pbullets[MAX_PBULLETS];
static EBullet   ebullets[MAX_EBULLETS];
static Enemy     enemies[MAX_ENEMIES];
static Explosion expls[MAX_EXPL];

static uint8_t px;
static uint8_t py;
static uint8_t lives;
static uint8_t wave;
static uint8_t invuln;
static uint8_t fire_cd;
static uint8_t paused;
static uint8_t game_over;
static uint8_t hud_dirty;
static uint8_t score_dig[5];

static uint8_t form_x;
static int8_t  form_dir;
static uint8_t dive_cd;
static uint8_t rng_state = 0xA7u;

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

/* 16x16 sprite art */
static const char * const art_player[16] = {
    ".......33.......",
    ".......33.......",
    "......3113......",
    "......3113......",
    ".....112211.....",
    ".....112211.....",
    "....11133111....",
    "...2111331112...",
    "..221111111122..",
    ".22111122111122.",
    ".11111222211111.",
    ".111.112211.111.",
    ".11..11..11..11.",
    ".2...11..11...2.",
    ".....2....2.....",
    "................"
};

static const char * const art_bee_0[16] = {
    "....2......2....",
    ".....2....2.....",
    "....11111111....",
    "...1131111311...",
    "..111111111111..",
    ".22112222221122.",
    "2221111111111222",
    "22.1122222211.22",
    "...1111111111...",
    "....11222211....",
    "....11111111....",
    ".....11..11.....",
    "....21....12....",
    "...2........2...",
    "................",
    "................"
};

static const char * const art_bee_1[16] = {
    "...2........2...",
    "....2......2....",
    "....11111111....",
    "...1131111311...",
    "..111111111111..",
    "...1122222211...",
    "..211111111112..",
    ".22112222221122.",
    ".22111111111122.",
    "..2.11222211.2..",
    "....11111111....",
    "....11....11....",
    ".....2....2.....",
    "................",
    "................",
    "................"
};

static const char * const art_boss_0[16] = {
    "..2..........2..",
    "...2..3333..2...",
    "....33111133....",
    "...1111111111...",
    "..112211112211..",
    ".11122133122111.",
    ".11111133111111.",
    "2211111111111122",
    "2211221111221122",
    ".2.1122222211.2.",
    "...1111111111...",
    "....11.22.11....",
    "...11..22..11...",
    "..22........22..",
    "................",
    "................"
};

static const char * const art_boss_1[16] = {
    "...2........2...",
    "....2.3333.2....",
    "....33111133....",
    "...1111111111...",
    "..112213312211..",
    "..112213312211..",
    ".21111111111112.",
    ".21111122111112.",
    ".22122111122122.",
    "..211222222112..",
    "...1111111111...",
    "...11..22..11...",
    "....22.22.22....",
    "................",
    "................",
    "................"
};

static const char * const art_expl_0[16] = {
    "................",
    "................",
    ".......2........",
    "....2..3..2.....",
    ".....23132......",
    "....2311132.....",
    "..23111311132...",
    "....2311132.....",
    ".....23132......",
    "....2..3..2.....",
    ".......2........",
    "................",
    "................",
    "................",
    "................",
    "................"
};

static const char * const art_expl_1[16] = {
    ".......2........",
    "..2....2....2...",
    "...2..232..2....",
    "....2231322.....",
    "..22311111322...",
    "...231131132....",
    "222311333113222.",
    "...231131132....",
    "..22311111322...",
    "....2231322.....",
    "...2..232..2....",
    "..2....2....2...",
    ".......2........",
    "................",
    "................",
    "................"
};

static uint8_t rng_next(void)
{
    uint8_t b = (uint8_t)((rng_state >> 7) & 1u);
    rng_state = (uint8_t)(rng_state << 1);
    if (b) {
        rng_state ^= 0x1Du;
    }
    return rng_state;
}

static void uart_puts(const char *s)
{
    while (*s) {
        uart_putc_blocking(*s++);
    }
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
    while (*s) {
        TILE_DATA = char_to_tile(*s++);
    }
}

static void fg_clear_row(uint8_t row)
{
    uint8_t x;
    TILE_ADDR_STRIDE = 1;
    vram_set_addr((uint16_t)(VRAM_FG_TILE_MAP + ((uint16_t)row * 33u)));
    for (x = 0u; x < 33u; ++x) {
        TILE_DATA = 0u;
    }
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

static void upload_16x16_sprite(uint8_t spr_idx, const char * const *rows,
                                uint8_t c1, uint8_t c2, uint8_t c3)
{
    uint8_t y, x;
    uint16_t addr = (uint16_t)(VRAM_SPR_ART + ((uint16_t)spr_idx << 6));

    TILE_ADDR_STRIDE = 1;
    vram_set_addr(addr);
    for (y = 0u; y < 16u; ++y) {
        for (x = 0u; x < 16u; ++x) {
            char ch = rows[y][x];
            if (ch == '1')      TILE_DATA = c1;
            else if (ch == '2') TILE_DATA = c2;
            else if (ch == '3') TILE_DATA = c3;
            else                TILE_DATA = TRANSPARENT_PIXEL;
        }
    }
}

static void bg_plot_2x2(uint16_t tile_base, uint8_t x, uint8_t y, uint8_t color)
{
    uint16_t row0 = (uint16_t)(tile_base + ((uint16_t)y << 3) + x);
    vram_poke(row0, color);
    if (x < 7u) vram_poke((uint16_t)(row0 + 1u), color);
    if (y < 7u) vram_poke((uint16_t)(row0 + 8u), color);
    if (x < 7u && y < 7u) vram_poke((uint16_t)(row0 + 9u), color);
}

static void load_assets(void)
{
    uint16_t i;
    uint8_t t, y, x, bits;

    /* Clear 20KB VRAM */
    TILE_ADDR_STRIDE = 1;
    vram_set_addr(0x0000u);
    for (i = 0u; i < VRAM_SIZE; ++i) {
        TILE_DATA = 0x00u;
    }

    /* --- BG Tiles 1..3: 2x2 star clusters so motion stays crisp/bright --- */
    bg_plot_2x2(VRAM_BG_TILE_ART + 64u,  2u, 2u, 0xFFu); /* bright white */
    bg_plot_2x2(VRAM_BG_TILE_ART + 128u, 5u, 4u, 0x1Fu); /* bright cyan */
    bg_plot_2x2(VRAM_BG_TILE_ART + 192u, 3u, 6u, 0xFCu); /* bright yellow */

    /* --- BG Tilemap (33 x 29): sparse starfield --- */
    vram_set_addr(VRAM_BG_TILE_MAP);
    for (i = 0u; i < (33u * 29u); ++i) {
        uint8_t r = rng_next();
        if (r < 9u)       TILE_DATA = 1u;
        else if (r < 17u) TILE_DATA = 2u;
        else if (r < 25u) TILE_DATA = 3u;
        else              TILE_DATA = 0u;
    }

    /* --- FG Tile 0: transparent --- */
    vram_set_addr(VRAM_FG_TILE_ART);
    for (i = 0u; i < 64u; ++i) {
        TILE_DATA = TRANSPARENT_PIXEL;
    }

    /* --- FG Tiles 1..36: full 0-9 / A-Z font --- */
    for (t = 0u; t < 36u; ++t) {
        vram_set_addr((uint16_t)(VRAM_FG_TILE_ART + ((uint16_t)(t + 1u) << 6)));
        for (y = 0u; y < 8u; ++y) {
            bits = hud_font[t][y];
            for (x = 0u; x < 8u; ++x) {
                TILE_DATA = (bits & 0x80u) ? 0xFFu : TRANSPARENT_PIXEL;
                bits = (uint8_t)(bits << 1);
            }
        }
    }

    /* --- Sprite Art --- */
    upload_16x16_sprite(SPR_ART_PLAYER, art_player, 0xFFu, 0xE0u, 0x1Fu);
    upload_16x16_sprite(SPR_ART_BEE_0,  art_bee_0,  0xFCu, 0xE0u, 0xFFu);
    upload_16x16_sprite(SPR_ART_BEE_1,  art_bee_1,  0xFCu, 0xE0u, 0xFFu);
    upload_16x16_sprite(SPR_ART_BOSS_0, art_boss_0, 0x1Fu, 0xE7u, 0xFFu);
    upload_16x16_sprite(SPR_ART_BOSS_1, art_boss_1, 0x1Fu, 0xE7u, 0xFFu);
    upload_16x16_sprite(SPR_ART_EXPL_0, art_expl_0, 0xFFu, 0xE0u, 0xFCu);
    upload_16x16_sprite(SPR_ART_EXPL_1, art_expl_1, 0xFFu, 0xE0u, 0xFCu);

    /* 8x8 Player laser */
    vram_set_addr((uint16_t)(VRAM_SPR_ART + ((uint16_t)SPR_ART_PBULLET << 6)));
    for (y = 0u; y < 8u; ++y) {
        for (x = 0u; x < 8u; ++x) {
            if (x == 3u || x == 4u) {
                TILE_DATA = (y < 2u) ? 0xFFu : 0x1Fu;
            } else {
                TILE_DATA = TRANSPARENT_PIXEL;
            }
        }
    }

    /* 8x8 Enemy bullet */
    vram_set_addr((uint16_t)(VRAM_SPR_ART + ((uint16_t)SPR_ART_EBULLET << 6)));
    for (y = 0u; y < 8u; ++y) {
        for (x = 0u; x < 8u; ++x) {
            if (x >= 2u && x <= 5u && y >= 2u && y <= 5u) {
                TILE_DATA = ((x == 3u || x == 4u) && (y == 3u || y == 4u)) ? 0xFCu : 0xE0u;
            } else {
                TILE_DATA = TRANSPARENT_PIXEL;
            }
        }
    }

    vram_poke(VRAM_BG_DEF_COLOR, 0x00u);
    vram_poke(VRAM_FG_DEF_COLOR, 0x00u);
    vram_poke(VRAM_LAYER_CTRL,   LAYER_ALL_EN);
}

static void update_hud(void)
{
    char buf[8];
    uint8_t i;

    fg_puts(1u, 0u, "SCORE ");
    for (i = 0u; i < 5u; ++i) {
        buf[i] = (char)('0' + score_dig[i]);
    }
    buf[5] = '\0';
    fg_puts(7u, 0u, buf);

    fg_puts(14u, 0u, "WAVE ");
    buf[0] = (char)('0' + ((wave / 10u) % 10u));
    buf[1] = (char)('0' + (wave % 10u));
    buf[2] = '\0';
    fg_puts(19u, 0u, buf);

    fg_puts(23u, 0u, "LIVES ");
    buf[0] = (char)('0' + (lives % 10u));
    buf[1] = '\0';
    fg_puts(29u, 0u, buf);

    fg_clear_row(12u);
    fg_clear_row(14u);
    if (game_over) {
        fg_puts(11u, 12u, "GAME OVER");
        fg_puts(10u, 14u, "PRESS START");
    } else if (paused) {
        fg_puts(13u, 12u, "PAUSED");
        fg_puts(10u, 14u, "PRESS START");
    }

    hud_dirty = 0u;
}

static void spawn_wave(void)
{
    uint8_t r, c, idx = 0u;

    form_x   = 28u;
    form_dir = 1;
    dive_cd  = 110u; /* breather before first attacker */

    for (r = 0u; r < 3u; ++r) {
        for (c = 0u; c < 6u; ++c) {
            enemies[idx].state = EN_FORM;
            enemies[idx].type  = (r == 0u) ? 1u : 0u;
            enemies[idx].hp    = (r == 0u) ? 2u : 1u;
            enemies[idx].col   = c;
            enemies[idx].row   = r;
            enemies[idx].x     = (uint8_t)(form_x + (uint8_t)(c * 28u));
            enemies[idx].y     = (uint8_t)(24u + (uint8_t)(r * 22u));
            enemies[idx].vx    = 0;
            enemies[idx].fired = 0u;
            enemies[idx].timer = 0u;
            ++idx;
        }
    }
}

static void reset_game(void)
{
    uint8_t i;

    px        = 120u;
    py        = 196u;
    lives     = 3u;
    wave      = 1u;
    invuln    = 60u;
    fire_cd   = 0u;
    paused    = 0u;
    game_over = 0u;

    for (i = 0u; i < 5u; ++i)           score_dig[i] = 0u;
    for (i = 0u; i < MAX_PBULLETS; ++i) pbullets[i].active = 0u;
    for (i = 0u; i < MAX_EBULLETS; ++i) ebullets[i].active = 0u;
    for (i = 0u; i < MAX_EXPL; ++i)     expls[i].timer = 0u;

    spawn_wave();
    hud_dirty = 1u;
}

static void spawn_explosion(uint8_t x, uint8_t y)
{
    uint8_t i;
    for (i = 0u; i < MAX_EXPL; ++i) {
        if (expls[i].timer == 0u) {
            expls[i].timer = 14u;
            expls[i].x     = x;
            expls[i].y     = y;
            return;
        }
    }
}

static void spawn_ebullet(uint8_t x, uint8_t y)
{
    uint8_t i;
    for (i = 0u; i < MAX_EBULLETS; ++i) {
        if (!ebullets[i].active) {
            ebullets[i].active = 1u;
            ebullets[i].x      = x;
            ebullets[i].y      = y;
            if (x + 8u < px)      ebullets[i].vx = 1;
            else if (x > px + 8u) ebullets[i].vx = -1;
            else                  ebullets[i].vx = 0;
            return;
        }
    }
}

static uint8_t count_active_divers(void)
{
    uint8_t i, count = 0u;
    for (i = 0u; i < MAX_ENEMIES; ++i) {
        if (enemies[i].state == EN_WINDUP || enemies[i].state == EN_DIVE) {
            ++count;
        }
    }
    return count;
}

static void flush_oam(uint8_t frame)
{
    uint8_t i;

    TILE_ADDR_STRIDE = 1;
    vram_set_addr(VRAM_SPR_OAM);

    /* Slot 0: Player */
    if (!game_over && ((invuln == 0u) || (frame & 4u))) {
        TILE_DATA = OAM0_PACK(1u, SPR_ART_PLAYER);
        TILE_DATA = px;
        TILE_DATA = py;
        TILE_DATA = OAM3_PACK(1u, 0u, 0u, 0u);
    } else {
        TILE_DATA = 0u; TILE_DATA = 0u; TILE_DATA = 0u; TILE_DATA = 0u;
    }

    /* Slots 1..4: Player bullets */
    for (i = 0u; i < MAX_PBULLETS; ++i) {
        if (pbullets[i].active) {
            TILE_DATA = OAM0_PACK(1u, SPR_ART_PBULLET);
            TILE_DATA = pbullets[i].x;
            TILE_DATA = pbullets[i].y;
            TILE_DATA = OAM3_PACK(0u, 0u, 0u, 0u);
        } else {
            TILE_DATA = 0u; TILE_DATA = 0u; TILE_DATA = 0u; TILE_DATA = 0u;
        }
    }

    /* Slots 5..22: Enemies (2-cel animation, flip_y on dive) */
    for (i = 0u; i < MAX_ENEMIES; ++i) {
        if (enemies[i].state != EN_DEAD) {
            uint8_t cel = (uint8_t)(((frame >> 4) + enemies[i].row) & 1u);
            uint8_t fy  = (enemies[i].state == EN_DIVE) ? 1u : 0u;
            uint8_t art = enemies[i].type
                        ? (cel ? SPR_ART_BOSS_1 : SPR_ART_BOSS_0)
                        : (cel ? SPR_ART_BEE_1  : SPR_ART_BEE_0);

            TILE_DATA = OAM0_PACK(1u, art);
            TILE_DATA = enemies[i].x;
            TILE_DATA = enemies[i].y;
            TILE_DATA = OAM3_PACK(1u, 0u, fy, 0u);
        } else {
            TILE_DATA = 0u; TILE_DATA = 0u; TILE_DATA = 0u; TILE_DATA = 0u;
        }
    }

    /* Slots 23..28: Enemy bullets */
    for (i = 0u; i < MAX_EBULLETS; ++i) {
        if (ebullets[i].active) {
            TILE_DATA = OAM0_PACK(1u, SPR_ART_EBULLET);
            TILE_DATA = ebullets[i].x;
            TILE_DATA = ebullets[i].y;
            TILE_DATA = OAM3_PACK(0u, 0u, 0u, 1u);
        } else {
            TILE_DATA = 0u; TILE_DATA = 0u; TILE_DATA = 0u; TILE_DATA = 0u;
        }
    }

    /* Slots 29..34: Explosions */
    for (i = 0u; i < MAX_EXPL; ++i) {
        if (expls[i].timer > 0u) {
            uint8_t eart = (expls[i].timer > 7u) ? SPR_ART_EXPL_0 : SPR_ART_EXPL_1;
            TILE_DATA = OAM0_PACK(1u, eart);
            TILE_DATA = expls[i].x;
            TILE_DATA = expls[i].y;
            TILE_DATA = OAM3_PACK(1u, (expls[i].timer & 2u), 0u, 1u);
        } else {
            TILE_DATA = 0u; TILE_DATA = 0u; TILE_DATA = 0u; TILE_DATA = 0u;
        }
    }
}

static void hit_player(void)
{
    if (invuln > 0u || game_over) return;
    spawn_explosion(px, py);
    if (lives > 0u) --lives;
    if (lives == 0u) {
        game_over = 1u;
    } else {
        px     = 120u;
        invuln = 90u;
    }
    hud_dirty = 1u;
}

int main(void)
{
    uint8_t  bg_fy = 0u, bg_cy = 0u, star_tick = 0u;
    uint8_t  frame = 0u;
    uint8_t  i, j, alive, ch;
    uint16_t prev_pad = 0u;
    uint16_t pressed;

    VIDEO_CTRL = 0x00u;
    c_puts("Galaga Tilemode (PAD bank ");
    c_put_hex8(PAD_BANK);
    c_puts(")\nSTART=Pause/Restart, START+SELECT or 'q'=Quit.\n");
    uart_puts("Galaga Tilemode running. Send 'q' or press Start+Select to quit.\r\n");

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

        controller_poll_update(PAD_BANK);
        pressed  = (uint16_t)(pad1_state & (uint16_t)~prev_pad);
        prev_pad = pad1_state;

        /* Quit on UART 'q'/'Q' or NES Start+Select */
        if (UART_STATUS & UART_STATUS_RX_READY) {
            ch = UART_DATA;
            if (ch == 'q' || ch == 'Q') break;
        }
        if ((pad1_state & (NES_BTN_START | NES_BTN_SELECT)) == (NES_BTN_START | NES_BTN_SELECT)) {
            break;
        }

        /* START: Restart on Game Over, or toggle Pause */
        if (pressed & NES_BTN_START) {
            if (game_over) {
                reset_game();
            } else {
                paused    = (uint8_t)!paused;
                hud_dirty = 1u;
            }
        }

        if (paused) {
            if (hud_dirty) update_hud();
            continue;
        }

        ++frame;

        /* Scroll starfield every 2 frames so stars stay brighter in motion */
        if ((++star_tick & 1u) == 0u) {
            if (bg_fy == 0u) {
                bg_fy = 7u;
                bg_cy = (bg_cy == 0u) ? 28u : (uint8_t)(bg_cy - 1u);
            } else {
                --bg_fy;
            }
            vram_poke(VRAM_BG_FINE_SCROLL, FINE_SCROLL_PACK(0u, bg_fy));
            vram_poke(VRAM_BG_OFF_Y, bg_cy);
        }

        if (game_over) {
            if (hud_dirty) update_hud();
            flush_oam(frame);
            continue;
        }

        /* Player movement */
        if (invuln > 0u) --invuln;
        if (fire_cd > 0u) --fire_cd;

        if ((pad1_state & NES_BTN_LEFT) && px > 8u) {
            px -= 2u;
        }
        if ((pad1_state & NES_BTN_RIGHT) && px < 232u) {
            px += 2u;
        }
        if ((pad1_state & (NES_BTN_A | NES_BTN_B)) && fire_cd == 0u) {
            for (i = 0u; i < MAX_PBULLETS; ++i) {
                if (!pbullets[i].active) {
                    pbullets[i].active = 1u;
                    pbullets[i].x      = (uint8_t)(px + 4u);
                    pbullets[i].y      = (uint8_t)(py - 6u);
                    fire_cd            = 10u;
                    break;
                }
            }
        }

        /* Formation sway */
        if ((frame & 1u) == 0u) {
            form_x = (uint8_t)((int8_t)form_x + form_dir);
            if (form_x <= 12u)      form_dir = 1;
            else if (form_x >= 80u) form_dir = -1;
        }

        /* Spaced Galaga-style dive launches with concurrency cap */
        if (dive_cd > 0u) {
            --dive_cd;
        } else {
            uint8_t max_divers = (wave >= 3u) ? 2u : 1u;
            if (count_active_divers() < max_divers) {
                uint8_t pick = (uint8_t)(rng_next() % MAX_ENEMIES);
                for (i = 0u; i < MAX_ENEMIES; ++i) {
                    uint8_t idx = (uint8_t)((pick + i) % MAX_ENEMIES);
                    if (enemies[idx].state == EN_FORM) {
                        enemies[idx].state = EN_WINDUP;
                        enemies[idx].timer = 28u;
                        enemies[idx].fired = 0u;
                        enemies[idx].vx    = (enemies[idx].x < px) ? 1 : -1;
                        break;
                    }
                }
                dive_cd = (wave < 6u) ? (uint8_t)(165u - (uint8_t)(wave * 15u)) : 75u;
            } else {
                dive_cd = 24u;
            }
        }

        /* Update enemies */
        alive = 0u;
        for (i = 0u; i < MAX_ENEMIES; ++i) {
            if (enemies[i].state == EN_DEAD) continue;
            ++alive;

            if (enemies[i].state == EN_FORM) {
                enemies[i].x = (uint8_t)(form_x + (uint8_t)(enemies[i].col * 28u));
                enemies[i].y = (uint8_t)(24u + (uint8_t)(enemies[i].row * 22u));
            } else if (enemies[i].state == EN_WINDUP) {
                uint8_t home_x = (uint8_t)(form_x + (uint8_t)(enemies[i].col * 28u));
                uint8_t home_y = (uint8_t)(24u + (uint8_t)(enemies[i].row * 22u));
                enemies[i].x = (uint8_t)(home_x + ((enemies[i].timer & 2u) ? 2u : 0u));
                enemies[i].y = (uint8_t)(home_y - ((enemies[i].timer < 14u) ? 2u : 0u));
                if (enemies[i].timer > 0u) {
                    --enemies[i].timer;
                } else {
                    enemies[i].state = EN_DIVE;
                }
            } else {
                enemies[i].y += 2u;
                if ((frame & 3u) == 0u) {
                    if (enemies[i].x + 4u < px)      enemies[i].vx = 1;
                    else if (enemies[i].x > px + 4u) enemies[i].vx = -1;
                }
                if ((enemies[i].vx < 0 && enemies[i].x > 4u) ||
                    (enemies[i].vx > 0 && enemies[i].x < 236u)) {
                    enemies[i].x = (uint8_t)((int8_t)enemies[i].x + enemies[i].vx);
                }

                if (!enemies[i].fired && enemies[i].y > 72u && enemies[i].y < 140u) {
                    enemies[i].fired = 1u;
                    spawn_ebullet((uint8_t)(enemies[i].x + 4u), (uint8_t)(enemies[i].y + 12u));
                }

                if (enemies[i].y >= 220u) {
                    enemies[i].state = EN_FORM;
                }

                if (enemies[i].x + 12u > px && enemies[i].x < px + 12u &&
                    enemies[i].y + 12u > py && enemies[i].y < py + 12u) {
                    enemies[i].state = EN_DEAD;
                    spawn_explosion(enemies[i].x, enemies[i].y);
                    hit_player();
                }
            }
        }

        if (alive == 0u) {
            ++wave;
            hud_dirty = 1u;
            spawn_wave();
        }

        /* Update player bullets + hit detection */
        for (i = 0u; i < MAX_PBULLETS; ++i) {
            if (!pbullets[i].active) continue;
            if (pbullets[i].y < 8u) {
                pbullets[i].active = 0u;
                continue;
            }
            pbullets[i].y -= 4u;

            for (j = 0u; j < MAX_ENEMIES; ++j) {
                if (enemies[j].state == EN_DEAD) continue;
                if (pbullets[i].x + 6u > enemies[j].x && pbullets[i].x < enemies[j].x + 14u &&
                    pbullets[i].y + 6u > enemies[j].y && pbullets[i].y < enemies[j].y + 14u) {
                    pbullets[i].active = 0u;
                    if (enemies[j].hp > 1u) {
                        --enemies[j].hp;
                        add_score(5u);
                    } else {
                        enemies[j].state = EN_DEAD;
                        spawn_explosion(enemies[j].x, enemies[j].y);
                        add_score(enemies[j].type ? 15u : 10u);
                    }
                    break;
                }
            }
        }

        /* Update enemy bullets */
        for (i = 0u; i < MAX_EBULLETS; ++i) {
            if (!ebullets[i].active) continue;
            ebullets[i].y += 2u;
            if ((frame & 1u) == 0u) {
                ebullets[i].x = (uint8_t)((int8_t)ebullets[i].x + ebullets[i].vx);
            }
            if (ebullets[i].y >= 220u || ebullets[i].x < 2u || ebullets[i].x > 246u) {
                ebullets[i].active = 0u;
                continue;
            }
            if (ebullets[i].x + 5u > px && ebullets[i].x < px + 13u &&
                ebullets[i].y + 5u > py && ebullets[i].y < py + 13u) {
                ebullets[i].active = 0u;
                hit_player();
            }
        }

        /* Update explosions */
        for (i = 0u; i < MAX_EXPL; ++i) {
            if (expls[i].timer > 0u) --expls[i].timer;
        }

        if (hud_dirty) update_hud();
        flush_oam(frame);
    }

    VIDEO_CTRL = 0x00u;
    c_puts("Returned to text mode.\n");
    uart_puts("Returned to text mode.\r\n");
    return 0;
}