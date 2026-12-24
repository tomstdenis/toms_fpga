/*
 * TIMMY65 TETRIS
 * 7-bag, hold, 3-piece preview, landing ghost, wall kicks, lock delay,
 * combos, back-to-back, exploding line clears, high score kept in QPI SRAM.
 *
 * LEFT/RIGHT move    A rotate right    B rotate left
 * DOWN soft drop     UP hard drop      SELECT hold
 * START pause        SELECT+START quit
 */
#include <stdint.h>
#include <string.h>
#include "timmy65.h"

#define BW 10
#define BH 20
#define FX 30               /* field position, in characters */
#define FY 5
#define NPART 40
#define GHOST 8             /* cell codes: 0 empty, 1..7 piece, 8 ghost */
#define HS_ADDR 0x7FE00UL
#define DUMMY 2u

#define VRAM ((uint8_t *)VGA_MEM_BASE)

static uint8_t board[BH][BW];
static uint8_t view[BH][BW], shown[BH][BW];
static uint8_t cells[7][4][4];          /* [piece][rotation][i] = y<<4 | x */

static uint8_t cur, rot, held, bag[7], bagpos, queue[3];
static int8_t  px, py;
static uint32_t score, best;
static uint16_t lines;
static uint8_t level, combo, b2b, can_hold, over, quit;
static uint8_t fall, lock, resets, das, banner;
static uint16_t rng = 0x1D0F;

static uint8_t pad, pressed;

static uint8_t pn, plife;
static uint16_t ppos[NPART];
static uint8_t psave[NPART];
static int16_t pX[NPART], pY[NPART];    /* 1/16 character */
static int8_t  pdx[NPART], pdy[NPART];

/* 2x2 texture per piece, so each is recognisable in monochrome */
static const uint8_t skin[9][4] = {
    { ' ',  ' ',  ' ',  0xFA },         /* empty, with grid dot */
    { 0xDB, 0xDB, 0xDB, 0xDB },         /* I */
    { 0xC9, 0xBB, 0xC8, 0xBC },         /* O */
    { 0xB2, 0xB2, 0xB2, 0xB2 },         /* T */
    { 0xDA, 0xBF, 0xC0, 0xD9 },         /* S */
    { 0xB1, 0xB1, 0xB1, 0xB1 },         /* Z */
    { 0xDB, 0xDB, 0xB1, 0xB1 },         /* J */
    { '[',  ']',  '[',  ']'  },         /* L */
    { 0xB0, 0xB0, 0xB0, 0xB0 }          /* ghost */
};

static const uint8_t spawn_cells[7][4] = {
    { 0x10, 0x11, 0x12, 0x13 },         /* I */
    { 0x01, 0x02, 0x11, 0x12 },         /* O */
    { 0x01, 0x10, 0x11, 0x12 },         /* T */
    { 0x01, 0x02, 0x10, 0x11 },         /* S */
    { 0x00, 0x01, 0x11, 0x12 },         /* Z */
    { 0x00, 0x10, 0x11, 0x12 },         /* J */
    { 0x02, 0x10, 0x11, 0x12 }          /* L */
};

static const uint8_t gravity[20] =
    { 48,43,38,33,28,23,18,13,8,6,5,5,5,4,4,3,3,3,2,2 };
static const uint16_t points[5] = { 0, 100, 300, 500, 800 };

/* ---------------- text ---------------- */
static void put(uint8_t x, uint8_t y, uint8_t c) {
    VRAM[(uint16_t)y * 80u + x] = c;
}

static void text(uint8_t x, uint8_t y, const char *s) {
    uint8_t *p = VRAM + (uint16_t)y * 80u + x;
    while (*s) *p++ = (uint8_t)*s++;
}

static void number(uint8_t x, uint8_t y, uint32_t v) {   /* 8 wide */
    uint8_t i = 8;
    do {
        put(x + --i, y, (uint8_t)('0' + v % 10u));
        v /= 10u;
    } while (v && i);
    while (i) put(x + --i, y, ' ');
}

static void frame(uint8_t x, uint8_t y, uint8_t w, uint8_t h, const char *title) {
    uint8_t i;
    for (i = 1; i < w - 1; ++i) { put(x + i, y, 0xCD); put(x + i, y + h - 1, 0xCD); }
    for (i = 1; i < h - 1; ++i) { put(x, y + i, 0xBA); put(x + w - 1, y + i, 0xBA); }
    put(x, y, 0xC9); put(x + w - 1, y, 0xBB);
    put(x, y + h - 1, 0xC8); put(x + w - 1, y + h - 1, 0xBC);
    if (*title) text(x + 2, y, title);
}

static void block(uint8_t x, uint8_t y, uint8_t code) {  /* one 2x2 cell */
    uint8_t *p = VRAM + (uint16_t)y * 80u + x;
    p[0] = skin[code][0];  p[1] = skin[code][1];
    p[80] = skin[code][2]; p[81] = skin[code][3];
}

/* ---------------- timing, input ---------------- */
static void vsync(void) {
    INT_PENDING = INT_VGA_VSYNC_MASK;
    while (!(INT_PENDING & INT_VGA_VSYNC_MASK)) { }
}

static void read_pad(void) {
    uint8_t now;
    controller_poll_update(3);
    now = (uint8_t)pad1_state;
    if (now == 0xFF) now = 0;                /* unplugged */
    pressed = now & (uint8_t)~pad;
    pad = now;
    if ((pad & NES_BTN_SELECT) && (pad & NES_BTN_START)) quit = 1;
}

static uint8_t rnd(uint8_t n) {
    rng ^= rng << 7;
    rng ^= rng >> 9;
    rng ^= rng << 8;
    return (uint8_t)(rng % n);
}

/* ---------------- high score ---------------- */
static uint8_t hs[8];

static void load_best(void) {
    qpi_enter_qio(0);
    qpi_read_bytes(0, HS_ADDR, hs, 8, DUMMY);
    if (!memcmp(hs, "TTR1", 4)) memcpy(&best, hs + 4, 4);
}

static void save_best(void) {
    memcpy(hs, "TTR1", 4);
    memcpy(hs + 4, &best, 4);
    qpi_write_bytes(0, HS_ADDR, hs, 8);
}

/* ---------------- pieces ---------------- */
static void build_rotations(void) {
    uint8_t p, r, i, c, n;
    for (p = 0; p < 7; ++p) {
        memcpy(cells[p][0], spawn_cells[p], 4);
        n = p == 0 ? 3 : 2;                  /* box size - 1 */
        for (r = 1; r < 4; ++r)
            for (i = 0; i < 4; ++i) {
                c = cells[p][r - 1][i];
                cells[p][r][i] = p == 1 ? c : (uint8_t)(((c & 15) << 4) | (n - (c >> 4)));
            }
    }
}

static uint8_t collides(uint8_t r, int8_t x, int8_t y) {
    const uint8_t *c = cells[cur][r];
    uint8_t i;
    int8_t cx, cy;
    for (i = 0; i < 4; ++i) {
        cx = x + (int8_t)(c[i] & 15);
        cy = y + (int8_t)(c[i] >> 4);
        if ((uint8_t)cx >= BW || cy >= BH) return 1;
        if (cy >= 0 && board[cy][cx]) return 1;
    }
    return 0;
}

static uint8_t from_bag(void) {
    uint8_t i, j, t;
    if (bagpos >= 7) {
        for (i = 0; i < 7; ++i) bag[i] = i;
        for (i = 6; i; --i) {
            j = rnd(i + 1);
            t = bag[i]; bag[i] = bag[j]; bag[j] = t;
        }
        bagpos = 0;
    }
    return bag[bagpos++];
}

static void preview(uint8_t x, uint8_t y, uint8_t p) {
    uint8_t i;
    for (i = 0; i < 4; ++i) { text(x, y + i, "        "); }
    if (p < 7)
        for (i = 0; i < 4; ++i)
            block(x + (cells[p][0][i] & 15) * 2, y + (cells[p][0][i] >> 4) * 2, p + 1);
}

static void place(uint8_t p) {
    cur = p; rot = 0; px = 3; py = 0;
    fall = lock = resets = 0;
    if (collides(0, px, py)) over = 1;
}

static void next_piece(void) {
    uint8_t p = queue[0];
    queue[0] = queue[1]; queue[1] = queue[2]; queue[2] = from_bag();
    preview(60, 8, queue[0]);
    preview(60, 14, queue[1]);
    preview(60, 20, queue[2]);
    can_hold = 1;
    place(p);
}

static void do_hold(void) {
    uint8_t p = held;
    if (!can_hold) return;
    held = cur;
    preview(14, 8, held);
    if (p < 7) place(p); else next_piece();
    can_hold = 0;
}

/* moving or rotating on the ground postpones the lock, up to 15 times */
static void touched(void) {
    if (lock && resets < 15) { lock = 0; ++resets; }
}

static void shift(int8_t d) {
    if (!collides(rot, px + d, py)) { px += d; touched(); }
}

static void rotate(uint8_t dir) {
    static const int8_t kx[8] = { 0, -1, 1, 0, -1, 1, -2, 2 };
    static const int8_t ky[8] = { 0,  0, 0, -1, -1, -1, 0, 0 };
    uint8_t r = (rot + dir) & 3, k;
    for (k = 0; k < 8; ++k)
        if (!collides(r, px + kx[k], py + ky[k])) {
            rot = r; px += kx[k]; py += ky[k];
            touched();
            return;
        }
}

/* ---------------- drawing ---------------- */
static void draw_field(void) {
    uint8_t r, c, i, code;
    int8_t gy, x, y;

    memcpy(view, board, sizeof view);
    if (!over) {
        gy = py;
        while (!collides(rot, px, gy + 1)) ++gy;
        for (i = 0; i < 4; ++i) {
            x = px + (cells[cur][rot][i] & 15);
            y = gy + (cells[cur][rot][i] >> 4);
            if (y >= 0) view[y][x] = GHOST;
        }
        for (i = 0; i < 4; ++i) {
            x = px + (cells[cur][rot][i] & 15);
            y = py + (cells[cur][rot][i] >> 4);
            if (y >= 0) view[y][x] = cur + 1;
        }
    }
    for (r = 0; r < BH; ++r)
        for (c = 0; c < BW; ++c) {
            code = view[r][c];
            if (code != shown[r][c]) {
                shown[r][c] = code;
                block(FX + c * 2, FY + r * 2, code);
            }
        }
}

static void draw_stats(void) {
    number(12, 16, score);
    number(12, 20, best);
    number(12, 24, lines);
    number(12, 28, level);
}

static void say(const char *s) {             /* 20-wide line under the field */
    text(FX, 47, "                    ");
    text(FX + (uint8_t)((20 - strlen(s)) >> 1), 47, s);
}

static void draw_screen(void) {
    memset(VRAM, ' ', VGA_MEM_SIZE);
    text(31, 1, "\xDB\xB2\xB1 T E T R I S \xB1\xB2\xDB");
    text(34, 2, "- timmy65 -");
    frame(FX - 1, FY - 1, 22, 42, "");
    frame(10, 6, 14, 7, " HOLD ");
    frame(56, 6, 16, 19, " NEXT ");
    text(12, 15, "SCORE"); text(12, 19, "BEST");
    text(12, 23, "LINES"); text(12, 27, "LEVEL");
    text(56, 28, "\x1B \x1A    move");
    text(56, 30, "A / B  rotate");
    text(56, 32, "\x19      soft drop");
    text(56, 34, "\x18      hard drop");
    text(56, 36, "SELECT hold");
    text(56, 38, "START  pause");
    text(56, 40, "SEL+ST quit");
    memset(shown, 0xFF, sizeof shown);
}

/* ---------------- particles ---------------- */
static void erase_particles(void) {
    uint8_t i = pn;
    while (i) { --i; if (ppos[i] < 4000) VRAM[ppos[i]] = psave[i]; ppos[i] = 0xFFFF; }
}

static void draw_particles(void) {
    uint8_t i, x, y;
    if (!plife) { pn = 0; return; }
    --plife;
    for (i = 0; i < pn; ++i) {
        pX[i] += pdx[i]; pY[i] += pdy[i];
        if (!(plife & 3)) ++pdy[i];                  /* gravity */
        x = (uint8_t)(pX[i] >> 4); y = (uint8_t)(pY[i] >> 4);
        if (pX[i] < 0 || pY[i] < 0 || x >= 80 || y >= 50) continue;
        ppos[i] = (uint16_t)y * 80u + x;
        psave[i] = VRAM[ppos[i]];
        VRAM[ppos[i]] = plife > 20 ? 0xFE : plife > 10 ? '*' : 0xFA;
    }
}

static void burst(uint8_t row) {
    uint8_t c;
    for (c = 0; c < 20 && pn < NPART; c += 2, ++pn) {
        pX[pn] = (int16_t)(FX + c) << 4;
        pY[pn] = (int16_t)(FY + row * 2) << 4;
        pdx[pn] = (int8_t)(c - 9) + (int8_t)rnd(9) - 4;
        pdy[pn] = -(int8_t)rnd(14) - 2;
        ppos[pn] = 0xFFFF;
    }
    plife = 32;
}

/* ---------------- locking and line clears ---------------- */
static void clear_lines(void) {
    uint8_t full[4], n = 0, r, c, f, i;
    uint32_t add;

    for (r = 0; r < BH; ++r) {
        for (c = 0; c < BW && board[r][c]; ++c) { }
        if (c == BW) full[n++] = r;
    }
    if (!n) { combo = 0; return; }

    over = 1; draw_field(); over = 0;        /* board without falling piece */
    for (f = 0; f < 16; ++f) {               /* flash */
        vsync();
        if (!(f & 3))
            for (i = 0; i < n; ++i)
                for (c = 0; c < 20; ++c) {
                    put(FX + c, FY + full[i] * 2,     f & 4 ? ' ' : 0xDB);
                    put(FX + c, FY + full[i] * 2 + 1, f & 4 ? ' ' : 0xDB);
                }
    }
    erase_particles(); pn = 0;
    for (i = 0; i < n; ++i) {
        burst(full[i]);
        for (r = full[i]; r; --r) memcpy(board[r], board[r - 1], BW);
        memset(board[0], 0, BW);
        memset(shown[full[i]], 0xFF, BW);    /* force redraw of flashed rows */
    }

    add = (uint32_t)points[n] * level;
    if (n == 4) { if (b2b) add += add >> 1; say(b2b ? "BACK TO BACK!!" : "T E T R I S !"); b2b = 1; }
    else { b2b = 0; say(n == 3 ? "TRIPLE!" : n == 2 ? "DOUBLE" : "SINGLE"); }
    if (combo) { add += (uint32_t)combo * 50u * level; if (n < 4) say("COMBO!"); }
    ++combo;
    score += add;
    lines += n;
    level = (uint8_t)(lines / 10u < 19 ? lines / 10u + 1 : 20);
    banner = 90;
}

static void lock_piece(void) {
    uint8_t i, above = 0;
    int8_t x, y;
    for (i = 0; i < 4; ++i) {
        x = px + (cells[cur][rot][i] & 15);
        y = py + (cells[cur][rot][i] >> 4);
        if (y >= 0) board[y][x] = cur + 1; else above = 1;
    }
    clear_lines();
    if (above) over = 1; else next_piece();
    draw_stats();
}

/* ---------------- game ---------------- */
static void wait_start(void) {
    do { vsync(); rnd(7); read_pad(); } while (!(pressed & NES_BTN_START) && !quit);
}

static void new_game(void) {
    memset(board, 0, sizeof board);
    score = lines = 0;
    level = 1;
    combo = b2b = over = banner = pn = plife = 0;
    held = 7;
    bagpos = 7;
    queue[0] = from_bag(); queue[1] = from_bag(); queue[2] = from_bag();
    draw_screen();
    next_piece();
    draw_stats();
}

static void step(void) {                     /* one 60 Hz frame of play */
    uint8_t dir;

    if (pressed & NES_BTN_SELECT) do_hold();
    if (over) return;
    if (pressed & NES_BTN_A) rotate(1);
    if (pressed & NES_BTN_B) rotate(3);

    dir = pad & (NES_BTN_LEFT | NES_BTN_RIGHT);
    if (dir) {
        if (pressed & dir) das = 0; else ++das;
        if (das == 0 || (das >= 10 && !(das & 1))) shift(dir & NES_BTN_LEFT ? -1 : 1);
        if (das >= 200) das = 10;
    }

    if (pressed & NES_BTN_UP) {              /* hard drop */
        while (!collides(rot, px, py + 1)) { ++py; score += 2; }
        lock_piece();
        return;
    }

    if (collides(rot, px, py + 1)) {
        if (++lock >= 30) lock_piece();
    } else {
        ++fall;
        if ((pad & NES_BTN_DOWN) && fall >= 2) { fall = 0; ++py; ++score; draw_stats(); }
        else if (fall >= gravity[level - 1]) { fall = 0; ++py; }
    }
}

int main(void) {
    uint8_t paused;

    controller_init(3);
    build_rotations();
    load_best();

    draw_screen();
    draw_stats();
    say("PRESS START");
    wait_start();

    while (!quit) {
        new_game();
        paused = 0;
        while (!over && !quit) {
            vsync();
            read_pad();
            if (pressed & NES_BTN_START) {
                paused ^= 1;
                say(paused ? "- PAUSED -" : "");
            }
            if (paused) continue;
            erase_particles();
            step();
            draw_field();
            draw_particles();
            if (banner && !--banner) say("");
        }
        if (quit) break;
        erase_particles();
        if (score > best) { best = score; save_best(); say("NEW HIGH SCORE!"); }
        else say("GAME OVER");
        draw_stats();
        text(FX + 4, 24, "            ");
        text(FX + 4, 25, "  GAME OVER ");
        text(FX + 4, 26, " PRESS START");
        text(FX + 4, 27, "            ");
        wait_start();
    }

    c_clear(' ');
    c_gotoxy(0, 0);
    c_puts("Goodbye!");
    return 0;
}