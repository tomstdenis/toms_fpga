/*
 * ECHO LABYRINTH - first-person 3D time-loop horror for timmy65 (65C02 / cc65)
 *
 * Collect every shard (diamonds), then reach the portal at your start point.
 * The ghosts are YOU: each one replays your own path, about 15 cells behind.
 * Time only moves when you do: stand still or turn and the ghosts wait.
 * Hold B to run time backwards. Every tick of history lives in the QPI SRAM.
 *
 * NES pad (bank 3): UP/DOWN walk, LEFT/RIGHT turn, hold A to strafe,
 *                   hold B rewind, START pause, SEL+START quit
 * UART:             W/S walk, A/D turn, K rewind, SPACE start, P pause, Q quit
 * Build with --cpu 65C02.
 */
#include <stdint.h>
#include <string.h>
#include "timmy65.h"

#define PAD_BANK   3u
#define SRAM_BANK  0u
#define SRAM_DUMMY 2u       /* read dummy nibbles */
#define VW         64       /* 3D view width; panel uses columns 64..79 */
#define VH         48
#define VY         2
#define FRAME_VS   3u       /* 60/3 = 20 FPS */
#define SPEED      40       /* 1/256 cell per tick */
#define TURN       18       /* 1024 = full circle */
#define RADIUS     48
#define MAXSH      6
#define MAXEC      3
#define MAXOBJ     (MAXSH + MAXEC + 1)
#define E_MAX      200u     /* rewind energy, in ticks */

/* NES face buttons: A = bit 0, B = bit 1 */
#define NES_A      NES_BTN_A
#define NES_B      NES_BTN_B

static const uint16_t delta[257] = {
    256,256,256,256,256,256,256,256,256,256,256,257,257,257,257,257,
    257,257,258,258,258,258,258,259,259,259,259,260,260,260,260,261,
    261,261,262,262,262,263,263,264,264,264,265,265,266,266,267,267,
    268,268,269,269,270,270,271,271,272,272,273,274,274,275,276,276,
    277,278,279,279,280,281,282,282,283,284,285,286,287,287,288,289,
    290,291,292,293,294,295,296,297,298,300,301,302,303,304,305,307,
    308,309,310,312,313,314,316,317,319,320,322,323,325,326,328,330,
    331,333,335,336,338,340,342,344,346,347,349,351,353,356,358,360,
    362,364,367,369,371,374,376,379,381,384,386,389,392,395,398,401,
    404,407,410,413,416,419,423,426,430,433,437,441,445,449,453,457,
    461,465,469,474,479,483,488,493,498,503,508,514,519,525,531,537,
    543,549,556,563,569,576,584,591,599,607,615,623,632,641,650,659,
    669,679,689,700,711,723,735,747,760,773,787,801,816,832,848,864,
    882,900,919,939,960,982,1004,1028,1054,1080,1108,1137,1168,1201,1236,1273,
    1312,1354,1399,1446,1497,1552,1612,1675,1745,1820,1902,1992,2091,2201,2323,2459,
    2612,2785,2984,3213,3480,3796,4175,4638,5217,5962,6955,8346,10431,13908,16383,16383,
    16383,
};
static const uint8_t sine[257] = {
    0,2,3,5,6,8,9,11,13,14,16,17,19,20,22,24,
    25,27,28,30,31,33,34,36,38,39,41,42,44,45,47,48,
    50,51,53,55,56,58,59,61,62,64,65,67,68,70,71,73,
    74,76,77,79,80,82,83,85,86,88,89,91,92,94,95,97,
    98,99,101,102,104,105,107,108,109,111,112,114,115,117,118,119,
    121,122,123,125,126,128,129,130,132,133,134,136,137,138,140,141,
    142,144,145,146,147,149,150,151,152,154,155,156,157,159,160,161,
    162,164,165,166,167,168,170,171,172,173,174,175,177,178,179,180,
    181,182,183,184,185,186,188,189,190,191,192,193,194,195,196,197,
    198,199,200,201,202,203,204,205,206,207,207,208,209,210,211,212,
    213,214,215,215,216,217,218,219,220,220,221,222,223,224,224,225,
    226,227,227,228,229,229,230,231,231,232,233,233,234,235,235,236,
    237,237,238,238,239,239,240,241,241,242,242,243,243,244,244,245,
    245,245,246,246,247,247,248,248,248,249,249,249,250,250,250,251,
    251,251,252,252,252,252,253,253,253,253,254,254,254,254,254,255,
    255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
    255,
};
static const uint8_t atan_t[68] = {
    0,3,5,8,10,13,15,18,20,23,25,28,30,33,35,38,
    40,42,45,47,49,52,54,56,58,61,63,65,67,69,71,74,
    76,78,80,82,84,85,87,89,91,93,95,96,98,100,102,103,
    105,106,108,110,111,113,114,116,117,119,120,121,123,124,125,127,
    128,128,128,128,
};
static const uint8_t fisheye[64] = {
    214,216,219,221,224,226,228,230,232,234,236,238,239,241,243,244,
    245,247,248,249,250,251,252,253,253,254,255,255,255,255,255,255,
    255,255,255,255,255,255,254,254,253,252,251,250,249,248,247,246,
    245,243,242,240,238,237,235,233,231,229,227,224,222,220,217,215,
};
static const uint16_t stepn[49] = {
    0,2048,1024,682,512,409,341,292,256,227,204,186,170,157,146,136,
    128,120,113,107,102,97,93,89,85,81,78,75,73,70,68,66,
    64,62,60,58,56,55,53,52,51,49,48,47,46,45,44,43,
    42,
};
static const uint8_t art[3][8] = {
    { 0x18,0x3C,0x7E,0xFF,0xFF,0x7E,0x3C,0x18 },  /* shard  */
    { 0x3C,0x7E,0x99,0x99,0xFF,0xE7,0xFF,0xA5 },  /* echo   */
    { 0x3C,0x66,0xC3,0x99,0x99,0xC3,0x66,0x3C }   /* portal */
};

static uint8_t map[256];
static uint8_t heights[384];
static uint8_t floor_ch[VH];
static uint8_t top[VW], bot[VW], wch[VW];       /* this frame  */
static uint8_t otop[VW], obot[VW], och[VW];     /* on screen   */
static uint16_t zbuf[VW];
static uint8_t colbuf[VH];
static uint8_t spr_now[VW], spr_old[VW];

static uint16_t px, py, pa;
static uint16_t t;                  /* game time in ticks */
static uint16_t tmax;               /* furthest point reached */
static uint16_t energy;
static uint8_t  level, nsh, nec, delay_t, got;
static uint8_t  sram_ok;
static uint16_t window;
static uint8_t  shx[MAXSH], shy[MAXSH], paid[MAXSH];
static uint16_t shtime[MAXSH];      /* tick collected, 0xFFFF = not yet */
static uint8_t  ram_hist[2048];     /* fallback if SRAM fails */

static uint16_t ox[MAXOBJ], oy[MAXOBJ];
static uint8_t  otype[MAXOBJ], nobj;

static uint16_t rng = 0xACE1u;
static uint8_t  vcount, quit_flag, pause_req, start_req;
static uint8_t  key_fwd, key_back, key_left, key_right, key_rew;
static uint8_t  pad, pad_edge;

#ifdef __CC65__
#pragma bss-name (push, "ZEROPAGE")
#endif
static uint8_t *vp;
static uint8_t vn, vc, vy;
static uint8_t ma, mb;
#ifdef __CC65__
#pragma zpsym ("vp")
#pragma zpsym ("vn")
#pragma zpsym ("vc")
#pragma zpsym ("vy")
#pragma zpsym ("ma")
#pragma zpsym ("mb")
#pragma bss-name (pop)
#endif

/* ---------------- tiny fast kernels ---------------- */
static uint16_t mul8(void) {            /* ma * mb */
#ifdef __CC65__
    asm("lda #0");
    asm("ldx #8");
    asm("lsr %v", ma);
next:
    asm("bcc %g", skip);
    asm("clc");
    asm("adc %v", mb);
skip:
    asm("ror a");
    asm("ror %v", ma);
    asm("dex");
    asm("bne %g", next);
    asm("tax");
    asm("lda %v", ma);
    return __AX__;
#else
    return (uint16_t)ma * mb;
#endif
}

static uint16_t scale(uint16_t v, uint8_t f) {   /* v * f / 256 */
    uint16_t r;
    ma = (uint8_t)v; mb = f; r = mul8() >> 8;
    ma = (uint8_t)(v >> 8); mb = f;
    return r + mul8();
}

/* write vn copies of vc down a screen column starting at vp */
static void vfill(void) {
#ifdef __CC65__
    asm("ldx %v", vn);
    asm("beq %g", done);
loop:
    asm("lda %v", vc);
    asm("sta (%v)", vp);
    asm("lda %v", vp);
    asm("clc");
    asm("adc #80");
    asm("sta %v", vp);
    asm("bcc %g", nc);
    asm("inc %v+1", vp);
nc:
    asm("dex");
    asm("bne %g", loop);
done:
    return;
#else
    while (vn--) { *vp = vc; vp += 80; }
#endif
}

#ifndef VGA_PTR
#define VGA_PTR ((uint8_t *)VGA_MEM_BASE)
#endif

static uint16_t rowoff[VH];

static void span(uint8_t x, uint8_t a, uint8_t b, uint8_t ch) {
    if (a >= b) return;
    vp = VGA_PTR + rowoff[a] + x;
    vn = (uint8_t)(b - a);
    vc = ch;
    vfill();
}

static void floor_span(uint8_t x, uint8_t a, uint8_t b) {
    for (vy = a; vy < b; ++vy) VGA_PTR[rowoff[vy] + x] = floor_ch[vy];
}

static void text(uint8_t x, uint8_t y, const char *s) {
    uint8_t *p = VGA_PTR + (uint16_t)y * 80u + x;
    while (*s) *p++ = (uint8_t)*s++;
}

static uint8_t rnd(void) {
    rng ^= rng << 7;
    rng ^= rng >> 9;
    rng ^= rng << 8;
    return (uint8_t)rng;
}

/* ---------------- input & timing ---------------- */
static void vsync_poll(void) {
    uint8_t c;
    if (INT_PENDING & INT_VGA_VSYNC_MASK) {
        INT_PENDING = INT_VGA_VSYNC_MASK;
        ++vcount;
    }
    while (UART_STATUS & UART_STATUS_RX_READY) {
        c = UART_DATA;
        if (c == ' ') { start_req = 1; continue; }
        switch (c | 0x20) {
        case 'w': key_fwd = 4; break;
        case 's': key_back = 4; break;
        case 'a': key_left = 3; break;
        case 'd': key_right = 3; break;
        case 'k': key_rew = 6; break;
        case 'p': pause_req = 1; break;
        case 'q': quit_flag = 1; break;
        }
    }
}

static void wait_frame(uint8_t n) {
    do { vsync_poll(); } while (vcount < n && !quit_flag);
    vcount = 0;
}

static void read_input(void) {
    uint8_t cur, prev;
    controller_poll_update(PAD_BANK);
    cur = (uint8_t)pad1_state;
    prev = (uint8_t)pad1_prev;
    if (cur == 0xFF) cur = 0;               /* unplugged */
    pad_edge = cur & (uint8_t)~prev;
    pad = cur;
    if (key_fwd)   { --key_fwd;   pad |= NES_BTN_UP; }
    if (key_back)  { --key_back;  pad |= NES_BTN_DOWN; }
    if (key_left)  { --key_left;  pad |= NES_BTN_LEFT; }
    if (key_right) { --key_right; pad |= NES_BTN_RIGHT; }
    if (key_rew)   { --key_rew;   pad |= NES_BTN_B; }
    if (pad_edge & NES_BTN_START) {
        if (cur & NES_BTN_SELECT) quit_flag = 1; else pause_req = 1;
        start_req = 1;
    }
}

/* ---------------- time machine (QPI SRAM) ---------------- */
static uint8_t hbuf[8];

static void hist_write(uint16_t when) {
    memcpy(hbuf, &px, 2); memcpy(hbuf + 2, &py, 2); memcpy(hbuf + 4, &pa, 2);
    if (sram_ok) qpi_write_bytes(SRAM_BANK, (uint32_t)when << 3, hbuf, 8);
    else memcpy(ram_hist + (((uint16_t)(when & 255u)) << 3), hbuf, 8);
}

static void hist_read(uint16_t when) {
    if (sram_ok) qpi_read_bytes(SRAM_BANK, (uint32_t)when << 3, hbuf, 8, SRAM_DUMMY);
    else memcpy(hbuf, ram_hist + (((uint16_t)(when & 255u)) << 3), 8);
}

/* Round-trip check at boot; on failure fall back to on-chip RAM */
static void sram_probe(void) {
    static const uint8_t pat[8] = { 0x12,0x34,0x56,0x78,0x9A,0xBC,0xDE,0xF1 };
    qpi_enter_qio(SRAM_BANK);
    qpi_write_bytes(SRAM_BANK, 0x7FF00UL, pat, 8);
    qpi_read_bytes(SRAM_BANK, 0x7FF00UL, hbuf, 8, SRAM_DUMMY);
    sram_ok = !memcmp(hbuf, pat, 8);
}

/* never trust a position from history unless it is an open map cell */
static uint8_t valid_pos(uint16_t x, uint16_t y) {
    return x < 0x1000 && y < 0x1000 && !map[(uint8_t)(((y >> 8) << 4) | (x >> 8))];
}

/* ---------------- level ---------------- */
static void gen_level(void) {
    static const int8_t dirs[4] = { -2, 2, -32, 32 };
    static uint8_t stack[64];
    uint8_t sp, c, d, i, k, n;
    uint16_t j;

    memset(map, 1, sizeof map);
    stack[0] = 0x11; sp = 1; map[0x11] = 0;
    while (sp) {                            /* recursive backtracker */
        c = stack[sp - 1];
        d = rnd() & 3;
        for (i = 0; i < 4; ++i, d = (d + 1) & 3) {
            n = (uint8_t)(c + dirs[d]);
            k = n & 15;
            if (k == 0 || k == 15 || n < 16 || n >= 0xE0 || !map[n]) continue;
            if (d < 2 && (n >> 4) != (c >> 4)) continue;
            map[n] = 0;
            map[(uint8_t)(c + dirs[d] / 2)] = 0;
            stack[sp++] = n;
            break;
        }
        if (i == 4) --sp;
    }
    for (j = 0; j < 40; ++j) {              /* punch loops to dodge echoes */
        c = rnd();
        if ((c & 15) == 0 || (c & 15) >= 14 || c < 16 || c >= 0xE0) continue;
        if (((c ^ (c >> 4)) & 1) != 0) map[c] = 0;
    }

    nsh = level + 2; if (nsh > MAXSH) nsh = MAXSH;
    nec = level;     if (nec > MAXEC) nec = MAXEC;
    for (i = 0; i < nsh; ++i) {
        do { c = rnd(); } while (map[c] || ((c & 15) + (c >> 4)) < 8);
        shx[i] = c & 15; shy[i] = c >> 4;
        shtime[i] = 0xFFFF; paid[i] = 0;
        map[c] = 2;                          /* reserve so shards don't stack */
    }
    for (i = 0; i < nsh; ++i) map[(uint8_t)(shy[i] << 4 | shx[i])] = 0;

    px = py = 0x0180;
    pa = map[0x12] ? 256 : 0;
    t = tmax = 0;
    got = 0;
    energy = E_MAX;
    delay_t = sram_ok ? 100 : 70;
    window = sram_ok ? 60000u : 40u;
    hist_write(0);
}

/* ---------------- renderer ---------------- */
static uint16_t ray_a, sdx, sdy, ddx, ddy, dist;

static void cast_walls(void) {
    static const uint8_t shade[5] = { 0xDB, 0xB2, 0xB1, 0xB0, ':' };
    static uint8_t x, q, cell, side, h, s;
    static int8_t stx, sty;
    static uint8_t fx, fy;

    ray_a = (pa - 95u) & 1023u;
    for (x = 0; x < VW; ++x) {
        q = (uint8_t)ray_a;
        fx = (uint8_t)px; fy = (uint8_t)py;
        switch ((uint8_t)(ray_a >> 8)) {
        case 0:  ddx = delta[q];       ddy = delta[256 - q]; stx = 1;  sty = 16;  break;
        case 1:  ddx = delta[256 - q]; ddy = delta[q];       stx = -1; sty = 16;  break;
        case 2:  ddx = delta[q];       ddy = delta[256 - q]; stx = -1; sty = -16; break;
        default: ddx = delta[256 - q]; ddy = delta[q];       stx = 1;  sty = -16; break;
        }
        sdx = scale(ddx, stx > 0 ? (uint8_t)(255 - fx) : fx);
        sdy = scale(ddy, sty > 0 ? (uint8_t)(255 - fy) : fy);
        cell = (uint8_t)(((py >> 8) << 4) | (px >> 8));
        do {
            if (sdx < sdy) { sdx += ddx; cell += stx; side = 0; }
            else           { sdy += ddy; cell += sty; side = 1; }
        } while (!map[cell]);

        dist = side ? sdy - ddy : sdx - ddx;
        dist = scale(dist, fisheye[x]);
        zbuf[x] = dist;
        h = (dist >> 4) > 383u ? heights[383] : heights[dist >> 4];
        top[x] = (uint8_t)((VH - h) >> 1);
        bot[x] = (uint8_t)(top[x] + h);
        s = (uint8_t)(dist >> 9);            /* one shade per 2 cells */
        if (s > 3) s = 3;
        wch[x] = shade[s + side];
        ray_a = (ray_a + 3u) & 1023u;
        vsync_poll();
    }
}

/* paint billboard objects into column buffers, far to near */
static uint8_t  order[MAXOBJ], on;
static uint16_t od[MAXOBJ];
static int16_t  oleft[MAXOBJ];
static uint8_t  osize[MAXOBJ];

static void project(void) {
    uint8_t i, j;
    int16_t dx, dy, rel;
    uint16_t ax, ay, a, d, h;

    on = 0;
    for (i = 0; i < nobj; ++i) {
        dx = (int16_t)(ox[i] - px);
        dy = (int16_t)(oy[i] - py);
        ax = dx < 0 ? -dx : dx;
        ay = dy < 0 ? -dy : dy;
        if (ax >= ay) { d = ax + (ay >> 2) + (ay >> 3); a = ax ? atan_t[(ay << 4) / ((ax >> 2) + 1)] : 0; }
        else          { d = ay + (ax >> 2) + (ax >> 3); a = 256 - atan_t[(ax << 4) / ((ay >> 2) + 1)]; }
        if (dx < 0) a = 512 - a;
        if (dy < 0) a = 1024 - a;
        rel = (int16_t)((a - pa) & 1023u);
        if (rel >= 512) rel -= 1024;
        if (rel < -180 || rel > 180 || d < 64) continue;
        h = (d >> 4) > 383u ? 383 : (d >> 4);
        h = heights[h];
        if (otype[i] == 0) h = (h >> 1) + 1;           /* shards are small */
        od[i] = d;
        osize[i] = (uint8_t)h;
        oleft[i] = 32 + rel / 3 - (int16_t)(h >> 1);
        for (j = on; j && od[order[j - 1]] < d; --j) order[j] = order[j - 1];
        order[j] = i;
        ++on;
    }
}

static uint8_t paint_sprites(uint8_t x) {
    uint8_t k, i, sz, y0, y, col, bits, ch, hit = 0;
    uint16_t v, step;
    int16_t u;

    for (k = 0; k < on; ++k) {
        i = order[k];
        u = (int16_t)x - oleft[i];
        sz = osize[i];
        if (u < 0 || u >= sz || od[i] > zbuf[x] + 32) continue;
        if (!hit) {                                   /* compose the wall first */
            for (y = 0; y < VH; ++y)
                colbuf[y] = y < top[x] ? ' ' : y < bot[x] ? wch[x] : floor_ch[y];
            hit = 1;
        }
        step = stepn[sz];
        col = (uint8_t)(((uint16_t)u * step) >> 8);
        col = (uint8_t)(0x80 >> col);
        ch = otype[i] == 0 ? 0x04 : otype[i] == 1 ? (od[i] < 768 ? 0xDB : 0xB2)
                                  : ((t & 2) ? '*' : 0x0F);
        y0 = (uint8_t)((VH - sz) >> 1);
        for (y = 0, v = 0; y < sz; ++y, v += step) {
            bits = art[otype[i]][(uint8_t)(v >> 8)];
            if (bits & col) colbuf[y0 + y] = ch;
            else if (otype[i] == 1 && y > (sz >> 2) && y < (sz >> 1) && (bits | col) != bits)
                colbuf[y0 + y] = ' ';                  /* hollow eyes */
        }
    }
    return hit;
}

static void present(void) {
    static uint8_t x, y, ot, ob, nt, nb, c;
    for (x = 0; x < VW; ++x) {
        spr_now[x] = paint_sprites(x);
        nt = top[x]; nb = bot[x]; c = wch[x];
        ot = otop[x]; ob = obot[x];
        if (spr_now[x]) {
            vp = VGA_PTR + rowoff[0] + x;
            for (y = 0; y < VH; ++y, vp += 80) *vp = colbuf[y];
        } else if (spr_old[x]) {
            span(x, 0, nt, ' '); span(x, nt, nb, c); floor_span(x, nb, VH);
        } else {                       /* only touch the cells that changed */
            span(x, ot, nt, ' ');
            floor_span(x, nb, ob);
            if (c != och[x]) span(x, nt, nb, c);
            else { span(x, nt, ot, c); span(x, ob, nb, c); }
        }
        spr_old[x] = spr_now[x];
        otop[x] = nt; obot[x] = nb; och[x] = c;
        vsync_poll();
    }
}

static void invalidate(void) {
    memset(spr_old, 1, sizeof spr_old);
}

static void render(void) {
    cast_walls();
    project();
    present();
}

/* ---------------- side panel ---------------- */
static void bar(uint8_t y, uint8_t n) {
    uint8_t i;
    for (i = 0; i < 14; ++i) VGA_PTR[(uint16_t)y * 80u + 65 + i] = i < n ? 0xDB : 0xFA;
}

static void draw_map(void) {
    uint8_t x, y, i, c = 0;
    uint8_t *p;
    for (y = 0; y < 16; ++y) {
        p = VGA_PTR + (uint16_t)(5 + y) * 80u + 64;
        for (x = 0; x < 16; ++x, ++c) p[x] = map[c] ? 0xB1 : ' ';
    }
    p = VGA_PTR + 5u * 80u + 64;
    for (i = 0; i < nobj; ++i)
        p[(oy[i] >> 8) * 80u + (ox[i] >> 8)] =
            otype[i] == 0 ? 0x04 : otype[i] == 1 ? 0x02 : 0x0F;
    i = (uint8_t)(((pa + 128) >> 8) & 3);
    p[(py >> 8) * 80u + (px >> 8)] = i == 0 ? 0x10 : i == 1 ? 0x1F : i == 2 ? 0x11 : 0x1E;
}

static void hud(void) {
    char s[2];
    s[1] = 0;
    s[0] = '0' + level % 10; text(72, 3, s);
    s[0] = '0' + got;        text(72, 23, s);
    s[0] = '0' + nsh;        text(74, 23, s);
    bar(27, (uint8_t)(energy / 14));
    draw_map();
}

static void panel_static(void) {
    memset(VGA_PTR, ' ', VGA_MEM_SIZE);
    text(1, 0, "\x04 E C H O   L A B Y R I N T H \x04");
    text(40, 0, sram_ok ? "TIME CORE: 4Mbit" : "TIME CORE: RAM only");
    text(65, 3, "LEVEL");
    text(65, 23, "SHARDS  /");
    text(65, 25, "REWIND");
    text(65, 31, "\x18\x19 walk");
    text(65, 32, "\x1B\x1A turn");
    text(65, 33, "A+\x1B\x1A strafe");
    text(65, 34, "B  REWIND");
    text(65, 36, "The ghosts");
    text(65, 37, "are you.");
    invalidate();
}

/* ---------------- simulation ---------------- */
static void try_move(uint16_t a) {
    int8_t vx, vy_;
    uint16_t n, e;
    uint8_t q = (uint8_t)a;
    int16_t c, s;

    switch ((uint8_t)(a >> 8)) {
    case 0:  c = sine[256 - q]; s = sine[q];        break;
    case 1:  c = -(int16_t)sine[q];        s = sine[256 - q];  break;
    case 2:  c = -(int16_t)sine[256 - q];  s = -(int16_t)sine[q];      break;
    default: c = sine[q];                  s = -(int16_t)sine[256 - q]; break;
    }
    vx = (int8_t)(c * SPEED / 256);
    vy_ = (int8_t)(s * SPEED / 256);

    n = px + vx;
    e = vx < 0 ? n - RADIUS : n + RADIUS;
    if (!map[(uint8_t)(((py >> 8) << 4) | (e >> 8))]) px = n;
    n = py + vy_;
    e = vy_ < 0 ? n - RADIUS : n + RADIUS;
    if (!map[(uint8_t)(((e >> 8) << 4) | (px >> 8))]) py = n;
}

/* Build this tick's objects. Returns 1 if an echo is touching you. */
static uint8_t update_objects(void) {
    uint8_t i, caught = 0;
    uint16_t back, ex, ey;
    int16_t dx, dy;

    nobj = 0;
    got = 0;
    for (i = 0; i < nsh; ++i) {
        if (shtime[i] <= t) { ++got; continue; }
        shtime[i] = 0xFFFF;                    /* rewound past pickup */
        if (shx[i] == (px >> 8) && shy[i] == (py >> 8)) {
            shtime[i] = t; ++got;
            if (!paid[i]) {
                paid[i] = 1;
                energy += 60; if (energy > E_MAX) energy = E_MAX;
            }
            continue;
        }
        ox[nobj] = ((uint16_t)shx[i] << 8) | 128;
        oy[nobj] = ((uint16_t)shy[i] << 8) | 128;
        otype[nobj++] = 0;
    }
    if (got == nsh) { ox[nobj] = oy[nobj] = 0x0180; otype[nobj++] = 2; }

    back = 0;
    for (i = 0; i < nec; ++i) {
        back += delay_t;
        if (t < back) break;
        hist_read(t - back);
        memcpy(&ex, hbuf, 2); memcpy(&ey, hbuf + 2, 2);
        if (!valid_pos(ex, ey)) continue;
        ox[nobj] = ex; oy[nobj] = ey; otype[nobj++] = 1;
        dx = (int16_t)(ex - px); dy = (int16_t)(ey - py);
        if (dx > -96 && dx < 96 && dy > -96 && dy < 96) caught = 1;
    }
    return caught;
}

static uint8_t message(const char *a, const char *b) {
    text(18, 22, "                            ");
    text(18, 23, a);
    text(18, 24, "                            ");
    text(18, 25, b);
    text(18, 26, "                            ");
    start_req = 0;
    wait_frame(30);
    start_req = 0;
    while (!start_req && !quit_flag) { read_input(); wait_frame(3); rnd(); }
    start_req = pause_req = 0;
    invalidate();
    return 0;
}

/* returns 1 = level cleared, 0 = died or quit */
static uint8_t play_level(void) {
    uint8_t caught, rewinding, grace = 0;
    uint16_t was_x, was_y;

    gen_level();
    panel_static();
    while (!quit_flag) {
        read_input();
        if (pause_req) message("          PAUSED            ", "      START to resume       ");

        rewinding = (pad & NES_B) && energy && t && (uint16_t)(tmax - t) < window;

        /* turning is always allowed and does not advance time */
        if (!rewinding && !(pad & NES_A)) {
            if (pad & NES_BTN_LEFT)  pa = (pa - TURN) & 1023u;
            if (pad & NES_BTN_RIGHT) pa = (pa + TURN) & 1023u;
        }
        if (rewinding) {
            t = t > 2 ? t - 2 : 0;
            energy = energy > 2 ? energy - 2 : 0;
            hist_read(t);
            memcpy(&ox[0], hbuf, 2); memcpy(&oy[0], hbuf + 2, 2);
            if (valid_pos(ox[0], oy[0])) {
                px = ox[0]; py = oy[0];
                memcpy(&pa, hbuf + 4, 2); pa &= 1023u;
            }
            grace = 0;
        } else if (!grace) {
            was_x = px; was_y = py;
            if (pad & NES_BTN_A) {
                if (pad & NES_BTN_LEFT)  try_move((pa - 256u) & 1023u);
                if (pad & NES_BTN_RIGHT) try_move((pa + 256u) & 1023u);
            }
            if (pad & NES_BTN_UP)   try_move(pa);
            if (pad & NES_BTN_DOWN) try_move((pa + 512u) & 1023u);
            if (px != was_x || py != was_y) {   /* your steps are the clock */
                ++t;
                if (t > tmax) tmax = t;
                hist_write(t);
            }
        }

        caught = update_objects();
        if (caught && !rewinding) {
            if (!grace) grace = 40;          /* 2 seconds to hit rewind */
            if (--grace == 0 || !energy) return 0;
        }

        render();
        hud();
        text(20, 1, rewinding ? "\x11\x11 REWINDING TIME \x11\x11"
                  : grace     ? "PARADOX!  HOLD B !! "
                              : "                    ");

        if (got == nsh && (px >> 8) == 1 && (py >> 8) == 1) return 1;
        wait_frame(FRAME_VS);
    }
    return 0;
}

#ifndef NO_MAIN
int main(void) {
    uint8_t i;
    for (i = 0; i < VH; ++i) {
        rowoff[i] = (uint16_t)(VY + i) * 80u;
        floor_ch[i] = i < 29 ? ' ' : i < 36 ? 0xFA : i < 43 ? '.' : ',';
    }
    {
        uint16_t j, h;
        for (j = 0; j < 384; ++j) {
            h = (uint16_t)(9216u / (j * 16u + 8u));
            heights[j] = (uint8_t)(h > VH ? VH : h);
        }
    }
    controller_init(PAD_BANK);
    INT_ENABLE = 0;
    sram_probe();

    while (!quit_flag) {
        level = 1;
        memset(VGA_PTR, ' ', VGA_MEM_SIZE);
        message("  E C H O  L A B Y R I N T H", "   press START or SPACE     ");
        while (!quit_flag) {
            if (play_level()) {
                message("      LOOP ESCAPED!         ", "   START: go deeper         ");
                ++level;
            } else {
                if (!quit_flag)
                    message("   YOU CAUGHT YOURSELF      ", "   START: try again         ");
                break;
            }
        }
    }
    c_clear(' ');
    c_gotoxy(0, 0);
    c_puts("Echo Labyrinth exited.\n");
    return 0;
}
#endif