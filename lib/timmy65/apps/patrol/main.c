/* TIMMY PATROL - vertical shooter for the timmy65 tile/sprite engine.
 * Replaces main.c.  NES pad on bank 3, optional 4Mbit QPI SRAM on bank 0.
 *
 * Pad : D-pad move, A/B fire, START pause, SELECT+START quit
 * UART: w/a/s/d move, space fire, p pause/start, q quit
 */
#include <stdint.h>
#include "timmy65.h"

#define SRAM_BANK    0
#define PAD_BANK     3
#define SRAM_DUMMY   2          /* dummy nibbles for 0x03 read in quad mode */
#define HISCORE_ADDR 0x7FF00UL  /* near the top of 512KB */
#define TEST_ADDR    0x7FFE0UL

#define CLEAR        0xE3u
#define MAP_W        33
#define MAP_H        29
#define LEVEL_ROWS   2048u

#define NBUL   4
#define NEN    8
#define NBOMB  4
#define OAM_BUL   1
#define OAM_EN    (OAM_BUL + NBUL)
#define OAM_BOMB  (OAM_EN + NEN)
#define NSPR      (OAM_BOMB + NBOMB)

#define ART_SHIP  0             /* 16x16 art uses 4 index slots */
#define ART_ENEMY 4
#define ART_BOOM  8
#define ART_SHOT  12
#define ART_BOMB  13

#define T_DIGIT   1             /* FG font tiles */
#define T_ALPHA   11
#define T_LIFE    37

enum { ST_TITLE, ST_PLAY, ST_PAUSE, ST_OVER };

/* ---------------- art ---------------- */

/* 5x7 font, column bytes, bit 0 = top: 0-9, A-Z, ship icon */
static const uint8_t font[37][5] = {
 {0x3E,0x51,0x49,0x45,0x3E},{0x00,0x42,0x7F,0x40,0x00},{0x42,0x61,0x51,0x49,0x46},
 {0x21,0x41,0x45,0x4B,0x31},{0x18,0x14,0x12,0x7F,0x10},{0x27,0x45,0x45,0x45,0x39},
 {0x3C,0x4A,0x49,0x49,0x30},{0x01,0x71,0x09,0x05,0x03},{0x36,0x49,0x49,0x49,0x36},
 {0x06,0x49,0x49,0x29,0x1E},
 {0x7E,0x11,0x11,0x11,0x7E},{0x7F,0x49,0x49,0x49,0x36},{0x3E,0x41,0x41,0x41,0x22},
 {0x7F,0x41,0x41,0x22,0x1C},{0x7F,0x49,0x49,0x49,0x41},{0x7F,0x09,0x09,0x09,0x01},
 {0x3E,0x41,0x49,0x49,0x7A},{0x7F,0x08,0x08,0x08,0x7F},{0x00,0x41,0x7F,0x41,0x00},
 {0x20,0x40,0x41,0x3F,0x01},{0x7F,0x08,0x14,0x22,0x41},{0x7F,0x40,0x40,0x40,0x40},
 {0x7F,0x02,0x0C,0x02,0x7F},{0x7F,0x04,0x08,0x10,0x7F},{0x3E,0x41,0x41,0x41,0x3E},
 {0x7F,0x09,0x09,0x09,0x06},{0x3E,0x41,0x51,0x21,0x5E},{0x7F,0x09,0x19,0x29,0x46},
 {0x46,0x49,0x49,0x49,0x31},{0x01,0x01,0x7F,0x01,0x01},{0x3F,0x40,0x40,0x40,0x3F},
 {0x1F,0x20,0x40,0x20,0x1F},{0x3F,0x40,0x38,0x40,0x3F},{0x63,0x14,0x08,0x14,0x63},
 {0x07,0x08,0x70,0x08,0x07},{0x61,0x51,0x49,0x45,0x43},
 {0x60,0x78,0x7F,0x78,0x60}
};

/* 16x16 sprites: left half only, mirrored at load time */
static const char * const ship_art[16] = {
 ".......w", ".......w", "......ww", "......wc", "......wc", ".....wwc",
 ".....www", "..r..www", "..r.wwww", "..wwwwbw", ".wwwwbbw", "wwwwwwww",
 "wwr.wwww", "wr....ww", "r....oy.", "......o."
};
static const char * const enemy_art[16] = {
 "........", "..g.....", "...g....", "....g...", "...ggggg", "..gggggg",
 ".gggyygg", "ggggyrgg", "gggggggg", "g.gggggg", "g.g..ggg", "g.g.....",
 "...gg...", "........", "........", "........"
};
static const char * const boom_art[16] = {
 "........", ".o.....o", "..o....y", "...y...y", "....y.yy", ".....yyy",
 "...yyyww", "ooyyywww", "...yyyww", ".....yyy", "....y.yy", "...y...y",
 "..o....y", ".o.....o", "........", "........"
};

static uint8_t color(char c)
{
    switch (c) {
    case 'w': return 0xFF;
    case 'r': return 0xE0;
    case 'g': return 0x1C;
    case 'y': return 0xFC;
    case 'o': return 0xF0;
    case 'c': return 0x1F;
    case 'b': return 0x03;
    default:  return CLEAR;
    }
}

/* ---------------- state ---------------- */

typedef struct { uint8_t on, x, y; int8_t vx; uint8_t vy, t; } Obj;

static Obj bul[NBUL], en[NEN], bomb[NBOMB];
static uint8_t oam[NSPR * 4];
static uint8_t px, py, lives, invuln, cooldown, frame;
static uint8_t state, hud_dirty, have_sram, quit;
static uint16_t score, hiscore;

static uint16_t scroll_pos;     /* 0..231 */
static uint16_t next_row;       /* next level row to stream in */
static uint8_t row_buf[MAP_W];

static uint16_t rng = 0xACE1u;
static uint8_t pad, pad_prev, pressed;
static uint8_t key_hold[5];     /* L R U D FIRE: UART has no key-up events */
static uint8_t key_start;

static uint8_t rnd(void)
{
    rng ^= rng << 7;
    rng ^= rng >> 9;
    rng ^= rng << 8;
    return (uint8_t)rng;
}

/* ---------------- VRAM ---------------- */

static void vram_addr(uint16_t a)
{
    TILE_ADDR_LO = (uint8_t)a;
    TILE_ADDR_HI = (uint8_t)(a >> 8);
}

static void vram_poke(uint16_t a, uint8_t v)
{
    vram_addr(a);
    TILE_DATA = v;
}

static void fg_text(uint8_t col, uint8_t row, const char *s)
{
    char c;
    vram_addr(VRAM_FG_TILE_MAP + (uint16_t)row * MAP_W + col);
    while ((c = *s++) != 0) {
        if (c >= '0' && c <= '9')      TILE_DATA = (uint8_t)(T_DIGIT + c - '0');
        else if (c >= 'A' && c <= 'Z') TILE_DATA = (uint8_t)(T_ALPHA + c - 'A');
        else                           TILE_DATA = 0;
    }
}

static void fg_number(uint8_t col, uint16_t v)
{
    static const uint16_t p10[5] = { 10000u, 1000u, 100u, 10u, 1u };
    uint8_t i, d;
    vram_addr(VRAM_FG_TILE_MAP + col);
    for (i = 0; i < 5; ++i) {
        for (d = 0; v >= p10[i]; ++d) v -= p10[i];
        TILE_DATA = (uint8_t)(T_DIGIT + d);
    }
}

static void draw_hud(void)
{
    uint8_t i;
    fg_text(1, 0, "SCORE");
    fg_number(7, score);
    fg_text(15, 0, "HI");
    fg_number(18, hiscore);
    vram_addr(VRAM_FG_TILE_MAP + 28u);
    for (i = 0; i < 3; ++i) TILE_DATA = (i < lives) ? T_LIFE : 0;
    hud_dirty = 0;
}

static void clear_messages(void)
{
    uint8_t r;
    for (r = 9; r <= 19; ++r)
        fg_text(0, r, "                                ");
}

static void load_sprite16(uint8_t index, const char * const *art)
{
    uint8_t x, y;
    vram_addr(VRAM_SPR_ART + (uint16_t)index * 64u);
    for (y = 0; y < 16; ++y)
        for (x = 0; x < 16; ++x)
            TILE_DATA = color(art[y][x < 8 ? x : 15 - x]);
}

static void load_art(void)
{
    uint16_t i;
    uint8_t t, x, y, bits, c;
    int8_t dx, dy;

    vram_addr(0);
    for (i = 0; i < 0x5000u; ++i) TILE_DATA = 0;

    /* FG: tile 0 transparent, then the font */
    vram_addr(VRAM_FG_TILE_ART);
    for (i = 0; i < 64; ++i) TILE_DATA = CLEAR;
    for (t = 0; t < 37; ++t) {
        for (y = 0; y < 8; ++y) {
            for (x = 0; x < 8; ++x) {
                bits = (x >= 1 && x <= 5) ? font[t][x - 1] : 0;
                TILE_DATA = (bits & (1u << y)) ? (t == 36 ? 0x1Fu : 0xFFu) : CLEAR;
            }
        }
    }

    /* BG tiles 1..4: one star each, in different places and colours */
    vram_poke(VRAM_BG_TILE_ART + 64u * 1 + 8 * 2 + 5, 0x49);
    vram_poke(VRAM_BG_TILE_ART + 64u * 2 + 8 * 6 + 1, 0x92);
    vram_poke(VRAM_BG_TILE_ART + 64u * 3 + 8 * 3 + 3, 0xFF);
    vram_poke(VRAM_BG_TILE_ART + 64u * 4 + 8 * 5 + 6, 0x4B);

    /* BG tiles 8..23: a shaded 32x32 planet cut into 4x4 tiles */
    for (t = 0; t < 16; ++t) {
        vram_addr(VRAM_BG_TILE_ART + 64u * (8 + t));
        for (y = 0; y < 8; ++y) {
            for (x = 0; x < 8; ++x) {
                dx = (int8_t)((t & 3) * 8 + x) - 16;
                dy = (int8_t)((t >> 2) * 8 + y) - 16;
                c = 0;
                if ((int16_t)dx * dx + (int16_t)dy * dy < 225) {
                    if (dx + dy < -8)     c = 0x8D;
                    else if (dx + dy < 6) c = 0x64;
                    else                  c = 0x40;
                    if ((dy & 7) == 2)    c = 0x44;   /* bands */
                }
                TILE_DATA = c;
            }
        }
    }

    load_sprite16(ART_SHIP, ship_art);
    load_sprite16(ART_ENEMY, enemy_art);
    load_sprite16(ART_BOOM, boom_art);

    vram_addr(VRAM_SPR_ART + ART_SHOT * 64u);
    for (y = 0; y < 8; ++y)
        for (x = 0; x < 8; ++x)
            TILE_DATA = (x == 3 || x == 4) ? (y < 3 ? 0xFFu : 0x1Fu) : CLEAR;

    vram_addr(VRAM_SPR_ART + ART_BOMB * 64u);
    for (y = 0; y < 8; ++y)
        for (x = 0; x < 8; ++x)
            TILE_DATA = (x >= 2 && x <= 5 && y >= 2 && y <= 5) ? 0xF0u : CLEAR;
}

/* ---------------- level / SRAM ---------------- */

static void gen_row(uint16_t r, uint8_t *buf)
{
    uint8_t x, v, band, col;

    for (x = 0; x < MAP_W; ++x) {
        v = rnd();
        buf[x] = (v < 28) ? (uint8_t)(1 + (v & 3)) : 0;
    }
    band = (uint8_t)(r & 63u);
    if (band >= 40 && band < 44) {
        col = (uint8_t)((uint8_t)((r >> 6) * 37u) % 28u);
        /* rows scroll in from the top, so build the planet bottom-up */
        for (x = 0; x < 4; ++x)
            buf[col + x] = (uint8_t)(8 + (43 - band) * 4 + x);
    }
}

static uint8_t sram_detect(void)
{
    static const uint8_t pat[4] = { 0xA5, 0x3C, 0x0F, 0x96 };
    uint8_t got[4];
    uint8_t i;

    qpi_enter_qio(SRAM_BANK);
    qpi_write_bytes(SRAM_BANK, TEST_ADDR, pat, 4);
    qpi_read_bytes(SRAM_BANK, TEST_ADDR, got, 4, SRAM_DUMMY);
    for (i = 0; i < 4; ++i)
        if (got[i] != pat[i]) return 0;
    return 1;
}

static void build_level(void)
{
    uint16_t r;
    uint32_t a = 0;
    for (r = 0; r < LEVEL_ROWS; ++r) {
        gen_row(r, row_buf);
        qpi_write_bytes(SRAM_BANK, a, row_buf, MAP_W);
        a += MAP_W;
    }
}

static void stream_row(uint8_t map_row)
{
    if (have_sram) {
        qpi_read_bytes(SRAM_BANK, (uint32_t)(next_row & (LEVEL_ROWS - 1)) * MAP_W,
                       row_buf, MAP_W, SRAM_DUMMY);
    } else {
        gen_row(next_row, row_buf);
    }
    ++next_row;
    {
        uint8_t x;
        vram_addr(VRAM_BG_TILE_MAP + (uint16_t)map_row * MAP_W);
        for (x = 0; x < MAP_W; ++x) TILE_DATA = row_buf[x];
    }
}

static void hiscore_load(void)
{
    uint8_t b[6];
    hiscore = 0;
    if (!have_sram) return;
    qpi_read_bytes(SRAM_BANK, HISCORE_ADDR, b, 6, SRAM_DUMMY);
    if (b[0] == 'T' && b[1] == 'P' &&
        b[2] == (uint8_t)~b[4] && b[3] == (uint8_t)~b[5])
        hiscore = (uint16_t)(b[2] | ((uint16_t)b[3] << 8));
}

static void hiscore_save(void)
{
    uint8_t b[6];
    if (!have_sram) return;
    b[0] = 'T';
    b[1] = 'P';
    b[2] = (uint8_t)hiscore;
    b[3] = (uint8_t)(hiscore >> 8);
    b[4] = (uint8_t)~b[2];
    b[5] = (uint8_t)~b[3];
    qpi_write_bytes(SRAM_BANK, HISCORE_ADDR, b, 6);
}

/* ---------------- input ---------------- */

static void read_input(void)
{
    static const uint8_t mask[5] = {
        NES_BTN_LEFT, NES_BTN_RIGHT, NES_BTN_UP, NES_BTN_DOWN, NES_BTN_A
    };
    uint8_t i, ch;

    controller_poll_update(PAD_BANK);
    pad = (uint8_t)pad1_state;
    if (pad == 0xFF) pad = 0;       /* stuck-low data line: no pad attached */
    if (pad & NES_BTN_B) pad |= NES_BTN_A;

    key_start = 0;
    while (UART_STATUS & UART_STATUS_RX_READY) {
        ch = UART_DATA;
        switch (ch) {
        case 'a': key_hold[0] = 10; key_hold[1] = 0; break;
        case 'd': key_hold[1] = 10; key_hold[0] = 0; break;
        case 'w': key_hold[2] = 10; key_hold[3] = 0; break;
        case 's': key_hold[3] = 10; key_hold[2] = 0; break;
        case ' ': key_hold[4] = 10; break;
        case 'p': key_start = 1; break;
        case 'q': case 'Q': quit = 1; break;
        }
    }
    for (i = 0; i < 5; ++i) {
        if (key_hold[i]) {
            --key_hold[i];
            pad |= mask[i];
        }
    }
    if (key_start) pad |= NES_BTN_START;

    pressed = (uint8_t)(pad & ~pad_prev);
    pad_prev = pad;
    if ((pad & (NES_BTN_SELECT | NES_BTN_START)) == (NES_BTN_SELECT | NES_BTN_START))
        quit = 1;
}

/* ---------------- game ---------------- */

static void new_game(void)
{
    uint8_t i;
    for (i = 0; i < NBUL; ++i)  bul[i].on = 0;
    for (i = 0; i < NEN; ++i)   en[i].on = 0;
    for (i = 0; i < NBOMB; ++i) bomb[i].on = 0;
    px = 120;
    py = 192;
    lives = 3;
    invuln = 90;
    cooldown = 0;
    score = 0;
    hud_dirty = 1;
}

static uint8_t near8(uint8_t a, uint8_t b, uint8_t d)
{
    return (uint8_t)(a > b ? a - b : b - a) < d;
}

static void hurt(void)
{
    if (invuln) return;
    invuln = 120;
    hud_dirty = 1;
    if (--lives == 0) {
        state = ST_OVER;
        if (score > hiscore) {
            hiscore = score;
            hiscore_save();
        }
        fg_text(11, 12, "GAME OVER");
        fg_text(10, 15, "PRESS START");
    }
}

static void spawn_enemy(void)
{
    uint8_t i, x;
    for (i = 0; i < NEN; ++i) {
        if (!en[i].on) {
            x = rnd();
            if (x > 240) x -= 120;
            en[i].on = 1;
            en[i].x = x;
            en[i].y = 10;
            en[i].vx = (int8_t)(rnd() % 3) - 1;
            en[i].vy = (score > 500 && (rnd() & 1)) ? 2 : 1;
            return;
        }
    }
}

static void drop_bomb(uint8_t x, uint8_t y)
{
    uint8_t i;
    for (i = 0; i < NBOMB; ++i) {
        if (!bomb[i].on) {
            bomb[i].on = 1;
            bomb[i].x = (uint8_t)(x + 4);
            bomb[i].y = (uint8_t)(y + 10);
            return;
        }
    }
}

static void update_game(void)
{
    uint8_t i, j, rate;
    Obj *o;
    Obj *b;

    if ((pad & NES_BTN_LEFT) && px >= 3)    px -= 3;
    if ((pad & NES_BTN_RIGHT) && px <= 237) px += 3;
    if ((pad & NES_BTN_UP) && py >= 122)    py -= 2;
    if ((pad & NES_BTN_DOWN) && py <= 206)  py += 2;
    if (invuln) --invuln;

    if (cooldown) --cooldown;
    if ((pad & NES_BTN_A) && !cooldown) {
        for (i = 0; i < NBUL; ++i) {
            if (!bul[i].on) {
                bul[i].on = 1;
                bul[i].x = (uint8_t)(px + 4);
                bul[i].y = (uint8_t)(py - 8);
                cooldown = 10;
                break;
            }
        }
    }

    for (i = 0; i < NBUL; ++i) {
        if (bul[i].on) {
            if (bul[i].y < 16) bul[i].on = 0;
            else bul[i].y -= 6;
        }
    }

    /* spawn faster as the score climbs */
    rate = (score >= 1600) ? 18 : (uint8_t)(50 - (score / 50));
    if (rnd() < (uint8_t)(256u / rate)) spawn_enemy();

    for (i = 0; i < NEN; ++i) {
        o = &en[i];
        if (!o->on) continue;
        if (o->on == 2) {                       /* exploding */
            if (--o->t == 0) o->on = 0;
            continue;
        }
        if ((o->vx < 0 && o->x == 0) || (o->vx > 0 && o->x == 240))
            o->vx = -o->vx;
        o->x = (uint8_t)(o->x + o->vx);
        o->y += o->vy;
        if (o->y >= 208) { o->on = 0; continue; }
        if (o->y < 120 && rnd() < 2) drop_bomb(o->x, o->y);

        for (j = 0; j < NBUL; ++j) {
            b = &bul[j];
            /* compare centres: bullet is 8x8, enemy 16x16 */
            if (b->on && near8(b->x, (uint8_t)(o->x + 4), 9) &&
                         near8(b->y, (uint8_t)(o->y + 4), 9)) {
                b->on = 0;
                o->on = 2;
                o->t = 16;
                score += 10;
                hud_dirty = 1;
                break;
            }
        }
        if (o->on == 1 && !invuln && near8(o->x, px, 12) && near8(o->y, py, 11)) {
            o->on = 2;
            o->t = 16;
            hurt();
        }
    }

    for (i = 0; i < NBOMB; ++i) {
        o = &bomb[i];
        if (!o->on) continue;
        o->y += 3;
        if (o->y >= 216) o->on = 0;
        else if (!invuln && near8(o->x, (uint8_t)(px + 4), 8) &&
                            near8(o->y, (uint8_t)(py + 4), 8)) {
            o->on = 0;
            hurt();
        }
    }
}

/* ---------------- rendering ---------------- */

static void set_spr(uint8_t slot, uint8_t on, uint8_t art,
                    uint8_t x, uint8_t y, uint8_t size)
{
    uint8_t *p = &oam[(uint8_t)(slot << 2)];
    p[0] = on ? (uint8_t)(OAM0_ENABLE_MASK | art) : 0;
    p[1] = x;
    p[2] = y;
    p[3] = size;
}

static void build_oam(void)
{
    uint8_t i;
    uint8_t live = (state == ST_PLAY || state == ST_PAUSE);

    set_spr(0, live && !(invuln & 4), ART_SHIP, px, py, OAM3_SIZE_16X16);
    for (i = 0; i < NBUL; ++i)
        set_spr(OAM_BUL + i, live && bul[i].on, ART_SHOT, bul[i].x, bul[i].y, OAM3_SIZE_8X8);
    for (i = 0; i < NEN; ++i)
        set_spr(OAM_EN + i, live && en[i].on, en[i].on == 2 ? ART_BOOM : ART_ENEMY,
                en[i].x, en[i].y, OAM3_SIZE_16X16);
    for (i = 0; i < NBOMB; ++i)
        set_spr(OAM_BOMB + i, live && bomb[i].on, ART_BOMB, bomb[i].x, bomb[i].y, OAM3_SIZE_8X8);
}

static void wait_vsync(void)
{
    INT_PENDING = INT_VGA_VSYNC_MASK;
    while (!(INT_PENDING & INT_VGA_VSYNC_MASK)) { }
    INT_PENDING = INT_VGA_VSYNC_MASK;
}

static void present(void)
{
    uint8_t i;
    wait_vsync();
    vram_addr(VRAM_SPR_OAM);
    for (i = 0; i < sizeof(oam); ++i) TILE_DATA = oam[i];
    vram_poke(VRAM_BG_FINE_SCROLL, FINE_SCROLL_PACK(0, scroll_pos));
    vram_poke(VRAM_BG_OFF_Y, (uint8_t)(scroll_pos >> 3));
    if (hud_dirty) draw_hud();
}

static void scroll_step(void)
{
    scroll_pos = scroll_pos ? scroll_pos - 1 : MAP_H * 8 - 1;
    /* at fine == 0 the row just above the screen is hidden: refill it */
    if ((scroll_pos & 7) == 0)
        stream_row((uint8_t)(((scroll_pos >> 3) + MAP_H - 1) % MAP_H));
}

static void show_title(void)
{
    clear_messages();
    fg_text(10, 10, "TIMMY PATROL");
    fg_text(10, 13, "PRESS START");
    fg_text(7, 16, "SELECT START QUITS");
    fg_text(12, 19, have_sram ? "SRAM OK" : "NO SRAM");
}

int main(void)
{
    uint8_t r;

    VIDEO_CTRL = 0;
    c_clear(' ');
    c_gotoxy(0, 0);
    c_puts("TIMMY PATROL loading...\n");

    controller_init(PAD_BANK);
    have_sram = sram_detect();
    if (have_sram) {
        c_puts("SRAM found, building level...\n");
        build_level();
    }
    hiscore_load();

    TILE_ADDR_STRIDE = 1;
    load_art();

    /* first screen: level row 0 at the bottom, row 28 waiting above */
    next_row = 0;
    for (r = 0; r < MAP_H - 1; ++r) stream_row((uint8_t)(MAP_H - 2 - r));
    stream_row(MAP_H - 1);

    vram_poke(VRAM_BG_DEF_COLOR, 0x00);
    vram_poke(VRAM_LAYER_CTRL, LAYER_ALL_EN);

    state = ST_TITLE;
    draw_hud();
    show_title();
    build_oam();
    VIDEO_CTRL = 1;

    while (!quit) {
        present();
        ++frame;
        read_input();

        switch (state) {
        case ST_TITLE:
        case ST_OVER:
            rnd();                      /* player timing stirs the RNG */
            if (pressed & (NES_BTN_START | NES_BTN_A)) {
                clear_messages();
                new_game();
                state = ST_PLAY;
            }
            break;
        case ST_PLAY:
            if (pressed & NES_BTN_START) {
                state = ST_PAUSE;
                fg_text(13, 12, "PAUSED");
            } else {
                update_game();
            }
            break;
        case ST_PAUSE:
            if (pressed & NES_BTN_START) {
                state = ST_PLAY;
                clear_messages();
            }
            break;
        }

        build_oam();
        if (state != ST_PAUSE) scroll_step();
    }

    if (score > hiscore) {
        hiscore = score;
        hiscore_save();
    }
    VIDEO_CTRL = 0;
    c_clear(' ');
    c_gotoxy(0, 0);
    c_puts("Thanks for playing TIMMY PATROL.\nHigh score: 0x");
    c_put_hex16(hiscore);
    c_putc('\n');
    return 0;
}
