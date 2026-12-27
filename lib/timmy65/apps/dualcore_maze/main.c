/* GHOST HUNT - dual core ray caster game for timmy65 (core 1).
 * Zap all 6 ghosts before they drain your 3 hearts.
 *
 * Pad : up/down walk, left/right turn, A fire, B toggle core 2,
 *       START play again, SELECT+START quit
 * UART: w/a/s/d, space fire, 2 toggle core 2, r restart, q quit
 */
#ifdef __CC65__
#pragma static-locals(on)
#endif
#include <stdint.h>
#include "timmy65.h"
#include "duo_shared.h"

#define TURN1 12         /* per-frame turn with one core (30 fps) */
#define TURN2 6          /* and with two (60 fps) */
#define CEIL_COL  0x05
#define FLOOR_COL 0x49
#define NG        6      /* ghosts */
#define HUD       24     /* first HUD sprite; ghosts use 0..23 */
#define NSPR      42

/* art slots, in 64 byte units */
#define A_MAP 0
#define A_DOT 4
#define A_CROSS 5
#define A_HEART 6
#define A_GLYPH 7        /* 1 2 W I N L O S E */
#define A_G16 16
#define A_G8 20
#define A_G32 24         /* four 16x16 quarters */
#define A_GDOT 40
#define A_ZAP 41         /* 16x16, slots 41..44 */

static const uint16_t delta[257] = { 256,256,256,256,256,256,256,256,256,256,256,257,257,257,257,257,257,257,258,258,258,258,258,259,259,259,259,260,260,260,260,261,261,261,262,262,262,263,263,264,264,264,265,265,266,266,267,267,268,268,269,269,270,270,271,271,272,272,273,274,274,275,276,276,277,278,279,279,280,281,282,282,283,284,285,286,287,287,288,289,290,291,292,293,294,295,296,297,298,300,301,302,303,304,305,307,308,309,310,312,313,314,316,317,319,320,322,323,325,326,328,330,331,333,335,336,338,340,342,344,346,347,349,351,353,356,358,360,362,364,367,369,371,374,376,379,381,384,386,389,392,395,398,401,404,407,410,413,416,419,423,426,430,433,437,441,445,449,453,457,461,465,469,474,479,483,488,493,498,503,508,514,519,525,531,537,543,549,556,563,569,576,584,591,599,607,615,623,632,641,650,659,669,679,689,700,711,723,735,747,760,773,787,801,816,832,848,864,882,900,919,939,960,982,1004,1028,1054,1080,1108,1137,1168,1201,1236,1273,1312,1354,1399,1446,1497,1552,1612,1675,1745,1820,1902,1992,2091,2201,2323,2459,2612,2785,2984,3213,3480,3796,4175,4638,5217,5962,6955,8346,10431,13908,16383,16383,16383 };
static const uint8_t  sinq[257]  = { 0,2,3,5,6,8,9,11,13,14,16,17,19,20,22,23,25,27,28,30,31,33,34,36,37,39,41,42,44,45,47,48,50,51,53,54,56,57,59,60,62,63,65,67,68,70,71,73,74,76,77,79,80,81,83,84,86,87,89,90,92,93,95,96,98,99,100,102,103,105,106,108,109,110,112,113,115,116,117,119,120,122,123,124,126,127,128,130,131,132,134,135,136,138,139,140,142,143,144,146,147,148,149,151,152,153,154,156,157,158,159,161,162,163,164,165,167,168,169,170,171,172,174,175,176,177,178,179,180,181,183,184,185,186,187,188,189,190,191,192,193,194,195,196,197,198,199,200,201,202,203,204,205,206,207,208,208,209,210,211,212,213,214,215,215,216,217,218,219,220,220,221,222,223,223,224,225,226,226,227,228,228,229,230,231,231,232,232,233,234,234,235,236,236,237,237,238,238,239,240,240,241,241,242,242,243,243,244,244,244,245,245,246,246,247,247,247,248,248,248,249,249,249,250,250,250,251,251,251,252,252,252,252,252,253,253,253,253,253,254,254,254,254,254,254,254,255,255,255,255,255,255,255,255,255,255,255 };
static const uint16_t colang[64] = { 940,942,944,947,949,951,954,956,959,961,964,966,969,971,974,977,980,982,985,988,991,993,996,999,1002,1005,1008,1011,1014,1017,1020,1023,1,4,7,10,13,16,19,22,25,28,31,33,36,39,42,44,47,50,53,55,58,60,63,65,68,70,73,75,77,80,82,84 };
static const uint16_t fish[64]   = { 223,224,226,228,229,231,233,234,236,237,239,240,241,243,244,245,247,248,249,250,251,252,252,253,254,254,255,255,255,255,255,255,255,255,255,255,255,255,254,254,253,252,252,251,250,249,248,247,245,244,243,241,240,239,237,236,234,233,231,229,228,226,224,223 };
static const char * const mapsrc[16] = {
    "1111111111111111", "1..............1", "1..22......1...1", "1..2.......1...1",
    "1..........1...1", "1.....111..1...1", "1.....1........1", "1.....1....222.1",
    "1..........2...1", "111.11.....2...1", "1....1.........1", "1.2..1....1.1..1",
    "1....1.........1", "1.2.......1.1..1", "1..............1", "1111111111111111"
};
static const uint8_t startx[NG] = { 13, 14,  8, 13,  2,  6 };
static const uint8_t starty[NG] = {  2, 14, 13,  9, 12,  3 };

static uint8_t map[256], height[2048], oam[NSPR * 4];
static uint16_t px, py, ang;
static uint16_t gx[NG], gy[NG];
static uint8_t alive[NG], left, hearts, invuln, flash, zap, frame;
static uint8_t core2, use2, quit;

/* the frame being drawn: ray results and the camera they were cast from */
static uint8_t vh[64], vs[64];
static uint16_t vx, vy, va;

static void vaddr(uint16_t a)
{
    TILE_ADDR_LO = (uint8_t)a;
    TILE_ADDR_HI = (uint8_t)(a >> 8);
}

/* ---------------- art ---------------- */

/* FG tiles are 4 pixels wide with an opaque ceiling; BG tiles are full width */
static void load_tiles(uint16_t base, uint8_t isfg)
{
    static const uint8_t col[4] = { 0xE0, 0x80, 0x1F, 0x13 };
    uint8_t s, t, x, y, wall, other;
    uint8_t ceil = isfg ? CEIL_COL : 0xE3;
    uint8_t width = isfg ? 4 : 8;

    vaddr(base);
    for (t = 0; t < 2; ++t)
        for (y = 0; y < 64; ++y)
            TILE_DATA = ((y & 7) >= width) ? 0xE3 : t ? FLOOR_COL : ceil;
    for (s = 0; s < 4; ++s)
        for (t = 0; t < 15; ++t)
            for (y = 0; y < 8; ++y) {
                if (t < 7)       { wall = (y >= (uint8_t)(7 - t)); other = ceil; }
                else if (t < 14) { wall = (y <= (uint8_t)(t - 7)); other = FLOOR_COL; }
                else             { wall = 1; other = 0; }
                for (x = 0; x < 8; ++x)
                    TILE_DATA = (x >= width) ? 0xE3 : wall ? col[s] : other;
            }
}

/* one pixel of the ghost, in 32x32 coordinates */
static uint8_t ghost_px(uint8_t x, uint8_t y)
{
    uint8_t dx = x < 16 ? 15 - x : x - 16;      /* mirrored */
    uint8_t ex = dx > 5 ? dx - 5 : 5 - dx;
    uint8_t ey = y > 12 ? y - 12 : 12 - y;

    if (y < 14) {
        if ((uint16_t)dx * dx + (uint16_t)(14 - y) * (14 - y) > 169) return 0xE3;
    } else {
        if (dx > 12 || y > 29) return 0xE3;
        if (y > 26 && (x & 7) > 3) return 0xE3;  /* wavy hem */
    }
    if ((uint8_t)(ex * ex + ey * ey) <= 10 && ex < 4 && ey < 4)
        return (ex < 2 && ey < 2) ? 0x03 : 0xFF;
    return dx > 9 ? 0x10 : dx > 5 ? 0x18 : 0x1C;
}

static void ghost_art(uint8_t slot, uint8_t size, uint8_t step, uint8_t ox, uint8_t oy)
{
    uint8_t x, y;
    vaddr(VRAM_SPR_ART + (uint16_t)slot * 64);
    for (y = 0; y < size; ++y)
        for (x = 0; x < size; ++x)
            TILE_DATA = ghost_px(ox + x * step, oy + y * step);
}

static void bitmap(uint8_t slot, const uint8_t *rows, uint8_t colour)
{
    uint8_t x, y, b;
    vaddr(VRAM_SPR_ART + (uint16_t)slot * 64);
    for (y = 0; y < 8; ++y) {
        b = rows[y];
        for (x = 0; x < 8; ++x, b <<= 1) TILE_DATA = (b & 0x80) ? colour : 0xE3;
    }
}

static void init_video(void)
{
    static const uint8_t glyph[9][8] = {
        {0x18,0x38,0x18,0x18,0x18,0x18,0x7E,0}, {0x3C,0x66,0x06,0x0C,0x30,0x60,0x7E,0},
        {0x63,0x63,0x63,0x6B,0x7F,0x77,0x63,0}, {0x7E,0x18,0x18,0x18,0x18,0x18,0x7E,0},
        {0x66,0x76,0x7E,0x7E,0x6E,0x66,0x66,0}, {0x60,0x60,0x60,0x60,0x60,0x60,0x7E,0},
        {0x3C,0x66,0x66,0x66,0x66,0x66,0x3C,0}, {0x3C,0x66,0x60,0x3C,0x06,0x66,0x3C,0},
        {0x7E,0x60,0x60,0x7C,0x60,0x60,0x7E,0}
    };
    static const uint8_t cross[8] = {0x18,0x18,0x00,0xC3,0xC3,0x00,0x18,0x18};
    static const uint8_t heart[8] = {0x66,0xFF,0xFF,0xFF,0x7E,0x3C,0x18,0x00};
    static const uint8_t dot[8]   = {0xC0,0xC0,0,0,0,0,0,0};
    uint16_t i;
    uint8_t t;

    TILE_ADDR_STRIDE = 1;
    vaddr(0);
    for (i = 0; i < 0x5000u; ++i) TILE_DATA = 0;
    load_tiles(VRAM_BG_TILE_ART, 0);
    load_tiles(VRAM_FG_TILE_ART, 1);

    vaddr(VRAM_SPR_ART);
    for (i = 0; i < 256; ++i) TILE_DATA = map[i] == 0 ? 0x00 : map[i] == 1 ? 0x92 : 0xFF;
    bitmap(A_DOT, dot, 0xFC);
    bitmap(A_GDOT, dot, 0x1C);
    bitmap(A_CROSS, cross, 0xFF);
    bitmap(A_HEART, heart, 0xE0);
    for (t = 0; t < 9; ++t) bitmap(A_GLYPH + t, glyph[t], 0xFC);
    vaddr(VRAM_SPR_ART + (uint16_t)A_ZAP * 64);
    for (i = 0; i < 256; ++i) {
        uint8_t x = i & 15, y = i >> 4;
        uint8_t dx = x < 8 ? 7 - x : x - 8, dy = y < 8 ? 7 - y : y - 8;
        uint8_t ray = dx == dy || dx == 0 || dy == 0;
        TILE_DATA = dx + dy < 4 ? 0xFF : (ray && dx + dy < 11) ? 0xFC : 0xE3;
    }
    ghost_art(A_G16, 16, 2, 0, 0);
    ghost_art(A_G8, 8, 4, 1, 1);
    for (t = 0; t < 4; ++t)
        ghost_art(A_G32 + t * 4, 16, 1, (t & 1) * 16, (t >> 1) * 16);

    vaddr(VRAM_BG_DEF_COLOR);
    TILE_DATA = CEIL_COL;
}

/* ---------------- core 2 ---------------- */

static uint8_t start_core2(void)
{
    uint16_t t = 0xFFFFu;

    SCPU_CTRL = SCPU_CTRL_NMI_N | SCPU_CTRL_IRQ_N;          /* hold in reset */
    MB->ready = 0;
    MB->req = 0;
    MB->ack = 0;
    SCPU_SET_RESET_VECTOR(0x0200u);
    SCPU_CTRL = SCPU_CTRL_NMI_N | SCPU_CTRL_IRQ_N | SCPU_CTRL_RST_N;
    while (MB->ready != DUO_READY)
        if (--t == 0) return 0;
    return 1;
}

static void wait_core2(void)
{
    uint16_t t = 0xFFFFu;
    while (MB->ack != MB->req)
        if (--t == 0) { core2 = use2 = 0; return; }     /* it stopped answering */
}

/* take a finished set of rays for drawing */
static void latch(void)
{
    uint8_t i;
    for (i = 0; i < 64; ++i) { vh[i] = MB->h[i]; vs[i] = MB->sh[i]; }
    vx = MB->px;
    vy = MB->py;
    va = MB->a;
}

/* Two cores: pick up core 2's last frame, start it on the next one, and draw
 * while it works.  One core: cast here, then draw. */
static void cast_frame(void)
{
    if (core2) wait_core2();
    if (use2) latch();
    MB->px = px;
    MB->py = py;
    MB->a = ang;
    if (use2) {
        ++MB->req;                  /* core 2: all 64 columns, go */
    } else {
        cast_columns(0, 1);
        latch();
    }
}

/* ---------------- game ---------------- */

static uint8_t open_at(uint16_t x, uint16_t y)
{
    return !map[(uint8_t)((y >> 8) << 4) | (uint8_t)(x >> 8)];
}

static void walk(uint16_t a)
{
    uint16_t q = a & 511, n;
    uint8_t mx, my;

    if (q > 256) q = 512 - q;
    mx = sinq[256 - q] >> (use2 ? 4 : 3);
    my = sinq[q] >> (use2 ? 4 : 3);
    if (((a + 256) & 1023) >= 512) { n = px - mx; if (open_at(n - 48, py)) px = n; }
    else                           { n = px + mx; if (open_at(n + 48, py)) px = n; }
    if (a & 512)                   { n = py - my; if (open_at(px, n - 48)) py = n; }
    else                           { n = py + my; if (open_at(px, n + 48)) py = n; }
}

static void new_game(void)
{
    uint8_t i;
    px = 0x0280;
    py = 0x0480;
    ang = 0;
    for (i = 0; i < NG; ++i) {
        alive[i] = 1;
        gx[i] = ((uint16_t)startx[i] << 8) + 128;
        gy[i] = ((uint16_t)starty[i] << 8) + 128;
    }
    left = NG;
    hearts = 3;
    invuln = 120;
}

/* ghosts drift toward you, one axis at a time */
static void move_ghosts(void)
{
    uint8_t i;
    uint16_t n;
    uint8_t v = use2 ? 5 : 10;

    for (i = 0; i < NG; ++i) {
        if (!alive[i] || ((frame + i) & 1)) continue;
        n = gx[i] < px ? gx[i] + v : gx[i] - v;
        if (open_at(n, gy[i])) gx[i] = n;
        n = gy[i] < py ? gy[i] + v : gy[i] - v;
        if (open_at(gx[i], n)) gy[i] = n;
        if (!invuln && (uint16_t)(gx[i] - px + 96) < 192 && (uint16_t)(gy[i] - py + 96) < 192) {
            --hearts;
            invuln = 90;
            flash = use2 ? 8 : 4;
            gx[i] = ((uint16_t)startx[i] << 8) + 128;
            gy[i] = ((uint16_t)starty[i] << 8) + 128;
        }
    }
}

/* ---------------- sprites ---------------- */

static void spr(uint8_t n, uint8_t art, uint8_t x, uint8_t y, uint8_t size)
{
    uint8_t *o = &oam[(uint8_t)(n << 2)];
    o[0] = 0x80 | art;
    o[1] = x;
    o[2] = y;
    o[3] = size | OAM3_LAYER2;
}

/* one ghost piece: skip it if off screen or behind the wall in that column */
static void piece(uint8_t n, uint8_t art, int16_t x, uint8_t y, uint8_t w, uint8_t hh)
{
    int16_t c = x + (w >> 1);
    if (x < 0 || x > 255 || c > 255) return;
    if (vh[(uint8_t)c >> 2] > hh) return;
    spr(n, art, (uint8_t)x, y, w == 16 ? OAM3_SIZE_16X16 : OAM3_SIZE_8X8);
}

/* project the ghosts; returns the nearest one under the crosshair, or NG */
static uint8_t draw_ghosts(void)
{
    static uint16_t depth[NG];
    static int16_t scrx[NG];
    uint16_t adx, ady, q, d, al;
    int16_t dep, lat, t;
    uint8_t i, k, n = 0, best, c, s, hh, y, target = NG;
    uint8_t cneg, sneg, xneg, yneg;

    q = va & 511;
    if (q > 256) q = 512 - q;
    c = sinq[256 - q];
    s = sinq[q];
    cneg = ((va + 256) & 1023) >= 512;
    sneg = (va & 512) != 0;

    for (i = 0; i < NG; ++i) {
        depth[i] = 0;
        if (!alive[i]) continue;
        xneg = gx[i] < vx;
        yneg = gy[i] < vy;
        adx = xneg ? vx - gx[i] : gx[i] - vx;
        ady = yneg ? vy - gy[i] : gy[i] - vy;
        t = scale(adx, c);  dep = (xneg ^ cneg) ? -t : t;
        t = scale(ady, s);  dep += (yneg ^ sneg) ? -t : t;
        t = scale(ady, c);  lat = (yneg ^ cneg) ? -t : t;
        t = scale(adx, s);  lat -= (xneg ^ sneg) ? -t : t;
        if (dep < 64) continue;
        al = lat < 0 ? -lat : lat;
        if (al >= (uint16_t)dep) continue;
        d = (uint16_t)((uint32_t)al * 222u / (uint16_t)dep);
        scrx[i] = lat < 0 ? 128 - (int16_t)d : 128 + (int16_t)d;
        depth[i] = dep;
    }

    for (k = 0; k < NG; ++k) {          /* far to near: higher slots are on top */
        best = NG;
        for (i = 0; i < NG; ++i)
            if (depth[i] && (best == NG || depth[i] > depth[best])) best = i;
        if (best == NG) break;
        d = depth[best] >> 2;
        hh = height[d < 2048 ? d : 2047];
        t = scrx[best];
        if (hh >= 40) {
            for (i = 0; i < 4; ++i)
                piece(n + i, A_G32 + i * 4, t - 16 + (i & 1) * 16,
                      104 + (i >> 1) * 16, 16, hh);
        } else if (hh >= 18) {
            piece(n, A_G16, t - 8, 108, 16, hh);
        } else {
            piece(n, A_G8, t - 4, 110, 8, hh);
        }
        y = hh >= 40 ? 18 : hh >= 18 ? 10 : 6;           /* aim tolerance */
        if ((uint16_t)(t - 128 + y) <= (uint16_t)(y * 2) && vh[32] <= hh)
            target = best;
        n += 4;
        depth[best] = 0;
    }
    return target;
}

static void draw_hud(void)
{
    uint8_t i;

    spr(HUD, A_MAP, 4, 4, OAM3_SIZE_16X16);
    for (i = 0; i < NG; ++i)
        if (alive[i]) spr(HUD + 1 + i, A_GDOT, 4 + (gx[i] >> 8), 4 + (gy[i] >> 8), 0);
    spr(HUD + 7, A_DOT, 4 + (px >> 8), 4 + (py >> 8), 0);
    spr(HUD + 8, A_CROSS, 124, 108, 0);
    if (zap) spr(HUD + 17, A_ZAP, 120, 104, OAM3_SIZE_16X16);
    for (i = 0; i < hearts; ++i) spr(HUD + 9 + i, A_HEART, 220 + i * 10, 6, 0);
    spr(HUD + 12, A_GLYPH + (use2 ? 1 : 0), 124, 6, 0);     /* cores in use */
    if (!hearts) {
        for (i = 0; i < 4; ++i)                              /* LOSE */
            spr(HUD + 13 + i, A_GLYPH + 5 + i, 112 + i * 9, 80, 0);
    } else if (!left) {
        for (i = 0; i < 3; ++i)                              /* WIN */
            spr(HUD + 13 + i, A_GLYPH + 2 + i, 116 + i * 9, 80, 0);
    }
}

/* ---------------- display ---------------- */

static void column(uint16_t addr, uint8_t half, uint8_t shade)
{
    uint8_t full = half >> 3, part = half & 7;
    uint8_t base = 2 + shade * 15;
    uint8_t solid = base + 14, n, gap;

    gap = 14 - full - (part ? 1 : 0);
    vaddr(addr);
    for (n = gap; n; --n) TILE_DATA = 0;
    if (part) TILE_DATA = base + part - 1;
    for (n = full << 1; n; --n) TILE_DATA = solid;
    if (part) TILE_DATA = base + 7 + part - 1;
    for (n = gap; n; --n) TILE_DATA = 1;
}

static void present(void)
{
    static uint8_t oh[64], os[64];
    uint8_t i, h, s;

    INT_PENDING = INT_VGA_VSYNC_MASK;
    while (!(INT_PENDING & INT_VGA_VSYNC_MASK)) { }

    vaddr(VRAM_SPR_OAM);
    for (i = 0; i < NSPR * 4; ++i) TILE_DATA = oam[i];
    vaddr(VRAM_BG_DEF_COLOR);
    TILE_DATA = flash ? 0xE0 : CEIL_COL;
    vaddr(VRAM_LAYER_CTRL);
    TILE_DATA = flash ? LAYER_SPR2_EN : (LAYER_BG_EN | LAYER_FG_EN | LAYER_SPR2_EN);

    TILE_ADDR_STRIDE = 33;
    for (i = 0; i < 64; ++i) {
        h = vh[i];
        s = vs[i];
        if (h == oh[i] && s == os[i]) continue;
        oh[i] = h;
        os[i] = s;
        column(((i & 1) ? VRAM_BG_TILE_MAP : VRAM_FG_TILE_MAP) + (i >> 1), h, s);
    }
    TILE_ADDR_STRIDE = 1;
}

int main(void)
{
    uint16_t i, h, turn;
    uint8_t pad, prev = 0, hit, target, ch, cmd;
    uint8_t hold[5] = { 0, 0, 0, 0, 0 };

    VIDEO_CTRL = 0;
    c_clear(' ');
    c_gotoxy(0, 0);
    c_puts("GHOST HUNT loading...\n");
    controller_init(3);

    for (i = 0; i < 256; ++i)
        map[i] = mapsrc[i >> 4][i & 15] == '.' ? 0 : mapsrc[i >> 4][i & 15] - '0';
    for (i = 0; i < 2048; ++i) {
        h = i < 64 ? 112 : 28416u / (i * 4 + 2);
        height[i] = h > 112 ? 112 : (uint8_t)h;
    }
    MB->map = map;
    MB->height = height;
    MB->delta = delta;
    MB->colang = colang;
    MB->fish = fish;

    core2 = use2 = start_core2();
    c_puts(core2 ? "Core 2 online.\n" : "Core 2 not responding: using one core.\n");

    init_video();
    vaddr(VRAM_LAYER_CTRL);
    TILE_DATA = LAYER_BG_EN | LAYER_FG_EN | LAYER_SPR2_EN;
    new_game();
    VIDEO_CTRL = 1;

    while (!quit) {
        ++frame;
        for (i = 0; i < NSPR * 4; i += 4) oam[i] = 0;
        cast_frame();
        target = draw_ghosts();
        draw_hud();
        present();

        controller_poll_update(3);
        pad = (uint8_t)pad1_state;
        if (pad == 0xFF) pad = 0;
        cmd = 0;
        while (UART_STATUS & UART_STATUS_RX_READY) {
            ch = UART_DATA;
            if (ch == 'w') hold[0] = 8;
            if (ch == 's') hold[1] = 8;
            if (ch == 'a') hold[2] = 8;
            if (ch == 'd') hold[3] = 8;
            if (ch == ' ') cmd |= NES_BTN_A;
            if (ch == '2') cmd |= NES_BTN_B;
            if (ch == 'r') cmd |= NES_BTN_START;
            if (ch == 'q') quit = 1;
        }
        hit = (uint8_t)(pad & ~prev) | cmd;
        prev = pad;
        if (hold[0]) { --hold[0]; pad |= NES_BTN_UP; }
        if (hold[1]) { --hold[1]; pad |= NES_BTN_DOWN; }
        if (hold[2]) { --hold[2]; pad |= NES_BTN_LEFT; }
        if (hold[3]) { --hold[3]; pad |= NES_BTN_RIGHT; }
        if ((pad & (NES_BTN_SELECT | NES_BTN_START)) == (NES_BTN_SELECT | NES_BTN_START)) break;

        if (hit & NES_BTN_B) use2 = core2 && !use2;
        if (invuln) --invuln;
        if (flash) --flash;
        if (zap) --zap;

        if (!hearts || !left) {
            if (hit & NES_BTN_START) new_game();
            continue;
        }
        turn = use2 ? TURN2 : TURN1;
        if (pad & NES_BTN_LEFT)  ang = (ang - turn) & 1023;
        if (pad & NES_BTN_RIGHT) ang = (ang + turn) & 1023;
        if (pad & NES_BTN_UP)    walk(ang);
        if (pad & NES_BTN_DOWN)  walk((ang + 512) & 1023);
        if (hit & NES_BTN_A) {
            zap = use2 ? 6 : 3;
            if (target < NG) { alive[target] = 0; --left; }
        }
        move_ghosts();
    }

    SCPU_CTRL = SCPU_CTRL_NMI_N | SCPU_CTRL_IRQ_N;          /* park core 2 */
    VIDEO_CTRL = 0;
    c_clear(' ');
    c_gotoxy(0, 0);
    c_puts("Returned to text mode.\n");
    return 0;
}