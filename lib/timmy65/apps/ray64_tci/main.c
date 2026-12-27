/* TIMMY65 RAYCASTER 64 - 64 columns of 4 pixels, pixel-exact wall heights.
 * BG tiles fill the right half of each 8px cell; FG tiles cover the left half
 * (their other 4 pixels are transparent).  Unsigned maths only.
 *
 * Pad (bank 3): up/down walk, left/right turn, SELECT+START exit
 * UART: w/a/s/d, q exit.   Replaces main.c.
 */
#include <stdint.h>
#include "timmy65.h"

#ifdef __CC65__
#pragma static-locals(on)
#endif

/* per-frame speeds: lower them if your frame rate goes up */
#define TURN       8
#define WALK_SHIFT 3

#define CEIL_COL   0x05
#define FLOOR_COL  0x49
#define T_FLOOR    1
#define T_WALL     2            /* 15 tiles per shade: 7 top, 7 bottom, solid */

static const uint16_t delta[257] = { 256,256,256,256,256,256,256,256,256,256,256,257,257,257,257,257,257,257,258,258,258,258,258,259,259,259,259,260,260,260,260,261,261,261,262,262,262,263,263,264,264,264,265,265,266,266,267,267,268,268,269,269,270,270,271,271,272,272,273,274,274,275,276,276,277,278,279,279,280,281,282,282,283,284,285,286,287,287,288,289,290,291,292,293,294,295,296,297,298,300,301,302,303,304,305,307,308,309,310,312,313,314,316,317,319,320,322,323,325,326,328,330,331,333,335,336,338,340,342,344,346,347,349,351,353,356,358,360,362,364,367,369,371,374,376,379,381,384,386,389,392,395,398,401,404,407,410,413,416,419,423,426,430,433,437,441,445,449,453,457,461,465,469,474,479,483,488,493,498,503,508,514,519,525,531,537,543,549,556,563,569,576,584,591,599,607,615,623,632,641,650,659,669,679,689,700,711,723,735,747,760,773,787,801,816,832,848,864,882,900,919,939,960,982,1004,1028,1054,1080,1108,1137,1168,1201,1236,1273,1312,1354,1399,1446,1497,1552,1612,1675,1745,1820,1902,1992,2091,2201,2323,2459,2612,2785,2984,3213,3480,3796,4175,4638,5217,5962,6955,8346,10431,13908,16383,16383,16383 };     /* 256/cos, one quadrant */
static const uint8_t  sinq[257]  = { 0,2,3,5,6,8,9,11,13,14,16,17,19,20,22,23,25,27,28,30,31,33,34,36,37,39,41,42,44,45,47,48,50,51,53,54,56,57,59,60,62,63,65,67,68,70,71,73,74,76,77,79,80,81,83,84,86,87,89,90,92,93,95,96,98,99,100,102,103,105,106,108,109,110,112,113,115,116,117,119,120,122,123,124,126,127,128,130,131,132,134,135,136,138,139,140,142,143,144,146,147,148,149,151,152,153,154,156,157,158,159,161,162,163,164,165,167,168,169,170,171,172,174,175,176,177,178,179,180,181,183,184,185,186,187,188,189,190,191,192,193,194,195,196,197,198,199,200,201,202,203,204,205,206,207,208,208,209,210,211,212,213,214,215,215,216,217,218,219,220,220,221,222,223,223,224,225,226,226,227,228,228,229,230,231,231,232,232,233,234,234,235,236,236,237,237,238,238,239,240,240,241,241,242,242,243,243,244,244,244,245,245,246,246,247,247,247,248,248,248,249,249,249,250,250,250,251,251,251,252,252,252,252,252,253,253,253,253,253,254,254,254,254,254,254,254,255,255,255,255,255,255,255,255,255,255,255 };      /* 255*sin, one quadrant */
static const uint16_t colang[64] = { 940,942,944,947,949,951,954,956,959,961,964,966,969,971,974,977,980,982,985,988,991,993,996,999,1002,1005,1008,1011,1014,1017,1020,1023,1,4,7,10,13,16,19,22,25,28,31,33,36,39,42,44,47,50,53,55,58,60,63,65,68,70,73,75,77,80,82,84 };    /* 1024 units per turn   */
static const uint16_t fish[64] = { 223,224,226,228,229,231,233,234,236,237,239,240,241,243,244,245,247,248,249,250,251,252,252,253,254,254,255,255,255,256,256,256,256,256,256,255,255,255,254,254,253,252,252,251,250,249,248,247,245,244,243,241,240,239,237,236,234,233,231,229,228,226,224,223 };      /* fisheye correction    */

static const char * const mapsrc[16] = {
    "1111111111111111", "1..............1", "1..22......1...1", "1..2.......1...1",
    "1..........1...1", "1.....111..1...1", "1.....1........1", "1.....1....222.1",
    "1..........2...1", "111.11.....2...1", "1....1.........1", "1.2..1....1.1..1",
    "1....1.........1", "1.2.......1.1..1", "1..............1", "1111111111111111"
};
static uint8_t map[256];

static void vaddr(uint16_t a)
{
    TILE_ADDR_LO = (uint8_t)a;
    TILE_ADDR_HI = (uint8_t)(a >> 8);
}

/* left != 0: FG set, only 4 pixels wide, with an opaque ceiling */
static void load_art(uint16_t base, uint8_t left)
{
    static const uint8_t col[4] = { 0xE0, 0x80, 0x1F, 0x13 };
    uint8_t s, t, x, y, wall, other;
    uint8_t ceil = left ? CEIL_COL : 0xE3;
    uint8_t width = left ? 4 : 8;

    vaddr(base);
    for (t = 0; t < 2; ++t)                 /* 0 = ceiling, 1 = floor */
        for (y = 0; y < 64; ++y)
            TILE_DATA = ((y & 7) >= width) ? 0xE3 : t ? FLOOR_COL : ceil;
    for (s = 0; s < 4; ++s) {
        for (t = 0; t < 15; ++t) {
            for (y = 0; y < 8; ++y) {
                if (t < 7)       { wall = (y >= (uint8_t)(7 - t)); other = ceil; }
                else if (t < 14) { wall = (y <= (uint8_t)(t - 7)); other = FLOOR_COL; }
                else             { wall = 1; other = 0; }
                for (x = 0; x < 8; ++x)
                    TILE_DATA = (x >= width) ? 0xE3 : wall ? col[s] : other;
            }
        }
    }
}

static void init_video(void)
{
    uint16_t i;
    uint8_t x, y;

    TILE_ADDR_STRIDE = 1;
    vaddr(0);
    for (i = 0; i < 0x5000u; ++i) TILE_DATA = 0;
    load_art(VRAM_BG_TILE_ART, 0);
    load_art(VRAM_FG_TILE_ART, 1);

    for (i = 0; i < 256; ++i) {
        char c = mapsrc[i >> 4][i & 15];
        map[i] = (c == '.') ? 0 : c - '0';
    }

    /* sprite 0: 16x16 minimap, one pixel per cell.  sprite 1: the player */
    vaddr(VRAM_SPR_ART);
    for (i = 0; i < 256; ++i)
        TILE_DATA = map[i] == 0 ? 0x00 : map[i] == 1 ? 0x92 : 0xFF;
    vaddr(VRAM_SPR_ART + 4 * 64);
    for (y = 0; y < 8; ++y)
        for (x = 0; x < 8; ++x) TILE_DATA = (x < 2 && y < 2) ? 0xFC : 0xE3;

    vaddr(VRAM_SPR_OAM);
    TILE_DATA = 0x80; TILE_DATA = 8; TILE_DATA = 8; TILE_DATA = OAM3_SIZE_16X16 | OAM3_LAYER2;
    TILE_DATA = 0x84; TILE_DATA = 8; TILE_DATA = 8; TILE_DATA = OAM3_SIZE_8X8 | OAM3_LAYER2;

    vaddr(VRAM_BG_DEF_COLOR);
    TILE_DATA = CEIL_COL;
}

/* (d * f) / 256 with the MUL zp instruction: see mulscale.s */
extern uint8_t mf;
extern uint16_t md;
#pragma zpsym ("mf")
#pragma zpsym ("md")
uint16_t mul_scale(void);
#define scale(d, f) (mf = (f), md = (d), mul_scale())

/* wall half-height by distance, so no divide per ray */
#define HSIZE 2048
static uint8_t height[HSIZE];

static void build_height(void)
{
    uint16_t i, h;
    for (i = 0; i < HSIZE; ++i) {
        h = i < 64 ? 112 : 28416u / (i * 4 + 2);
        height[i] = h > 112 ? 112 : (uint8_t)h;
    }
}

/* cast one ray; returns half the wall height in pixels (1..112) */
static uint8_t ray_shade;
static uint8_t cast(uint16_t px, uint16_t py, uint16_t a, uint16_t corr)
{
    uint16_t q, dx, dy, sx, sy, dist;
    uint8_t cell, stx, sty, side, f;

    q = a & 511;
    if (q > 256) q = 512 - q;
    dx = delta[q];
    dy = delta[256 - q];

    f = (uint8_t)px;
    if (((a + 256) & 1023) >= 512) stx = 255; else { stx = 1; f = 255 - f; }
    sx = scale(dx, f);
    f = (uint8_t)py;
    if (a & 512) sty = 240; else { sty = 16; f = 255 - f; }
    sy = scale(dy, f);

    cell = (uint8_t)((py >> 8) << 4) | (uint8_t)(px >> 8);
    do {
        if (sx < sy) { cell += stx; dist = sx; sx += dx; side = 0; }
        else         { cell += sty; dist = sy; sy += dy; side = 1; }
    } while (!map[cell]);

    ray_shade = (uint8_t)(((map[cell] - 1) << 1) | side);
    dist = scale(dist, corr > 255 ? 255 : (uint8_t)corr);
    dist >>= 2;
    return height[dist < HSIZE ? dist : HSIZE - 1];
}

/* write one screen column (28 tiles) */
static void column(uint16_t addr, uint8_t half, uint8_t shade)
{
    uint8_t full = half >> 3, part = half & 7;
    uint8_t base = T_WALL + shade * 15;
    uint8_t solid = base + 14;
    uint8_t n, gap;

    gap = 14 - full - (part ? 1 : 0);
    vaddr(addr);
    for (n = gap; n; --n) TILE_DATA = 0;
    if (part) TILE_DATA = base + part - 1;
    for (n = full << 1; n; --n) TILE_DATA = solid;
    if (part) TILE_DATA = base + 7 + part - 1;
    for (n = gap; n; --n) TILE_DATA = T_FLOOR;
}

static uint8_t open_at(uint16_t x, uint16_t y)
{
    return !map[(uint8_t)((y >> 8) << 4) | (uint8_t)(x >> 8)];
}

/* move one axis at a time so you slide along walls; 48/256 cell of padding */
static void walk(uint16_t *px, uint16_t *py, uint16_t a)
{
    uint16_t q = a & 511, n;
    uint8_t mx, my;

    if (q > 256) q = 512 - q;
    mx = sinq[256 - q] >> WALK_SHIFT;
    my = sinq[q] >> WALK_SHIFT;
    if (((a + 256) & 1023) >= 512) { n = *px - mx; if (open_at(n - 48, *py)) *px = n; }
    else                           { n = *px + mx; if (open_at(n + 48, *py)) *px = n; }
    if (a & 512)                   { n = *py - my; if (open_at(*px, n - 48)) *py = n; }
    else                           { n = *py + my; if (open_at(*px, n + 48)) *py = n; }
}

static void wait_vsync(void)
{
    INT_PENDING = INT_VGA_VSYNC_MASK;
    while (!(INT_PENDING & INT_VGA_VSYNC_MASK)) { }
}

int main(void)
{
    uint16_t px = 0x0280, py = 0x0480, a = 0, map_addr;
    static uint8_t h[64], sh[64], old_h[64], old_sh[64];
    uint8_t col, pad, ch;
    uint8_t hold[4] = { 0, 0, 0, 0 };

    VIDEO_CTRL = 0;
    controller_init(3);
    build_height();
    init_video();
    vaddr(VRAM_LAYER_CTRL);
    TILE_DATA = LAYER_BG_EN | LAYER_FG_EN | LAYER_SPR2_EN;
    VIDEO_CTRL = 1;

    for (;;) {
        /* cast everything first, so the VRAM writes can happen in one burst */
        for (col = 0; col < 64; ++col) {
            h[col] = cast(px, py, (a + colang[col]) & 1023, fish[col]);
            sh[col] = ray_shade;
        }

        wait_vsync();
        TILE_ADDR_STRIDE = 33;
        for (col = 0; col < 64; ++col) {
            if (h[col] == old_h[col] && sh[col] == old_sh[col]) continue;
            old_h[col] = h[col];
            old_sh[col] = sh[col];
            /* even columns are the left (FG) half, odd ones the right (BG) */
            map_addr = (col & 1) ? VRAM_BG_TILE_MAP : VRAM_FG_TILE_MAP;
            column(map_addr + (col >> 1), h[col], sh[col]);
        }
        TILE_ADDR_STRIDE = 1;
        vaddr(VRAM_SPR_OAM + 5);
        TILE_DATA = 8 + (uint8_t)(px >> 8);
        TILE_DATA = 8 + (uint8_t)(py >> 8);

        controller_poll_update(3);
        pad = (uint8_t)pad1_state;
        if (pad == 0xFF) pad = 0;
        while (UART_STATUS & UART_STATUS_RX_READY) {
            ch = UART_DATA;
            if (ch == 'w') hold[0] = 10;
            if (ch == 's') hold[1] = 10;
            if (ch == 'a') hold[2] = 10;
            if (ch == 'd') hold[3] = 10;
            if (ch == 'q') goto done;
        }
        if (hold[0]) { --hold[0]; pad |= NES_BTN_UP; }
        if (hold[1]) { --hold[1]; pad |= NES_BTN_DOWN; }
        if (hold[2]) { --hold[2]; pad |= NES_BTN_LEFT; }
        if (hold[3]) { --hold[3]; pad |= NES_BTN_RIGHT; }
        if ((pad & (NES_BTN_SELECT | NES_BTN_START)) == (NES_BTN_SELECT | NES_BTN_START)) break;

        if (pad & NES_BTN_LEFT)  a = (a - TURN) & 1023;
        if (pad & NES_BTN_RIGHT) a = (a + TURN) & 1023;
        if (pad & NES_BTN_UP)    walk(&px, &py, a);
        if (pad & NES_BTN_DOWN)  walk(&px, &py, (a + 512) & 1023);
    }
done:
    VIDEO_CTRL = 0;
    c_clear(' ');
    c_gotoxy(0, 0);
    c_puts("Returned to text mode.\n");
    return 0;
}
