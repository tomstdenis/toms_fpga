/*
 * main.c - C64-style BASIC environment for timmy65 Tilemode (65C02 / cc65)
 *
 * Statements/Commands:
 *   PRINT / ?   LET (or A=expr)   GOTO   IF expr THEN line/stmt
 *   FOR v=a TO b / NEXT           REM    CLS / HOME
 *   BORDER n    BG n              LIST   RUN   NEW   BYE
 * Functions:
 *   FRE(x)
 *
 * Ctrl-C breaks a running program. BYE returns to text mode.
 */

#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "timmy65.h"

/* ============================================================================
 * C64 Palette (RGB332; adjust if your VGA DAC uses a different bit layout)
 * ============================================================================ */
#define COL_TRANSPARENT  0xE3u
#define COL_C64_BORDER   0x73u  /* Light blue / periwinkle */
#define COL_C64_BG       0x03u  /* Deep C64 blue (try 0x13u if too dark) */
#define COL_C64_TEXT     0x73u  /* Light blue text */

/* ============================================================================
 * Screen Geometry (32x28 visible inside 33x29 tilemap)
 * ============================================================================ */
#define MAP_STRIDE       33u
#define BORDER_X         2u
#define BORDER_Y         2u
#define SCR_COLS         28u
#define SCR_ROWS         24u

/* Use the free 4KB textmode RAM (0xE000..0xEFFF) as our tilemap shadow buffer */
#define SCR_SHADOW       ((uint8_t *)VGA_MEM_BASE)

static uint8_t con_x = 0u;
static uint8_t con_y = 0u;
static uint8_t cursor_vis = 1u;
static uint8_t blink_cnt = 0u;

/* ============================================================================
 * Compact 8x8 C64-Style Uppercase Font (64 tiles, 1bpp, MSB = left pixel)
 * Tile 0  : Space (transparent)
 * Tile 1..26  : A..Z
 * Tile 27..36 : 0..9
 * Tile 37..63 : ! " # $ % & ' ( ) * + , - . / : ; < = > ? [ ] ^ _ @ [block]
 * ============================================================================ */
static const uint8_t font_1bpp[64][8] = {
    /* 0: ' ' */ {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    /* 1: 'A' */ {0x18,0x3C,0x66,0x7E,0x66,0x66,0x66,0x00},
    /* 2: 'B' */ {0x7C,0x66,0x66,0x7C,0x66,0x66,0x7C,0x00},
    /* 3: 'C' */ {0x3C,0x66,0x60,0x60,0x60,0x66,0x3C,0x00},
    /* 4: 'D' */ {0x78,0x6C,0x66,0x66,0x66,0x6C,0x78,0x00},
    /* 5: 'E' */ {0x7E,0x60,0x60,0x78,0x60,0x60,0x7E,0x00},
    /* 6: 'F' */ {0x7E,0x60,0x60,0x78,0x60,0x60,0x60,0x00},
    /* 7: 'G' */ {0x3C,0x66,0x60,0x6E,0x66,0x66,0x3C,0x00},
    /* 8: 'H' */ {0x66,0x66,0x66,0x7E,0x66,0x66,0x66,0x00},
    /* 9: 'I' */ {0x3C,0x18,0x18,0x18,0x18,0x18,0x3C,0x00},
    /*10: 'J' */ {0x1E,0x0C,0x0C,0x0C,0x6C,0x6C,0x38,0x00},
    /*11: 'K' */ {0x66,0x6C,0x78,0x70,0x78,0x6C,0x66,0x00},
    /*12: 'L' */ {0x60,0x60,0x60,0x60,0x60,0x60,0x7E,0x00},
    /*13: 'M' */ {0x63,0x77,0x7F,0x6B,0x63,0x63,0x63,0x00},
    /*14: 'N' */ {0x66,0x76,0x7E,0x7E,0x6E,0x66,0x66,0x00},
    /*15: 'O' */ {0x3C,0x66,0x66,0x66,0x66,0x66,0x3C,0x00},
    /*16: 'P' */ {0x7C,0x66,0x66,0x7C,0x60,0x60,0x60,0x00},
    /*17: 'Q' */ {0x3C,0x66,0x66,0x66,0x6A,0x6C,0x36,0x00},
    /*18: 'R' */ {0x7C,0x66,0x66,0x7C,0x6C,0x66,0x66,0x00},
    /*19: 'S' */ {0x3C,0x66,0x60,0x3C,0x06,0x66,0x3C,0x00},
    /*20: 'T' */ {0x7E,0x18,0x18,0x18,0x18,0x18,0x18,0x00},
    /*21: 'U' */ {0x66,0x66,0x66,0x66,0x66,0x66,0x3C,0x00},
    /*22: 'V' */ {0x66,0x66,0x66,0x66,0x66,0x3C,0x18,0x00},
    /*23: 'W' */ {0x63,0x63,0x63,0x6B,0x7F,0x77,0x63,0x00},
    /*24: 'X' */ {0x66,0x66,0x3C,0x18,0x3C,0x66,0x66,0x00},
    /*25: 'Y' */ {0x66,0x66,0x66,0x3C,0x18,0x18,0x18,0x00},
    /*26: 'Z' */ {0x7E,0x06,0x0C,0x18,0x30,0x60,0x7E,0x00},
    /*27: '0' */ {0x3C,0x66,0x6E,0x76,0x66,0x66,0x3C,0x00},
    /*28: '1' */ {0x18,0x38,0x18,0x18,0x18,0x18,0x7E,0x00},
    /*29: '2' */ {0x3C,0x66,0x06,0x1C,0x30,0x60,0x7E,0x00},
    /*30: '3' */ {0x3C,0x66,0x06,0x1C,0x06,0x66,0x3C,0x00},
    /*31: '4' */ {0x0C,0x1C,0x3C,0x6C,0x7E,0x0C,0x0C,0x00},
    /*32: '5' */ {0x7E,0x60,0x7C,0x06,0x06,0x66,0x3C,0x00},
    /*33: '6' */ {0x3C,0x60,0x7C,0x66,0x66,0x66,0x3C,0x00},
    /*34: '7' */ {0x7E,0x66,0x0C,0x18,0x18,0x18,0x18,0x00},
    /*35: '8' */ {0x3C,0x66,0x66,0x3C,0x66,0x66,0x3C,0x00},
    /*36: '9' */ {0x3C,0x66,0x66,0x3E,0x06,0x0C,0x38,0x00},
    /*37: '!' */ {0x18,0x18,0x18,0x18,0x18,0x00,0x18,0x00},
    /*38: '"' */ {0x66,0x66,0x66,0x00,0x00,0x00,0x00,0x00},
    /*39: '#' */ {0x36,0x36,0x7F,0x36,0x7F,0x36,0x36,0x00},
    /*40: '$' */ {0x18,0x3E,0x60,0x3C,0x06,0x7C,0x18,0x00},
    /*41: '%' */ {0x66,0x6C,0x18,0x30,0x66,0x46,0x00,0x00},
    /*42: '&' */ {0x38,0x6C,0x38,0x76,0xDC,0xCC,0x76,0x00},
    /*43: ''' */ {0x18,0x18,0x30,0x00,0x00,0x00,0x00,0x00},
    /*44: '(' */ {0x0C,0x18,0x30,0x30,0x30,0x18,0x0C,0x00},
    /*45: ')' */ {0x30,0x18,0x0C,0x0C,0x0C,0x18,0x30,0x00},
    /*46: '*' */ {0x00,0x66,0x3C,0xFF,0x3C,0x66,0x00,0x00},
    /*47: '+' */ {0x00,0x18,0x18,0x7E,0x18,0x18,0x00,0x00},
    /*48: ',' */ {0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x30},
    /*49: '-' */ {0x00,0x00,0x00,0x7E,0x00,0x00,0x00,0x00},
    /*50: '.' */ {0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x00},
    /*51: '/' */ {0x06,0x0C,0x18,0x30,0x60,0x40,0x00,0x00},
    /*52: ':' */ {0x00,0x18,0x18,0x00,0x18,0x18,0x00,0x00},
    /*53: ';' */ {0x00,0x18,0x18,0x00,0x18,0x18,0x30,0x00},
    /*54: '<' */ {0x0E,0x18,0x30,0x60,0x30,0x18,0x0E,0x00},
    /*55: '=' */ {0x00,0x00,0x7E,0x00,0x7E,0x00,0x00,0x00},
    /*56: '>' */ {0x70,0x18,0x0C,0x06,0x0C,0x18,0x70,0x00},
    /*57: '?' */ {0x3C,0x66,0x06,0x1C,0x18,0x00,0x18,0x00},
    /*58: '[' */ {0x3C,0x30,0x30,0x30,0x30,0x30,0x3C,0x00},
    /*59: ']' */ {0x3C,0x0C,0x0C,0x0C,0x0C,0x0C,0x3C,0x00},
    /*60: '^' */ {0x18,0x3C,0x66,0x00,0x00,0x00,0x00,0x00},
    /*61: '_' */ {0x00,0x00,0x00,0x00,0x00,0x00,0x7E,0x00},
    /*62: '@' */ {0x3C,0x66,0x6E,0x6A,0x6E,0x60,0x3C,0x00},
    /*63: blk */ {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF}
};

static const char punct_tbl[] = "!\"#$%&'()*+,-./:;<=>?[]^_@";

/* ============================================================================
 * Low-Level VRAM Helpers
 * ============================================================================ */
static void vram_set_addr(uint16_t addr, uint8_t stride) {
    TILE_ADDR_LO = (uint8_t)(addr & 0xFFu);
    TILE_ADDR_HI = (uint8_t)(addr >> 8);
    TILE_ADDR_STRIDE = stride;
}

static void vram_write_byte(uint16_t addr, uint8_t val) {
    vram_set_addr(addr, 1u);
    TILE_DATA = val;
}

static uint8_t ascii_to_tile(char c) {
    uint8_t i;
    if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    if (c >= 'A' && c <= 'Z') return (uint8_t)(1u + (c - 'A'));
    if (c >= '0' && c <= '9') return (uint8_t)(27u + (c - '0'));
    for (i = 0u; punct_tbl[i]; ++i) {
        if (punct_tbl[i] == c) return (uint8_t)(37u + i);
    }
    return 0u;
}

/* ============================================================================
 * Tilemode C64 Video Driver
 * ============================================================================ */
static void c64_set_border_color(uint8_t color) {
    uint8_t i;
    vram_write_byte(VRAM_BG_DEF_COLOR, color);
    /* Fill BG Tile 0 directly so the border is always visible */
    vram_set_addr(VRAM_BG_TILE_ART, 1u);
    for (i = 0u; i < 64u; ++i) TILE_DATA = color;
}

static void c64_set_bg_color(uint8_t color) {
    uint8_t i;
    /* BG Tile 1 = solid inner screen color */
    vram_set_addr((uint16_t)(VRAM_BG_TILE_ART + 64u), 1u);
    for (i = 0u; i < 64u; ++i) TILE_DATA = color;
}

static void c64_update_cursor(uint8_t visible) {
    vram_set_addr(OAM_SLOT_ADDR(0u), 1u);
    TILE_DATA = OAM0_PACK(visible, 0u);
    TILE_DATA = (uint8_t)((BORDER_X + con_x) * 8u);
    TILE_DATA = (uint8_t)((BORDER_Y + con_y) * 8u);
    TILE_DATA = OAM3_PACK(0u, 0u, 0u, 0u, 0u, 1u); /* 8x8, Layer 2 (in front of FG) */
}

static void c64_clear_screen(void) {
    uint8_t r, c;
    for (r = 0u; r < SCR_ROWS; ++r) {
        uint16_t row_vram = (uint16_t)(VRAM_FG_TILE_MAP + (uint16_t)(BORDER_Y + r) * MAP_STRIDE + BORDER_X);
        vram_set_addr(row_vram, 1u);
        for (c = 0u; c < SCR_COLS; ++c) {
            SCR_SHADOW[(uint16_t)r * SCR_COLS + c] = 0u;
            TILE_DATA = 0u;
        }
    }
    con_x = 0u;
    con_y = 0u;
    c64_update_cursor(cursor_vis);
}

static void c64_scroll_up(void) {
    uint8_t r, c;
    uint16_t dst, src;

    for (r = 0u; r < SCR_ROWS - 1u; ++r) {
        dst = (uint16_t)r * SCR_COLS;
        src = (uint16_t)(r + 1u) * SCR_COLS;
        for (c = 0u; c < SCR_COLS; ++c) {
            SCR_SHADOW[dst + c] = SCR_SHADOW[src + c];
        }
    }
    dst = (uint16_t)(SCR_ROWS - 1u) * SCR_COLS;
    for (c = 0u; c < SCR_COLS; ++c) SCR_SHADOW[dst + c] = 0u;

    for (r = 0u; r < SCR_ROWS; ++r) {
        uint16_t row_vram = (uint16_t)(VRAM_FG_TILE_MAP + (uint16_t)(BORDER_Y + r) * MAP_STRIDE + BORDER_X);
        uint16_t base = (uint16_t)r * SCR_COLS;
        vram_set_addr(row_vram, 1u);
        for (c = 0u; c < SCR_COLS; ++c) {
            TILE_DATA = SCR_SHADOW[base + c];
        }
    }
}

static void c64_putc(char ch) {
    if (ch == '\r') return;
    if (ch == '\n') {
        con_x = 0u;
        if (con_y + 1u < SCR_ROWS) ++con_y;
        else c64_scroll_up();
        uart_putc_blocking('\r');
        uart_putc_blocking('\n');
        c64_update_cursor(cursor_vis);
        return;
    }
    if (ch == '\b' || ch == 0x7Fu) {
        if (con_x > 0u) {
            --con_x;
            SCR_SHADOW[(uint16_t)con_y * SCR_COLS + con_x] = 0u;
            vram_write_byte(
                (uint16_t)(VRAM_FG_TILE_MAP + (uint16_t)(BORDER_Y + con_y) * MAP_STRIDE + BORDER_X + con_x),
                0u
            );
            uart_putc_blocking('\b');
            uart_putc_blocking(' ');
            uart_putc_blocking('\b');
            c64_update_cursor(cursor_vis);
        }
        return;
    }

    {
        uint8_t tile = ascii_to_tile(ch);
        SCR_SHADOW[(uint16_t)con_y * SCR_COLS + con_x] = tile;
        vram_write_byte(
            (uint16_t)(VRAM_FG_TILE_MAP + (uint16_t)(BORDER_Y + con_y) * MAP_STRIDE + BORDER_X + con_x),
            tile
        );
        uart_putc_blocking(ch);
    }

    if (++con_x >= SCR_COLS) {
        con_x = 0u;
        if (con_y + 1u < SCR_ROWS) ++con_y;
        else c64_scroll_up();
    }
    c64_update_cursor(cursor_vis);
}

static void c64_puts(const char *s) {
    while (*s) c64_putc(*s++);
}

static void c64_put_u16(uint16_t u) {
    char buf[6];
    uint8_t i = 0u;
    do {
        buf[i++] = (char)('0' + (u % 10u));
        u /= 10u;
    } while (u);
    while (i) c64_putc(buf[--i]);
}

static void c64_put_i16(int16_t v) {
    if (v < 0) {
        c64_putc('-');
        c64_put_u16((uint16_t)(0u - (uint16_t)v));
    } else {
        c64_put_u16((uint16_t)v);
    }
}

static void c64_video_init(void) {
    uint8_t t, r, c;
    uint16_t i;

    VIDEO_CTRL = 0x01u; /* Enter tilemode */
    vram_write_byte(VRAM_LAYER_CTRL, 0x00u);

    /* 1. Upload 64-tile 8x8 font to FG tile art (0x0000..0x0FFF) */
    vram_set_addr(VRAM_FG_TILE_ART, 1u);
    for (t = 0u; t < 64u; ++t) {
        for (r = 0u; r < 8u; ++r) {
            uint8_t bits = font_1bpp[t][r];
            for (c = 0u; c < 8u; ++c) {
                TILE_DATA = (bits & 0x80u) ? COL_C64_TEXT : COL_TRANSPARENT;
                bits <<= 1;
            }
        }
    }

    /* 2. Upload BG Tile 0 (border) and BG Tile 1 (inner screen) */
    c64_set_border_color(COL_C64_BORDER);
    c64_set_bg_color(COL_C64_BG);

    /* 3. Fill BG tilemap: 0 on border, 1 inside 28x24 window */
    vram_set_addr(VRAM_BG_TILE_MAP, 1u);
    for (r = 0u; r < 29u; ++r) {
        for (c = 0u; c < 33u; ++c) {
            uint8_t inside = (r >= BORDER_Y && r < BORDER_Y + SCR_ROWS &&
                              c >= BORDER_X && c < BORDER_X + SCR_COLS);
            TILE_DATA = inside ? 1u : 0u;
        }
    }

    /* 4. Clear entire FG tilemap */
    vram_set_addr(VRAM_FG_TILE_MAP, 1u);
    for (i = 0u; i < 33u * 29u; ++i) TILE_DATA = 0u;

    /* 5. Upload 8x8 solid cursor block to Sprite Art slot 0 (0x3000) */
    vram_set_addr(VRAM_SPR_ART, 1u);
    for (i = 0u; i < 64u; ++i) TILE_DATA = COL_C64_TEXT;

    /* 6. Disable all 64 sprite OAM slots */
    vram_set_addr(VRAM_SPR_OAM, 1u);
    for (i = 0u; i < 256u; ++i) TILE_DATA = 0u;

    /* 7. Reset scroll/offsets */
    vram_write_byte(VRAM_BG_FINE_SCROLL, 0u);
    vram_write_byte(VRAM_BG_OFF_X, 0u);
    vram_write_byte(VRAM_BG_OFF_Y, 0u);
    vram_write_byte(VRAM_FG_FINE_SCROLL, 0u);
    vram_write_byte(VRAM_FG_OFF_X, 0u);
    vram_write_byte(VRAM_FG_OFF_Y, 0u);

    c64_clear_screen();

    /* Enable BG + FG + Sprite Layer 2 (cursor) */
    vram_write_byte(VRAM_LAYER_CTRL, (uint8_t)(LAYER_BG_EN | LAYER_FG_EN | LAYER_SPR2_EN));
}

static void c64_gets(char *buf, uint8_t max_len) {
    uint8_t len = 0u;
    cursor_vis = 1u;
    blink_cnt = 0u;
    c64_update_cursor(1u);

    for (;;) {
        if (INT_PENDING & INT_VGA_VSYNC_MASK) {
            INT_PENDING = INT_VGA_VSYNC_MASK;
            if (++blink_cnt >= 25u) {
                blink_cnt = 0u;
                cursor_vis ^= 1u;
                c64_update_cursor(cursor_vis);
            }
        }
        if (UART_STATUS & UART_STATUS_RX_READY) {
            uint8_t ch = UART_DATA;
            if (ch == '\r' || ch == '\n') {
                c64_update_cursor(0u);
                c64_putc('\n');
                buf[len] = '\0';
                return;
            }
            if ((ch == '\b' || ch == 0x7Fu) && len > 0u) {
                --len;
                c64_putc('\b');
                continue;
            }
            if (ch >= 0x20u && ch < 0x7Fu && len + 1u < max_len) {
                if (ch >= 'a' && ch <= 'z') ch = (uint8_t)(ch - 32u);
                buf[len++] = (char)ch;
                c64_putc((char)ch);
            }
        }
    }
}

/* ============================================================================
 * Minimal C64-Style BASIC Interpreter
 * ============================================================================ */
#define PROG_MAX   4096u
#define LINE_MAX   56u

static uint8_t  prog[PROG_MAX];
static uint16_t prog_end = 2u;
static int16_t  vars[26];
static char     in_buf[LINE_MAX];
static const char *tp;
static uint8_t *next_line;
static uint16_t cur_line;
static uint8_t  running, err_flag, quit_flag;

static uint8_t  for_var;
static int16_t  for_limit;
static uint8_t *for_next_line;
static uint16_t for_line_num;

static void skip_ws(void) { while (*tp == ' ') ++tp; }
static uint8_t is_dig(char c) { return (uint8_t)(c >= '0' && c <= '9'); }
static uint8_t is_alp(char c) { return (uint8_t)(c >= 'A' && c <= 'Z'); }

static uint8_t kw_match(const char *kw) {
    const char *p;
    skip_ws();
    p = tp;
    while (*kw && *p == *kw) { ++p; ++kw; }
    if (*kw == '\0') { tp = p; return 1u; }
    return 0u;
}

static uint16_t parse_u16(void) {
    uint16_t v = 0u;
    skip_ws();
    while (is_dig(*tp)) v = (uint16_t)(v * 10u + (uint16_t)(*tp++ - '0'));
    return v;
}

static int16_t parse_expr(void);

static int16_t parse_factor(void) {
    int16_t v;
    if (kw_match("FRE")) {
        skip_ws();
        if (*tp == '(') {
            ++tp;
            parse_expr();
            skip_ws();
            if (*tp == ')') ++tp;
        }
        return (int16_t)(PROG_MAX - prog_end);
    }
    skip_ws();
    if (is_dig(*tp)) return (int16_t)parse_u16();
    if (is_alp(*tp)) return vars[*tp++ - 'A'];
    if (*tp == '(') {
        ++tp; v = parse_expr();
        skip_ws(); if (*tp == ')') ++tp;
        return v;
    }
    if (*tp == '-') { ++tp; return (int16_t)(-parse_factor()); }
    err_flag = 1u;
    return 0;
}

static int16_t parse_term(void) {
    int16_t l = parse_factor(), r;
    for (;;) {
        skip_ws();
        if (*tp == '*') { ++tp; l = (int16_t)(l * parse_factor()); }
        else if (*tp == '/') {
            ++tp; r = parse_factor();
            if (r == 0) { c64_puts("\n?DIVISION BY ZERO ERROR\n"); err_flag = 1u; return 0; }
            l = (int16_t)(l / r);
        } else return l;
    }
}

static int16_t parse_expr(void) {
    int16_t l = parse_term();
    for (;;) {
        skip_ws();
        if (*tp == '+')      { ++tp; l = (int16_t)(l + parse_term()); }
        else if (*tp == '-') { ++tp; l = (int16_t)(l - parse_term()); }
        else if (*tp == '=') { ++tp; l = (int16_t)(l == parse_term()); }
        else if (*tp == '<') { ++tp; l = (int16_t)(l < parse_term()); }
        else if (*tp == '>') { ++tp; l = (int16_t)(l > parse_term()); }
        else return l;
    }
}

static uint16_t rd_u16(const uint8_t *p) { return (uint16_t)p[0] | ((uint16_t)p[1] << 8); }

static uint8_t *find_line(uint16_t num, uint8_t *exact) {
    uint8_t *p = prog;
    uint16_t ln;
    *exact = 0u;
    while ((ln = rd_u16(p)) != 0u) {
        if (ln >= num) { *exact = (uint8_t)(ln == num); break; }
        p += 3u + p[2];
    }
    return p;
}

static void prog_new(void) {
    uint8_t i;
    prog[0] = prog[1] = 0u;
    prog_end = 2u;
    for (i = 0u; i < 26u; ++i) vars[i] = 0;
}

static void prog_store(uint16_t num, const char *text) {
    uint8_t exact, *pos;
    uint16_t old_sz = 0u, new_sz = 0u, len = 0u, tail;

    while (*text == ' ') ++text;
    len = (uint16_t)strlen(text);
    if (len) { ++len; new_sz = (uint16_t)(3u + len); }

    pos = find_line(num, &exact);
    if (exact) old_sz = (uint16_t)(3u + pos[2]);
    if (prog_end - old_sz + new_sz > PROG_MAX) {
        c64_puts("\n?OUT OF MEMORY ERROR\n");
        return;
    }

    tail = (uint16_t)((prog + prog_end) - (pos + old_sz));
    if (new_sz != old_sz && tail > 0u) {
        memmove(pos + new_sz, pos + old_sz, tail);
    }
    prog_end = (uint16_t)(prog_end - old_sz + new_sz);
    if (new_sz) {
        pos[0] = (uint8_t)num;
        pos[1] = (uint8_t)(num >> 8);
        pos[2] = (uint8_t)len;
        memcpy(pos + 3u, text, len);
    }
}

static void exec_list(void) {
    uint8_t *p = prog;
    uint16_t ln;
    while ((ln = rd_u16(p)) != 0u) {
        c64_put_u16(ln);
        c64_putc(' ');
        c64_puts((const char *)(p + 3u));
        c64_putc('\n');
        p += 3u + p[2];
    }
}

static void exec_print(void) {
    uint8_t nl = 1u;
    for (;;) {
        skip_ws();
        if (!*tp || err_flag) break;
        nl = 1u;
        if (*tp == '"') {
            ++tp;
            while (*tp && *tp != '"') c64_putc(*tp++);
            if (*tp == '"') ++tp;
        } else if (*tp == ';') {
            ++tp; nl = 0u;
        } else {
            int16_t v = parse_expr();
            if (!err_flag) c64_put_i16(v);
        }
    }
    if (nl && !err_flag) c64_putc('\n');
}

static void exec_stmt(void) {
    skip_ws();
    if (!*tp) return;

    if (kw_match("REM")) return;
    if (kw_match("CLS") || kw_match("HOME")) { c64_clear_screen(); return; }
    if (kw_match("NEW")) { prog_new(); running = 0u; return; }
    if (kw_match("BYE")) { quit_flag = 1u; running = 0u; return; }
    if (kw_match("END")) { running = 0u; return; }

    if (kw_match("BORDER")) { c64_set_border_color((uint8_t)parse_expr()); return; }
    if (kw_match("BG"))     { c64_set_bg_color((uint8_t)parse_expr()); return; }
    if (kw_match("LIST"))   { exec_list(); return; }
    if (kw_match("RUN"))    { next_line = prog; running = 1u; return; }
    if (kw_match("PRINT") || kw_match("?")) { exec_print(); return; }

    if (kw_match("GOTO")) {
        uint8_t exact;
        uint8_t *p = find_line((uint16_t)parse_expr(), &exact);
        if (!exact) { c64_puts("\n?UNDEF'D STATEMENT ERROR\n"); err_flag = 1u; return; }
        next_line = p;
        running = 1u;
        return;
    }
    if (kw_match("IF")) {
        int16_t cond = parse_expr();
        if (!kw_match("THEN")) { err_flag = 1u; return; }
        if (cond) {
            skip_ws();
            if (is_dig(*tp)) {
                uint8_t exact;
                uint8_t *p = find_line(parse_u16(), &exact);
                if (exact) { next_line = p; running = 1u; }
            } else {
                exec_stmt();
            }
        }
        return;
    }
    if (kw_match("FOR")) {
        skip_ws();
        if (!is_alp(*tp)) { err_flag = 1u; return; }
        for_var = (uint8_t)(*tp++ - 'A');
        skip_ws(); if (*tp == '=') ++tp;
        vars[for_var] = parse_expr();
        if (!kw_match("TO")) { err_flag = 1u; return; }
        for_limit = parse_expr();
        for_next_line = next_line;
        for_line_num = cur_line;
        return;
    }
    if (kw_match("NEXT")) {
        if (++vars[for_var] <= for_limit) {
            next_line = for_next_line;
            cur_line = for_line_num;
        }
        return;
    }

    kw_match("LET");
    skip_ws();
    if (is_alp(*tp)) {
        uint8_t v = (uint8_t)(*tp++ - 'A');
        skip_ws();
        if (*tp == '=') {
            ++tp;
            vars[v] = parse_expr();
            return;
        }
    }
    c64_puts("\n?SYNTAX ERROR\n");
    err_flag = 1u;
}

/* ============================================================================
 * Main Entry Point
 * ============================================================================ */
int main(void) {
    c64_video_init();
    prog_new();

    /* Classic C64 boot banner */
    c64_puts("\n  **** TIMMY65 BASIC V2 ****\n\n");
    c64_puts(" 32K RAM SYSTEM  ");
    c64_put_u16((uint16_t)(PROG_MAX - prog_end));
    c64_puts(" BASIC\n         BYTES FREE\n\n");
    c64_puts("READY.\n");

    while (!quit_flag) {
        c64_gets(in_buf, LINE_MAX);
        tp = in_buf;
        skip_ws();
        if (!*tp) continue;

        err_flag = 0u;
        running = 0u;
        cur_line = 0u;

        if (is_dig(*tp)) {
            uint16_t ln = parse_u16();
            if (!ln) c64_puts("\n?SYNTAX ERROR\n");
            else prog_store(ln, tp);
            continue;
        }

        next_line = NULL;
        exec_stmt();

        while (running && !err_flag) {
            if ((UART_STATUS & UART_STATUS_RX_READY) && UART_DATA == 0x03u) {
                c64_puts("\nBREAK IN ");
                c64_put_u16(cur_line);
                c64_putc('\n');
                running = 0u;
                break;
            }
            if (!next_line || !rd_u16(next_line)) break;
            cur_line = rd_u16(next_line);
            tp = (const char *)(next_line + 3u);
            next_line += 3u + next_line[2];
            exec_stmt();
        }

        if (!quit_flag) c64_puts("READY.\n");
    }

    /* Restore text mode on BYE */
    VIDEO_CTRL = 0x00u;
    c_clear(' ');
    c_gotoxy(0u, 0u);
    return 0;
}