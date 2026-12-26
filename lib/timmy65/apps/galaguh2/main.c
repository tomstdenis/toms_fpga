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

#ifdef __CC65__
#pragma static-locals(on)   /* no recursion here, so this is safe and faster */
#endif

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
#ifndef TILE_PACK
#define TILE_PACK(idx, fx, fy) \
    ((uint8_t)(((uint8_t)(idx) & 0x3Fu) | (((fx) ? 1u : 0u) << 6) | (((fy) ? 1u : 0u) << 7)))
#endif
#ifndef FINE_SCROLL_PACK
#define FINE_SCROLL_PACK(x, y)  ((uint8_t)((((uint8_t)(y) & 0x07u) << 3) | ((uint8_t)(x) & 0x07u)))
#endif
#ifndef LAYER_ALL_EN
#define LAYER_ALL_EN            0x0Fu
#endif

/* Sprite art indices (16x16 art uses 4 slots) */
#define SPR_ART_PLAYER          0u
#define SPR_ART_BEE             4u   /* 2 frames: 4, 8   */
#define SPR_ART_MOTH            12u  /* 2 frames: 12, 16 */
#define SPR_ART_BOSS            20u  /* 2 frames: 20, 24 */
#define SPR_ART_HURT            28u  /* 2 frames: 28, 32 */
#define SPR_ART_FLASH           36u
#define SPR_ART_EXPL            40u  /* 3 frames: 40, 44, 48 */
#define SPR_ART_PBULLET         52u  /* 8x8 */
#define SPR_ART_EBULLET         53u  /* 8x8 */

#define TILE_LIFE               37u  /* FG tile */
#define BG_NEBULA               8u   /* BG tiles 8..11 */
#define BG_BLOBS                3u

/* Game limits (39 of 64 OAM slots used) */
#define MAX_PBULLETS            4u
#define MAX_ENEMIES             18u  /* 3 rows x 6 cols */
#define MAX_EBULLETS            10u
#define MAX_EXPL                6u
#define BANNER_FRAMES           150u

#define EN_DEAD                 0u
#define EN_FORM                 1u
#define EN_WINDUP               2u
#define EN_DIVE                 3u

/* Static game state: one array per field (much faster than structs on a 65C02) */
static uint8_t  pb_active[MAX_PBULLETS];
static uint8_t  pb_x[MAX_PBULLETS];
static uint8_t  pb_y[MAX_PBULLETS];
static uint8_t  eb_active[MAX_EBULLETS];
static uint8_t  eb_x[MAX_EBULLETS];
static uint8_t  eb_y[MAX_EBULLETS];
static int8_t   eb_vx[MAX_EBULLETS];
static uint8_t  en_state[MAX_ENEMIES];
static uint8_t  en_type[MAX_ENEMIES];
static uint8_t  en_hp[MAX_ENEMIES];
static uint8_t  en_col[MAX_ENEMIES];
static uint8_t  en_row[MAX_ENEMIES];
static uint8_t  en_x[MAX_ENEMIES];
static uint8_t  en_y[MAX_ENEMIES];
static int8_t   en_vx[MAX_ENEMIES];
static uint8_t  en_fired[MAX_ENEMIES];
static uint8_t  en_timer[MAX_ENEMIES];
static uint8_t  en_flash[MAX_ENEMIES];
static uint8_t  ex_timer[MAX_EXPL];
static uint8_t  ex_x[MAX_EXPL];
static uint8_t  ex_y[MAX_EXPL];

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

static uint8_t banner;          /* >0: between-wave screen is showing */
static uint8_t bonus;           /* show "CLEAR BONUS" on that screen */
static uint8_t bg_pos;          /* starfield scroll, 0..231 */
static uint8_t bg_row;          /* current top map row (bg_pos >> 3) */
static uint8_t bg_row_dirty;    /* 1 when bg_row_buf needs flushing in vblank */
static uint8_t bg_row_buf[33];  /* next row built outside vblank */

static uint8_t blob_x[BG_BLOBS];
static int8_t  blob_y[BG_BLOBS];    /* signed rows until blob center arrives */
static uint8_t blob_r[BG_BLOBS];    /* radius 6..9 */
static int8_t  blob_tilt[BG_BLOBS]; /* -1, 0, +1 horizontal drift */

/* Per-wave difficulty, set by set_difficulty() */
static uint8_t max_divers, dive_delay, windup_time;
static uint8_t shots_per_dive, max_ebullets;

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

/* 16x16 sprites: left half only, mirrored on upload.  See color() for keys. */
static const char * const art_player[16] = {
    ".......W", ".......W", "......WL", "......WC", "......Cc", ".....LCc",
    ".....LWL", "..R..LWL", "..r.LWLG", "..LLWLRG", ".LWWLRRL", "LWWLLLLG",
    "WLR.GGLG", "LRr...GD", "r....OY.", "......rO"
};
static const char * const art_bee0[16] = {
    "........", "....c...", ".....c..", "......YY", ".CC..YWY", "CWWC.YYY",
    "CWWCcOOO", "CCCccDDD", ".CCccYYY", "..cc.DDD", ".....OYY", "......OO",
    ".......O", "........", "........", "........"
};
static const char * const art_bee1[16] = {
    "........", "...c....", "....c...", "......YY", ".....YWY", ".....YYY",
    "..ccCOOO", ".cCCcDDD", "cCWWcYYY", "CWWCcDDD", "CWCc.OYY", ".CC...OO",
    ".......O", "........", "........", "........"
};
static const char * const art_moth0[16] = {
    "........", ".K......", ".KK...y.", ".RKK...y", ".RRKK.WR", ".RRRKKRR",
    ".rRWRKRR", "..rRRRKR", "...rrrRR", "..BBcRrR", ".BCcB.rr", ".BccB..R",
    "..BB....", "........", "........", "........"
};
static const char * const art_moth1[16] = {
    "........", "........", "......y.", "..K....y", "..KK..WR", "..RKK.RR",
    "..RRKKRR", "..rWRRKR", "...rRrRR", "...cBRrR", "..cCB.rr", "..BcB..R",
    "...B....", "........", "........", "........"
};
static const char * const art_boss0[16] = {
    "..Y.....", "..YO....", "...OE...", "....EMMM", ".e..EMyM", ".eEEMWRM",
    "eEMMEMRM", "eEMyMEMM", "eEMMEYYY", "eEEE.OOO", ".ee..EME", ".....eEE",
    "....YO.e", "...YO...", "........", "........"
};
static const char * const art_boss1[16] = {
    "........", "..Y.....", "..YOE...", "....EMMM", "....EMyM", "..eEMWRM",
    ".eEMEMRM", ".eEMMEMM", "eEMyMYYY", "eEMMEOOO", "eEEE.EME", ".ee..eEE",
    ".....O.e", "....YO..", "....Y...", "........"
};
/* wounded boss: turns purple, horns snapped, wings torn */
static const char * const art_hurt0[16] = {
    "........", "........", "...r....", "....PKKK", "....PKDK", "..pPKYRK",
    ".p.KPKRD", "..PK.PKK", ".pP..ODD", "..p..rrr", ".....PKD", ".....pPP",
    "....r..p", "........", "........", "........"
};
static const char * const art_hurt1[16] = {
    "........", "........", "........", "...rPKKK", "....PKDK", "....PYRK",
    "..pPPKRD", ".pK.KPKK", "..PKPODD", ".pP..rrr", ".p...PKD", ".....pPP",
    ".....r.p", "........", "........", "........"
};
static const char * const art_expl0[16] = {
    "........", "........", "........", "........", "......O.", ".....OY.",
    "....OYWW", "...OYWWW", "....OYWW", ".....OY.", "......O.", "........",
    "........", "........", "........", "........"
};
static const char * const art_expl1[16] = {
    "........", ".......O", "..R....Y", "...O..OY", "....OYY.", "...OYyWW",
    "..OYyWWy", "ROYyWWyY", "..OYyWWy", "...OYyWW", "....OYY.", "...O..OY",
    "..R....Y", ".......O", "........", "........"
};
static const char * const art_expl2[16] = {
    ".......r", ".r......", "...R...O", "......r.", "..r.R...", ".....O..",
    "...R....", "r.O..r..", "...R....", ".....O..", "..r.R...", "......r.",
    "...R...O", ".r......", ".......r", "........"
};

/* RGB332 = rrrgggbb.  0xE3 is reserved for transparency. */
static uint8_t color(char c)
{
    switch (c) {
    case 'W': return 0xFF;  case 'L': return 0xDB;
    case 'G': return 0x92;  case 'D': return 0x49;
    case 'R': return 0xE0;  case 'r': return 0x80;
    case 'O': return 0xF0;  case 'Y': return 0xFC;
    case 'y': return 0xFE;  case 'M': return 0x7C;
    case 'E': return 0x18;  case 'e': return 0x0C;
    case 'C': return 0x9F;  case 'c': return 0x13;
    case 'B': return 0x03;  case 'K': return 0xAB;
    case 'P': return 0x63;  case 'p': return 0x42;
    default:  return TRANSPARENT_PIXEL;
    }
}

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

/* flash != 0 draws the shape as a solid white silhouette */
static void upload_16x16(uint8_t idx, const char * const *art, uint8_t flash)
{
    uint8_t y, x, c;

    TILE_ADDR_STRIDE = 1;
    vram_set_addr((uint16_t)(VRAM_SPR_ART + ((uint16_t)idx << 6)));
    for (y = 0u; y < 16u; ++y) {
        for (x = 0u; x < 16u; ++x) {
            c = color(art[y][x < 8u ? x : 15u - x]);
            if (flash && c != TRANSPARENT_PIXEL) c = 0xFFu;
            TILE_DATA = c;
        }
    }
}

/* Each wave gets its own nebula colour: {dim, bright} */
static void tint_nebula(void)
{
    static const uint8_t tint[6][2] = {
        {0x01, 0x02}, {0x21, 0x42}, {0x05, 0x09},
        {0x20, 0x40}, {0x04, 0x08}, {0x24, 0x44}
    };
    uint8_t k = (uint8_t)((wave - 1u) % 6u);
    uint8_t lo = tint[k][0], hi = tint[k][1];
    uint8_t x, y, chk;

    TILE_ADDR_STRIDE = 1;
    vram_set_addr((uint16_t)(VRAM_BG_TILE_ART + BG_NEBULA * 64u));
    for (y = 0u; y < 8u; ++y)       /* wisp */
        for (x = 0u; x < 8u; ++x)
            TILE_DATA = ((x & 3u) == (uint8_t)((y & 1u) << 1) && !(y & 2u)) ? lo : 0u;
    for (y = 0u; y < 8u; ++y)       /* edge */
        for (x = 0u; x < 8u; ++x)
            TILE_DATA = ((x ^ y) & 1u) ? lo : 0u;
    for (y = 0u; y < 8u; ++y)       /* body */
        for (x = 0u; x < 8u; ++x)
            TILE_DATA = lo;
    for (y = 0u; y < 8u; ++y) {     /* core */
        for (x = 0u; x < 8u; ++x) {
            chk = (uint8_t)((x ^ y) & 1u);
            TILE_DATA = chk ? hi : lo;
        }
    }
}

static void spawn_blob(uint8_t k, uint8_t delay)
{
    uint8_t r = rng_next();
    blob_x[k]    = (uint8_t)(2u + (r % 29u));
    blob_r[k]    = (uint8_t)(6u + ((r >> 5) & 3u));
    blob_y[k]    = (int8_t)(blob_r[k] + delay);
    r = rng_next();
    blob_tilt[k] = (r < 85u) ? -1 : (r < 170u) ? 0 : 1;
}

static void bg_gen_row(void)
{
    uint8_t yterm[BG_BLOBS];
    uint8_t k, x, d, dx, density, r, tile;

    for (k = 0u; k < BG_BLOBS; ++k) {
        --blob_y[k];
        if (blob_y[k] < -(int8_t)blob_r[k]) {
            spawn_blob(k, (uint8_t)(4u + (rng_next() & 15u)));
        }
        d = (blob_y[k] < 0) ? (uint8_t)(-blob_y[k]) : (uint8_t)blob_y[k];
        yterm[k] = (uint8_t)(d + (d >> 1));
        if (yterm[k] < blob_r[k] && (blob_y[k] & 1) == 0) {
            if (blob_tilt[k] < 0 && blob_x[k] > 2u)       --blob_x[k];
            else if (blob_tilt[k] > 0 && blob_x[k] < 30u) ++blob_x[k];
        }
    }

    for (x = 0u; x < 33u; ++x) {
        density = 0u;
        for (k = 0u; k < BG_BLOBS; ++k) {
            if (yterm[k] >= blob_r[k]) continue;
            dx = (x > blob_x[k]) ? (uint8_t)(x - blob_x[k]) : (uint8_t)(blob_x[k] - x);
            d = (uint8_t)(dx + yterm[k]);
            if (d < blob_r[k]) {
                density = (uint8_t)(density + (blob_r[k] - d));
            }
        }

        r = rng_next();
        if (r < 20u) {
            tile = (uint8_t)(1u + r % 6u);
        } else if (density > 0u) {
            density = (uint8_t)(density - (r & 1u)); /* ragged edges */
            if (density >= 7u)      tile = BG_NEBULA + 3u;
            else if (density >= 5u) tile = BG_NEBULA + 2u;
            else if (density >= 3u) tile = BG_NEBULA + 1u;
            else if (density >= 1u) tile = BG_NEBULA;
            else                    tile = 0u;
        } else {
            tile = 0u;
        }

        if (tile != 0u) {
            r = rng_next();
            tile = TILE_PACK(tile, r & 1u, r & 2u);
        }
        bg_row_buf[x] = tile;
    }
}

static void load_assets(void)
{
    static const uint8_t star_col[6] = { 0xFF, 0x9F, 0xFE, 0xF2, 0x6E, 0x92 };
    static const uint8_t grad[8] = { 0xFF, 0xFF, 0xFE, 0xFC, 0xF8, 0xF4, 0xF0, 0xF0 };
    uint16_t i, a;
    uint8_t t, y, x, bits;

    TILE_ADDR_STRIDE = 1;
    vram_set_addr(0x0000u);
    for (i = 0u; i < VRAM_SIZE; ++i) TILE_DATA = 0x00u;

    /* BG tiles 1..6: stars. 1-3 are 2x2, 4-6 are small crosses */
    for (t = 0u; t < 6u; ++t) {
        a = (uint16_t)(VRAM_BG_TILE_ART + ((uint16_t)(t + 1u) << 6) + 8u * (1u + t % 5u) + 1u + (t * 3u) % 5u);
        vram_poke(a, star_col[t]);
        vram_poke((uint16_t)(a + 1u), star_col[t]);
        vram_poke((uint16_t)(a + 8u), star_col[t]);
        if (t < 3u) {
            vram_poke((uint16_t)(a + 9u), star_col[t]);
        } else {
            vram_poke((uint16_t)(a - 1u), 0x49u);
            vram_poke((uint16_t)(a - 8u), 0x49u);
        }
    }

    /* Seed initial nebulae and fill the 29 BG rows from bottom (28) to top (0) */
    spawn_blob(0u, 0u);  blob_y[0] = 6;
    spawn_blob(1u, 0u);  blob_y[1] = 15;
    spawn_blob(2u, 0u);  blob_y[2] = 24;

    TILE_ADDR_STRIDE = 1;
    for (y = 29u; y > 0u; --y) {
        bg_gen_row();
        vram_set_addr((uint16_t)(VRAM_BG_TILE_MAP + (uint16_t)(y - 1u) * 33u));
        for (x = 0u; x < 33u; ++x) TILE_DATA = bg_row_buf[x];
    }

    /* FG tile 0 transparent, 1..36 font with a fire gradient */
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

    /* Life icon: tiny ship */
    vram_set_addr((uint16_t)(VRAM_FG_TILE_ART + TILE_LIFE * 64u));
    for (y = 0u; y < 8u; ++y) {
        static const char * const icon[8] = {
            "...W....", "...C....", "..LCL...", "..LWL...",
            "R.LWL.R.", "LLWRWLL.", "LR.G.RL.", "...O...."
        };
        for (x = 0u; x < 8u; ++x) TILE_DATA = color(icon[y][x]);
    }

    upload_16x16(SPR_ART_PLAYER,    art_player, 0u);
    upload_16x16(SPR_ART_BEE,       art_bee0,  0u);
    upload_16x16(SPR_ART_BEE + 4u,  art_bee1,  0u);
    upload_16x16(SPR_ART_MOTH,      art_moth0, 0u);
    upload_16x16(SPR_ART_MOTH + 4u, art_moth1, 0u);
    upload_16x16(SPR_ART_BOSS,      art_boss0, 0u);
    upload_16x16(SPR_ART_BOSS + 4u, art_boss1, 0u);
    upload_16x16(SPR_ART_HURT,      art_hurt0, 0u);
    upload_16x16(SPR_ART_HURT + 4u, art_hurt1, 0u);
    upload_16x16(SPR_ART_FLASH,     art_boss0, 1u);
    upload_16x16(SPR_ART_EXPL,      art_expl0, 0u);
    upload_16x16(SPR_ART_EXPL + 4u, art_expl1, 0u);
    upload_16x16(SPR_ART_EXPL + 8u, art_expl2, 0u);

    /* 8x8 player laser */
    vram_set_addr((uint16_t)(VRAM_SPR_ART + ((uint16_t)SPR_ART_PBULLET << 6)));
    for (y = 0u; y < 8u; ++y) {
        for (x = 0u; x < 8u; ++x) {
            if (x == 3u || x == 4u)
                TILE_DATA = (y < 2u) ? 0xFFu : (y < 5u) ? 0x1Fu : 0x13u;
            else
                TILE_DATA = TRANSPARENT_PIXEL;
        }
    }

    /* 8x8 enemy bullet: hot orb */
    vram_set_addr((uint16_t)(VRAM_SPR_ART + ((uint16_t)SPR_ART_EBULLET << 6)));
    for (y = 0u; y < 8u; ++y) {
        static const char * const orb[8] = {
            "........", "...RR...", "..ROOR..", ".ROYWOR.",
            ".ROYYOR.", "..ROOR..", "...RR...", "........"
        };
        for (x = 0u; x < 8u; ++x) TILE_DATA = color(orb[y][x]);
    }

    vram_poke(VRAM_BG_DEF_COLOR, 0x00u);
    vram_poke(VRAM_FG_DEF_COLOR, 0x00u);
    vram_poke(VRAM_LAYER_CTRL,   LAYER_ALL_EN);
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

    fg_puts(15u, 0u, "WAVE ");
    put_2digits(20u, 0u, wave);

    vram_set_addr(VRAM_FG_TILE_MAP + 28u);
    for (i = 0u; i < 3u; ++i) TILE_DATA = (i < lives) ? TILE_LIFE : 0u;

    fg_clear_row(10u);
    fg_clear_row(12u);
    fg_clear_row(14u);
    if (game_over) {
        fg_puts(11u, 12u, "GAME OVER");
        fg_puts(10u, 14u, "PRESS START");
    } else if (paused) {
        fg_puts(13u, 12u, "PAUSED");
        fg_puts(10u, 14u, "PRESS START");
    } else if (banner) {
        if (bonus) {
            fg_puts(9u, 10u, "CLEAR BONUS");
            put_2digits(21u, 10u, (uint8_t)(wave - 1u > 20u ? 20u : wave - 1u));
            fg_puts(23u, 10u, "00");
        }
        fg_puts(12u, 12u, "WAVE ");
        put_2digits(17u, 12u, wave);
        fg_puts(11u, 14u, "GET READY");
    }

    hud_dirty = 0u;
}

static void set_difficulty(void)
{
    uint8_t w = (wave > 10u) ? 10u : wave;

    max_divers     = (uint8_t)(1u + w / 2u);                 /* 1..6   */
    dive_delay     = (w < 8u) ? (uint8_t)(160u - w * 18u) : 20u;
    windup_time    = (w < 8u) ? (uint8_t)(30u - w * 2u) : 14u;
    shots_per_dive = (w >= 6u) ? 3u : (w >= 3u) ? 2u : 1u;
    max_ebullets   = (w >= 7u) ? MAX_EBULLETS : (uint8_t)(3u + w);
}

static void start_banner(uint8_t with_bonus)
{
    uint8_t i;
    for (i = 0u; i < MAX_PBULLETS; ++i) pb_active[i] = 0u;
    for (i = 0u; i < MAX_EBULLETS; ++i) eb_active[i] = 0u;
    banner = BANNER_FRAMES;
    bonus  = with_bonus;
    tint_nebula();
    hud_dirty = 1u;
}

static void spawn_wave(void)
{
    uint8_t r, c, idx = 0u;

    form_x   = 28u;
    form_dir = 1;
    dive_cd  = 60u; /* breather before first attacker */
    set_difficulty();

    for (r = 0u; r < 3u; ++r) {
        for (c = 0u; c < 6u; ++c) {
            en_state[idx] = EN_FORM;
            /* from wave 5 the second row is bosses too */
            en_type[idx]  = (r == 0u || (r == 1u && wave >= 5u)) ? 1u : 0u;
            en_hp[idx]    = en_type[idx] ? 2u : 1u;
            en_flash[idx] = 0u;
            en_col[idx]   = c;
            en_row[idx]   = r;
            en_x[idx]     = (uint8_t)(form_x + (uint8_t)(c * 28u));
            en_y[idx]     = (uint8_t)(24u + (uint8_t)(r * 22u));
            en_vx[idx]    = 0;
            en_fired[idx] = 0u;
            en_timer[idx] = 0u;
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
    for (i = 0u; i < MAX_PBULLETS; ++i) pb_active[i] = 0u;
    for (i = 0u; i < MAX_EBULLETS; ++i) eb_active[i] = 0u;
    for (i = 0u; i < MAX_EXPL; ++i)     ex_timer[i] = 0u;
    for (i = 0u; i < MAX_ENEMIES; ++i)  en_state[i] = EN_DEAD;

    start_banner(0u);
    hud_dirty = 1u;
}

static void spawn_explosion(uint8_t x, uint8_t y)
{
    uint8_t i;
    for (i = 0u; i < MAX_EXPL; ++i) {
        if (ex_timer[i] == 0u) {
            ex_timer[i] = 18u;
            ex_x[i]     = x;
            ex_y[i]     = y;
            return;
        }
    }
}

static void spawn_ebullet(uint8_t x, uint8_t y)
{
    uint8_t i;
    for (i = 0u; i < max_ebullets; ++i) {
        if (!eb_active[i]) {
            eb_active[i] = 1u;
            eb_x[i]      = x;
            eb_y[i]      = y;
            if (x + 8u < px)      eb_vx[i] = 1;
            else if (x > px + 8u) eb_vx[i] = -1;
            else                  eb_vx[i] = 0;
            return;
        }
    }
}

static uint8_t count_active_divers(void)
{
    uint8_t i, count = 0u;
    for (i = 0u; i < MAX_ENEMIES; ++i) {
        if (en_state[i] == EN_WINDUP || en_state[i] == EN_DIVE) {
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
        if (pb_active[i]) {
            TILE_DATA = OAM0_PACK(1u, SPR_ART_PBULLET);
            TILE_DATA = pb_x[i];
            TILE_DATA = pb_y[i];
            TILE_DATA = OAM3_PACK(0u, 0u, 0u, 0u);
        } else {
            TILE_DATA = 0u; TILE_DATA = 0u; TILE_DATA = 0u; TILE_DATA = 0u;
        }
    }

    /* Slots 5..22: Enemies (2-cel animation, flip_y on dive) */
    for (i = 0u; i < MAX_ENEMIES; ++i) {
        if (en_state[i] != EN_DEAD) {
            uint8_t cel = (uint8_t)(((frame >> 4) + en_row[i]) & 1u);
            uint8_t fy  = (en_state[i] == EN_DIVE) ? 1u : 0u;
            uint8_t art;

            if (en_flash[i])          art = SPR_ART_FLASH;
            else {
                if (!en_type[i])      art = en_row[i] == 1u ? SPR_ART_MOTH : SPR_ART_BEE;
                else                  art = en_hp[i] > 1u ? SPR_ART_BOSS : SPR_ART_HURT;
                if (cel) art += 4u;
            }

            TILE_DATA = OAM0_PACK(1u, art);
            TILE_DATA = en_x[i];
            TILE_DATA = en_y[i];
            TILE_DATA = OAM3_PACK(1u, 0u, fy, 0u);
        } else {
            TILE_DATA = 0u; TILE_DATA = 0u; TILE_DATA = 0u; TILE_DATA = 0u;
        }
    }

    /* Slots 23..32: Enemy bullets */
    for (i = 0u; i < MAX_EBULLETS; ++i) {
        if (eb_active[i]) {
            TILE_DATA = OAM0_PACK(1u, SPR_ART_EBULLET);
            TILE_DATA = eb_x[i];
            TILE_DATA = eb_y[i];
            TILE_DATA = OAM3_PACK(0u, 0u, 0u, 1u);
        } else {
            TILE_DATA = 0u; TILE_DATA = 0u; TILE_DATA = 0u; TILE_DATA = 0u;
        }
    }

    /* Slots 33..38: Explosions */
    for (i = 0u; i < MAX_EXPL; ++i) {
        if (ex_timer[i] > 0u) {
            uint8_t eart = (ex_timer[i] > 12u) ? SPR_ART_EXPL
                         : (ex_timer[i] > 6u) ? SPR_ART_EXPL + 4u : SPR_ART_EXPL + 8u;
            TILE_DATA = OAM0_PACK(1u, eart);
            TILE_DATA = ex_x[i];
            TILE_DATA = ex_y[i];
            TILE_DATA = OAM3_PACK(1u, (ex_timer[i] & 2u), 0u, 1u);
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
    uint8_t  frame = 0u;
    uint8_t  i, j, alive, ch, step, shooter;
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

    wave = 1u;
    load_assets();
    reset_game();
    update_hud();
    flush_oam(0u);

    VIDEO_CTRL = 0x01u;

    for (;;) {
        wait_vsync();

        /* Draw last frame's state first, while still in vblank */
        flush_oam(frame);
        if (bg_row_dirty) {
            TILE_ADDR_STRIDE = 1;
            vram_set_addr((uint16_t)(VRAM_BG_TILE_MAP + (uint16_t)bg_row * 33u));
            for (i = 0u; i < 33u; ++i) TILE_DATA = bg_row_buf[i];
            bg_row_dirty = 0u;
        }
        vram_poke(VRAM_BG_FINE_SCROLL, FINE_SCROLL_PACK(0u, bg_pos));
        vram_poke(VRAM_BG_OFF_Y, bg_row);
        if (hud_dirty) update_hud();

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

        if (paused) continue;

        ++frame;

        /* Starfield: slow drift, warp speed between waves */
        step = banner ? 3u : (uint8_t)(frame & 1u);
        bg_pos = (bg_pos >= step) ? (uint8_t)(bg_pos - step)
                                  : (uint8_t)(bg_pos + 232u - step);
        if ((uint8_t)(bg_pos >> 3) != bg_row) {
            bg_row = (uint8_t)(bg_pos >> 3);
            bg_gen_row();
            bg_row_dirty = 1u;
        }

        for (i = 0u; i < MAX_EXPL; ++i) {
            if (ex_timer[i] > 0u) --ex_timer[i];
        }

        if (game_over) continue;

        /* Player movement */
        if (invuln > 0u) --invuln;
        if (fire_cd > 0u) --fire_cd;

        if ((pad1_state & NES_BTN_LEFT) && px > 8u) {
            px -= 2u;
        }
        if ((pad1_state & NES_BTN_RIGHT) && px < 232u) {
            px += 2u;
        }
        if (!banner && (pad1_state & (NES_BTN_A | NES_BTN_B)) && fire_cd == 0u) {
            for (i = 0u; i < MAX_PBULLETS; ++i) {
                if (!pb_active[i]) {
                    pb_active[i] = 1u;
                    pb_x[i]      = (uint8_t)(px + 4u);
                    pb_y[i]      = (uint8_t)(py - 6u);
                    fire_cd      = 10u;
                    break;
                }
            }
        }

        if (banner) {
            if (--banner == 0u) {
                spawn_wave();
                hud_dirty = 1u;
            }
            continue;
        }

        /* Formation sway, twice as fast from wave 6 */
        if (wave >= 6u || (frame & 1u) == 0u) {
            form_x = (uint8_t)((int8_t)form_x + form_dir);
            if (form_x <= 12u)      form_dir = 1;
            else if (form_x >= 80u) form_dir = -1;
        }

        /* Spaced Galaga-style dive launches with concurrency cap */
        if (dive_cd > 0u) {
            --dive_cd;
        } else {
            if (count_active_divers() < max_divers) {
                uint8_t pick = (uint8_t)(rng_next() % MAX_ENEMIES);
                for (i = 0u; i < MAX_ENEMIES; ++i) {
                    uint8_t idx = (uint8_t)((pick + i) % MAX_ENEMIES);
                    if (en_state[idx] == EN_FORM) {
                        en_state[idx] = EN_WINDUP;
                        en_timer[idx] = windup_time;
                        en_fired[idx] = 0u;
                        en_vx[idx]    = (en_x[idx] < px) ? 1 : -1;
                        break;
                    }
                }
                dive_cd = dive_delay;
            } else {
                dive_cd = 12u;
            }
        }

        /* From wave 3 the formation shoots back too */
        if (wave >= 3u && (frame & (wave >= 7u ? 31u : 63u)) == 0u) {
            shooter = (uint8_t)(rng_next() % MAX_ENEMIES);
            if (en_state[shooter] == EN_FORM) {
                spawn_ebullet((uint8_t)(en_x[shooter] + 4u),
                              (uint8_t)(en_y[shooter] + 12u));
            }
        }

        /* Update enemies */
        alive = 0u;
        for (i = 0u; i < MAX_ENEMIES; ++i) {
            if (en_state[i] == EN_DEAD) continue;
            ++alive;
            if (en_flash[i]) --en_flash[i];

            if (en_state[i] == EN_FORM) {
                en_x[i] = (uint8_t)(form_x + (uint8_t)(en_col[i] * 28u));
                en_y[i] = (uint8_t)(24u + (uint8_t)(en_row[i] * 22u));
            } else if (en_state[i] == EN_WINDUP) {
                uint8_t home_x = (uint8_t)(form_x + (uint8_t)(en_col[i] * 28u));
                uint8_t home_y = (uint8_t)(24u + (uint8_t)(en_row[i] * 22u));
                en_x[i] = (uint8_t)(home_x + ((en_timer[i] & 2u) ? 2u : 0u));
                en_y[i] = (uint8_t)(home_y - ((en_timer[i] < 14u) ? 2u : 0u));
                if (en_timer[i] > 0u) {
                    --en_timer[i];
                } else {
                    en_state[i] = EN_DIVE;
                }
            } else {
                /* dive speed: 2, then 2.5 (wave 3), then 3 (wave 6) */
                en_y[i] += (wave >= 6u || (wave >= 3u && (frame & 1u))) ? 3u : 2u;
                if ((frame & 3u) == 0u) {
                    if (en_x[i] + 4u < px)      en_vx[i] = 1;
                    else if (en_x[i] > px + 4u) en_vx[i] = -1;
                }
                if ((en_vx[i] < 0 && en_x[i] > 4u) ||
                    (en_vx[i] > 0 && en_x[i] < 236u)) {
                    en_x[i] = (uint8_t)((int8_t)en_x[i] + en_vx[i]);
                }

                if (en_fired[i] < shots_per_dive && en_y[i] < 170u &&
                    en_y[i] > (uint8_t)(64u + en_fired[i] * 32u)) {
                    ++en_fired[i];
                    spawn_ebullet((uint8_t)(en_x[i] + 4u), (uint8_t)(en_y[i] + 12u));
                }

                if (en_y[i] >= 220u) {
                    en_state[i] = EN_FORM;
                }

                if (en_x[i] + 12u > px && en_x[i] < px + 12u &&
                    en_y[i] + 12u > py && en_y[i] < py + 12u) {
                    en_state[i] = EN_DEAD;
                    spawn_explosion(en_x[i], en_y[i]);
                    hit_player();
                }
            }
        }

        /* Wave cleared: let the last explosion finish, then show the banner */
        if (alive == 0u && !game_over) {
            for (i = 0u; i < MAX_EXPL; ++i) {
                if (ex_timer[i]) break;
            }
            if (i == MAX_EXPL) {
                add_score((uint8_t)((wave > 20u ? 20u : wave) * 10u));
                ++wave;
                start_banner(1u);
                continue;
            }
        }

        /* Update player bullets + hit detection */
        for (i = 0u; i < MAX_PBULLETS; ++i) {
            if (!pb_active[i]) continue;
            if (pb_y[i] < 8u) {
                pb_active[i] = 0u;
                continue;
            }
            pb_y[i] -= 4u;

            for (j = 0u; j < MAX_ENEMIES; ++j) {
                if (en_state[j] == EN_DEAD) continue;
                if ((uint8_t)(pb_y[i] - en_y[j] + 5u) < 19u &&
                    (uint8_t)(pb_x[i] - en_x[j] + 5u) < 19u) {
                    pb_active[i] = 0u;
                    if (en_hp[j] > 1u) {
                        --en_hp[j];
                        en_flash[j] = 6u;
                        add_score(5u);
                    } else {
                        en_state[j] = EN_DEAD;
                        spawn_explosion(en_x[j], en_y[j]);
                        add_score(en_type[j] ? 15u : 10u);
                    }
                    break;
                }
            }
        }

        /* Update enemy bullets */
        for (i = 0u; i < MAX_EBULLETS; ++i) {
            if (!eb_active[i]) continue;
            eb_y[i] += (wave >= 5u) ? 3u : 2u;
            if ((frame & 1u) == 0u) {
                eb_x[i] = (uint8_t)((int8_t)eb_x[i] + eb_vx[i]);
            }
            if (eb_y[i] >= 220u || eb_x[i] < 2u || eb_x[i] > 246u) {
                eb_active[i] = 0u;
                continue;
            }
            if (eb_x[i] + 5u > px && eb_x[i] < px + 13u &&
                eb_y[i] + 5u > py && eb_y[i] < py + 13u) {
                eb_active[i] = 0u;
                hit_player();
            }
        }

    }

    VIDEO_CTRL = 0x00u;
    c_puts("Returned to text mode.\n");
    uart_puts("Returned to text mode.\r\n");
    return 0;
}