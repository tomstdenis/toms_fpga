/* TIMMY65 3D - 64 depth-sorted, shaded vector balls.  Replaces main.c.
 * Pad (bank 3): D-pad changes spin, A next shape, SELECT+START exit
 * UART: space next shape, q exit
 */
#include <stdint.h>
#include "timmy65.h"

#ifdef __CC65__
#pragma static-locals(on)
#endif

#define N       64
#define DEPTHS  20
#define SHAPES  4

/* 64*sin, one full turn = 256 */
static const int8_t sintab[256] = { 0,2,3,5,6,8,9,11,12,14,16,17,19,20,22,23,24,26,27,29,30,32,33,34,36,37,38,39,41,42,43,44,45,46,47,48,49,50,51,52,53,54,55,56,56,57,58,59,59,60,60,61,61,62,62,62,63,63,63,64,64,64,64,64,64,64,64,64,64,64,63,63,63,62,62,62,61,61,60,60,59,59,58,57,56,56,55,54,53,52,51,50,49,48,47,46,45,44,43,42,41,39,38,37,36,34,33,32,30,29,27,26,24,23,22,20,19,17,16,14,12,11,9,8,6,5,3,2,0,-2,-3,-5,-6,-8,-9,-11,-12,-14,-16,-17,-19,-20,-22,-23,-24,-26,-27,-29,-30,-32,-33,-34,-36,-37,-38,-39,-41,-42,-43,-44,-45,-46,-47,-48,-49,-50,-51,-52,-53,-54,-55,-56,-56,-57,-58,-59,-59,-60,-60,-61,-61,-62,-62,-62,-63,-63,-63,-64,-64,-64,-64,-64,-64,-64,-64,-64,-64,-64,-63,-63,-63,-62,-62,-62,-61,-61,-60,-60,-59,-59,-58,-57,-56,-56,-55,-54,-53,-52,-51,-50,-49,-48,-47,-46,-45,-44,-43,-42,-41,-39,-38,-37,-36,-34,-33,-32,-30,-29,-27,-26,-24,-23,-22,-20,-19,-17,-16,-14,-12,-11,-9,-8,-6,-5,-3,-2 };
static const int8_t shape[SHAPES][3][N] = { {{-39,-39,-39,-39,-39,-39,-39,-39,-39,-39,-39,-39,-39,-39,-39,-39,-13,-13,-13,-13,-13,-13,-13,-13,-13,-13,-13,-13,-13,-13,-13,-13,13,13,13,13,13,13,13,13,13,13,13,13,13,13,13,13,39,39,39,39,39,39,39,39,39,39,39,39,39,39,39,39},{-39,-39,-39,-39,-13,-13,-13,-13,13,13,13,13,39,39,39,39,-39,-39,-39,-39,-13,-13,-13,-13,13,13,13,13,39,39,39,39,-39,-39,-39,-39,-13,-13,-13,-13,13,13,13,13,39,39,39,39,-39,-39,-39,-39,-13,-13,-13,-13,13,13,13,13,39,39,39,39},{-39,-13,13,39,-39,-13,13,39,-39,-13,13,39,-39,-13,13,39,-39,-13,13,39,-39,-13,13,39,-39,-13,13,39,-39,-13,13,39,-39,-13,13,39,-39,-13,13,39,-39,-13,13,39,-39,-13,13,39,-39,-13,13,39,-39,-13,13,39,-39,-13,13,39,-39,-13,13,39}},{{11,-14,2,17,-31,29,-10,-18,40,-41,19,14,-43,49,-30,-7,41,-55,40,-3,-37,58,-49,13,30,-58,55,-24,-21,55,-60,34,11,-49,62,-42,0,41,-60,48,-11,-32,56,-51,20,21,-50,52,-27,-11,41,-49,31,2,-31,42,-31,5,20,-31,25,-7,-8,10},{61,59,57,55,53,51,49,47,46,44,42,40,38,36,34,32,30,28,26,24,22,20,18,16,15,13,11,9,7,5,3,1,-1,-3,-5,-7,-9,-11,-13,-15,-16,-18,-20,-22,-24,-26,-28,-30,-32,-34,-36,-38,-40,-42,-44,-46,-47,-49,-51,-53,-55,-57,-59,-61},{0,13,-24,22,-6,-19,36,-35,14,17,-42,45,-25,-11,42,-53,35,2,-40,57,-44,8,34,-58,52,-18,-26,57,-58,29,16,-52,61,-38,-5,45,-61,45,-6,-36,59,-50,15,26,-54,52,-24,-16,46,-51,29,6,-36,46,-31,2,25,-37,29,-7,-14,23,-17,4}},{{64,46,28,46,59,39,26,46,44,28,21,37,23,14,12,21,0,0,0,0,-21,-12,-14,-23,-37,-21,-28,-44,-46,-26,-39,-59,-46,-28,-46,-64,-39,-26,-46,-59,-28,-21,-37,-44,-14,-12,-21,-23,0,0,0,0,12,14,23,21,21,28,44,37,26,39,59,46},{0,18,0,-18,4,18,-4,-18,7,17,-7,-17,10,15,-10,-15,13,13,-13,-13,15,10,-15,-10,17,7,-17,-7,18,4,-18,-4,18,0,-18,0,18,-4,-18,4,17,-7,-17,7,15,-10,-15,10,13,-13,-13,13,10,-15,-10,15,7,-17,-7,17,4,-18,-4,18},{0,0,0,0,24,16,11,19,44,28,21,37,56,33,29,52,59,33,33,59,52,29,33,56,37,21,28,44,19,11,16,24,0,0,0,0,-16,-11,-19,-24,-28,-21,-37,-44,-33,-29,-52,-56,-33,-33,-59,-59,-29,-33,-56,-52,-21,-28,-44,-37,-11,-16,-24,-19}},{{30,-30,28,-28,21,-21,11,-11,-1,1,-12,12,-22,22,-28,28,-30,30,-27,27,-20,20,-9,9,3,-3,14,-14,23,-23,29,-29,30,-30,26,-26,18,-18,8,-8,-4,4,-16,16,-24,24,-29,29,-30,30,-25,25,-17,17,-6,6,6,-6,17,-17,25,-25,30,-30},{-54,-54,-51,-51,-47,-47,-44,-44,-40,-40,-37,-37,-33,-33,-30,-30,-26,-26,-23,-23,-19,-19,-16,-16,-12,-12,-9,-9,-5,-5,-2,-2,2,2,5,5,9,9,12,12,16,16,19,19,23,23,26,26,30,30,33,33,37,37,40,40,44,44,47,47,51,51,54,54},{0,0,12,-12,22,-22,28,-28,30,-30,27,-27,20,-20,10,-10,-2,2,-13,13,-23,23,-29,29,-30,30,-27,27,-19,19,-8,8,3,-3,15,-15,24,-24,29,-29,30,-30,26,-26,18,-18,7,-7,-5,5,-16,16,-25,25,-29,29,-29,29,-25,25,-16,16,-5,5}} };
static const char * const name[SHAPES] = { "CUBE  ", "SPHERE", "TORUS ", "HELIX " };

static uint8_t px[N], py[N], pz[N];
static uint8_t morph;                           /* frames of morphing left */
static uint8_t proj[DEPTHS][256];                /* perspective lookup per depth */
static uint8_t mcy[256], msy[256], mcx[256], msx[256];
static uint8_t sx[N], sy[N], head[DEPTHS], next[N];
static uint8_t oam[N * 4];

/* table[v] = v*c/64, built with additions only: the answer is the high byte */
static void build_mul(uint8_t *t, int8_t c)
{
    uint8_t i = 0, j = 0, v;
    uint16_t acc = 0, inc = (uint16_t)((int16_t)c * 4);
    do {
        v = (uint8_t)(acc >> 8);
        t[i] = v;
        t[j] = (uint8_t)(0u - v);
        acc += inc;
        ++i; --j;
    } while (i != 129);
}

static void vaddr(uint16_t a)
{
    TILE_ADDR_LO = (uint8_t)a;
    TILE_ADDR_HI = (uint8_t)(a >> 8);
}

/* shaded ball of the given diameter, lit from the top left */
static void ball(uint8_t slot, uint8_t box, uint8_t diam, const uint8_t *ramp)
{
    uint8_t x, y, c;
    int16_t dx, dy, hx, hy, r2;

    vaddr(VRAM_SPR_ART + (uint16_t)slot * 64u);
    r2 = (int16_t)diam * diam;
    for (y = 0; y < box; ++y) {
        for (x = 0; x < box; ++x) {
            dx = 2 * x + 1 - box;               /* half-pixel units */
            dy = 2 * y + 1 - box;
            c = 0xE3;
            if (dx * dx + dy * dy <= r2) {
                hx = dx + diam / 3;
                hy = dy + diam / 3;
                c = (uint8_t)(((hx * hx + hy * hy) * 6) / (r2 + 1));
                c = ramp[c > 5 ? 5 : c];
            }
            TILE_DATA = c;
        }
    }
}

static void text(uint8_t col, uint8_t row, const char *s)
{
    static const char set[] = "BCEHILMOPRSTUXY65D3";
    uint8_t i;
    vaddr(VRAM_FG_TILE_MAP + (uint16_t)row * 33u + col);
    for (; *s; ++s) {
        for (i = 0; set[i] && set[i] != *s; ++i) { }
        TILE_DATA = set[i] ? i + 1 : 0;
    }
}

static void init_video(void)
{
    static const uint8_t font[19][5] = {
        {0x7F,0x49,0x49,0x49,0x36},{0x3E,0x41,0x41,0x41,0x22},{0x7F,0x49,0x49,0x49,0x41},
        {0x7F,0x08,0x08,0x08,0x7F},{0x00,0x41,0x7F,0x41,0x00},{0x7F,0x40,0x40,0x40,0x40},
        {0x7F,0x02,0x0C,0x02,0x7F},{0x3E,0x41,0x41,0x41,0x3E},{0x7F,0x09,0x09,0x09,0x06},
        {0x7F,0x09,0x19,0x29,0x46},{0x46,0x49,0x49,0x49,0x31},{0x01,0x01,0x7F,0x01,0x01},
        {0x3F,0x40,0x40,0x40,0x3F},{0x63,0x14,0x08,0x14,0x63},{0x07,0x08,0x70,0x08,0x07},
        {0x3C,0x4A,0x49,0x49,0x30},{0x27,0x45,0x45,0x45,0x39},{0x7F,0x41,0x41,0x22,0x1C},
        {0x21,0x41,0x45,0x4B,0x31}
    };
    static const uint8_t warm[6] = { 0xFF, 0xFD, 0xF4, 0xE0, 0x80, 0x40 };
    static const uint8_t cool[6] = { 0xFF, 0xBF, 0x1F, 0x13, 0x0A, 0x05 };
    static const uint8_t sky[5]  = { 0x00, 0x01, 0x02, 0x22, 0x42 };
    static const uint8_t diam[6] = { 16, 13, 11, 8, 6, 4 };
    uint16_t i;
    uint8_t t, x, y;

    TILE_ADDR_STRIDE = 1;
    vaddr(0);
    for (i = 0; i < 0x5000u; ++i) TILE_DATA = 0;

    vaddr(VRAM_FG_TILE_ART);
    for (i = 0; i < 64; ++i) TILE_DATA = 0xE3;
    for (t = 0; t < 19; ++t)
        for (y = 0; y < 8; ++y)
            for (x = 0; x < 8; ++x)
                TILE_DATA = (x >= 1 && x <= 5 && (font[t][x - 1] & (1 << y))) ? 0xFF : 0xE3;

    /* sky gradient: even tiles solid, odd tiles dithered to the next colour */
    vaddr(VRAM_BG_TILE_ART);
    for (t = 0; t < 9; ++t)
        for (y = 0; y < 8; ++y)
            for (x = 0; x < 8; ++x)
                TILE_DATA = sky[(t >> 1) + (t & 1 & (x ^ y))];
    vaddr(VRAM_BG_TILE_MAP);
    for (y = 0; y < 29; ++y)
        for (x = 0; x < 33; ++x)
            TILE_DATA = (uint8_t)(y * 9 / 29);

    /* slots: sizes 0..2 are 16x16, 3..5 are 8x8; second colour is +51 */
    for (t = 0; t < 6; ++t) {
        x = t < 3 ? t * 4 : 12 + (t - 3);
        ball(x,      t < 3 ? 16 : 8, diam[t], warm);
        ball(x + 51, t < 3 ? 16 : 8, diam[t], cool);
    }

    text(11, 1, "TIMMY65 3D");
    vaddr(VRAM_LAYER_CTRL);
    TILE_DATA = LAYER_ALL_EN;
}

static void step(uint8_t *v, int8_t to)
{
    int8_t d = to - (int8_t)*v;
    if (d > 16) d = 16;
    if (d < -16) d = -16;
    *v += d;
}

static void frame_3d(uint8_t ax, uint8_t ay, uint8_t which)
{
    uint8_t i, d, s, art, half, k, size;
    const uint8_t *p;
    uint8_t x, y, z, x1, z1, y2, z2;

    build_mul(mcy, sintab[(uint8_t)(ay + 64)]);
    build_mul(msy, sintab[ay]);
    build_mul(mcx, sintab[(uint8_t)(ax + 64)]);
    build_mul(msx, sintab[ax]);

    for (d = 0; d < DEPTHS; ++d) head[d] = 0xFF;

    if (morph) {
        --morph;
        for (i = morph & 7; i < N; i += 8) {
            step(&px[i], shape[which][0][i]);
            step(&py[i], shape[which][1][i]);
            step(&pz[i], shape[which][2][i]);
        }
    }

    for (i = 0; i < N; ++i) {
        x = px[i]; y = py[i]; z = pz[i];

        x1 = mcy[x] + msy[z];
        z1 = mcy[z] - msy[x];
        y2 = mcx[y] - msx[z1];
        z2 = msx[y] + mcx[z1];

        d = (uint8_t)(z2 + 80) >> 3;
        if (d >= DEPTHS) d = DEPTHS - 1;
        p = proj[d];
        sx[i] = (uint8_t)(128 + p[x1]);
        sy[i] = (uint8_t)(116 + p[y2]);
        next[i] = head[d];
        head[d] = i;
    }

    /* painter's order: higher OAM slots draw on top, so emit far to near */
    k = 0;
    d = DEPTHS;
    do {
        --d;
        s = (d < 4) ? 0 : (d < 7) ? 1 : (d < 10) ? 2 : (d < 13) ? 3 : (d < 16) ? 4 : 5;
        art = s < 3 ? s << 2 : 12 + (s - 3);
        half = s < 3 ? 8 : 4;
        size = s < 3 ? OAM3_SIZE_16X16 : OAM3_SIZE_8X8;
        for (i = head[d]; i != 0xFF; i = next[i]) {
            oam[k] = 0x80 | (uint8_t)(art + ((i & 1) ? 51 : 0)); ++k;
            oam[k] = sx[i] - half; ++k;
            oam[k] = sy[i] - half; ++k;
            oam[k] = size; ++k;
        }
    } while (d);
}

static void wait_vsync(void)
{
    INT_PENDING = INT_VGA_VSYNC_MASK;
    while (!(INT_PENDING & INT_VGA_VSYNC_MASK)) { }
}

int main(void)
{
    uint8_t ax = 0, ay = 0, which = 0, pad, prev = 0, ch, next_shape;
    int8_t vx = 1, vy = 2;
    uint16_t timer = 0, i;
    uint16_t f, q;
    uint8_t d;

    VIDEO_CTRL = 0;
    c_clear(' ');
    c_gotoxy(0, 0);
    c_puts("Building tables...\n");
    controller_init(3);

    /* unsigned maths only: compute the positive half and mirror it */
    for (d = 0; d < DEPTHS; ++d) {
        f = 114u + d * 8u;                      /* camera distance + depth */
        for (i = 0; i < 128; ++i) {
            q = (uint16_t)(i * 190u) / f;
            if (q > 100) q = 100;
            proj[d][(uint8_t)i] = (uint8_t)q;
            proj[d][(uint8_t)(0u - i)] = (uint8_t)(0u - q);
        }
    }
    init_video();
    morph = 64;
    text(13, 26, name[0]);
    VIDEO_CTRL = 1;

    for (;;) {
        frame_3d(ax, ay, which);
        wait_vsync();
        vaddr(VRAM_SPR_OAM);
        d = 0;
        do { TILE_DATA = oam[d]; } while (++d);

        ax += vx;
        ay += vy;
        controller_poll_update(3);
        pad = (uint8_t)pad1_state;
        if (pad == 0xFF) pad = 0;
        next_shape = pad & ~prev & NES_BTN_A;
        ch = pad & ~prev;
        prev = pad;
        if ((ch & NES_BTN_LEFT)  && vy > -6) --vy;
        if ((ch & NES_BTN_RIGHT) && vy < 6)  ++vy;
        if ((ch & NES_BTN_UP)    && vx > -6) --vx;
        if ((ch & NES_BTN_DOWN)  && vx < 6)  ++vx;
        if ((pad & (NES_BTN_SELECT | NES_BTN_START)) == (NES_BTN_SELECT | NES_BTN_START)) break;
        if (UART_STATUS & UART_STATUS_RX_READY) {
            ch = UART_DATA;
            if (ch == 'q') break;
            if (ch == ' ') next_shape = 1;
        }
        if (next_shape || ++timer == 360) {
            timer = 0;
            which = (which + 1) & (SHAPES - 1);
            text(13, 26, name[which]);
            morph = 64;
        }
    }

    VIDEO_CTRL = 0;
    c_clear(' ');
    c_gotoxy(0, 0);
    c_puts("Returned to text mode.\n");
    return 0;
}