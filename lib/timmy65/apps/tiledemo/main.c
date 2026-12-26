#include <stdint.h>
#include "timmy65.h"

#define VRAM_SIZE               20480u  /* 0x0000..0x4FFF */
#define TRANSPARENT_PIXEL       0xE3u

#define VRAM_FG_TILE_ART        0x0000u
#define VRAM_BG_TILE_ART        0x1000u
#define VRAM_BG_TILE_MAP        0x2000u
#define VRAM_FG_TILE_MAP        0x2400u
#define VRAM_SPR_OAM            0x2800u
#define VRAM_LAYER_CTRL         0x2900u
#define VRAM_BG_FINE_SCROLL     0x2901u
#define VRAM_BG_DEF_COLOR       0x2902u
#define VRAM_BG_OFF_X           0x2903u
#define VRAM_BG_OFF_Y           0x2904u
#define VRAM_FG_FINE_SCROLL     0x2905u
#define VRAM_FG_DEF_COLOR       0x2906u
#define VRAM_FG_OFF_X           0x2907u
#define VRAM_FG_OFF_Y           0x2908u
#define VRAM_SPR_ART            0x3000u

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

static uint8_t test_pattern(uint16_t addr)
{
    return (uint8_t)((addr ^ (addr >> 8) ^ 0x5Au) & 0xFFu);
}

static uint8_t test_vram_20k(void)
{
    uint16_t addr;
    uint8_t got, exp;

    c_puts("Testing 20KB Tile VRAM...\n");
    uart_puts("Testing 20KB Tile VRAM...\r\n");

    TILE_ADDR_STRIDE = 1;
    vram_set_addr(0x0000u);
    for (addr = 0; addr < VRAM_SIZE; ++addr) {
        TILE_DATA = test_pattern(addr);
    }

    TILE_ADDR_STRIDE = 1;
    vram_set_addr(0x0000u);
    for (addr = 0; addr < VRAM_SIZE; ++addr) {
        got = TILE_DATA;
        exp = test_pattern(addr);
        if (got != exp) {
            c_puts("VRAM FAIL @ ");
            c_put_hex16(addr);
            c_puts(" exp=");
            c_put_hex8(exp);
            c_puts(" got=");
            c_put_hex8(got);
            c_putc('\n');
            uart_puts("VRAM FAIL!\r\n");
            return 0;
        }
    }

    c_puts("VRAM 20KB PASS!\n");
    uart_puts("VRAM 20KB PASS! Press 'q' over UART to exit tilemode.\r\n");
    return 1;
}

static void clear_vram(void)
{
    uint16_t i;
    TILE_ADDR_STRIDE = 1;
    vram_set_addr(0x0000u);
    for (i = 0; i < VRAM_SIZE; ++i) {
        TILE_DATA = 0x00u;
    }
}

static void build_scene(void)
{
    uint8_t x, y, xm, ym;
    uint16_t i;

    clear_vram();

    /* --- BG Tile 0: dark blue grid tile --- */
    TILE_ADDR_STRIDE = 1;
    vram_set_addr(VRAM_BG_TILE_ART + 0u);
    for (y = 0; y < 8; ++y) {
        for (x = 0; x < 8; ++x) {
            TILE_DATA = (x == 0 || y == 0) ? 0x02u : 0x01u;
        }
    }

    /* --- BG Tile 1: RGB332 gradient --- */
    vram_set_addr(VRAM_BG_TILE_ART + 64u);
    for (y = 0; y < 8; ++y) {
        for (x = 0; x < 8; ++x) {
            TILE_DATA = (uint8_t)((x << 5) | (y << 2) | 0x01u);
        }
    }

    /* --- BG Tile 2: dim teal accent --- */
    vram_set_addr(VRAM_BG_TILE_ART + 128u);
    for (y = 0; y < 8; ++y) {
        for (x = 0; x < 8; ++x) {
            if (x == 0 || y == 0) {
                TILE_DATA = 0x0Au;
            } else if (x == 4 && y == 4) {
                TILE_DATA = 0x1Fu;
            } else {
                TILE_DATA = 0x05u;
            }
        }
    }

    /* --- FG Tile 0: fully transparent --- */
    vram_set_addr(VRAM_FG_TILE_ART + 0u);
    for (i = 0; i < 64; ++i) {
        TILE_DATA = TRANSPARENT_PIXEL;
    }

    /* --- FG Tile 1: white/transparent checkerboard --- */
    vram_set_addr(VRAM_FG_TILE_ART + 64u);
    for (y = 0; y < 8; ++y) {
        for (x = 0; x < 8; ++x) {
            TILE_DATA = ((x ^ y) & 1u) ? 0xFFu : TRANSPARENT_PIXEL;
        }
    }

    /* --- BG Tilemap (33 x 29): period-3 X (divides 33 cleanly) + staggered Y --- */
    vram_set_addr(VRAM_BG_TILE_MAP);
    ym = 0;
    for (y = 0; y < 29; ++y) {
        xm = 0;
        for (x = 0; x < 33; ++x) {
            if (xm == 0 && ym == 0) {
                /* Gradient tile at (0,0) of each 3x3 cell */
                TILE_DATA = 1u;
            } else if (xm == 1 && ym == 2) {
                /* Staggered teal accent so col 32 (xm=2) -> col 0 (xm=0) never clashes */
                TILE_DATA = 2u;
            } else {
                TILE_DATA = 0u;
            }
            if (++xm == 3u) xm = 0;
        }
        if (++ym == 3u) ym = 0;
    }

    /* --- FG Tilemap: two vertical columns using stride = 33 --- */
    TILE_ADDR_STRIDE = 33;
    vram_set_addr(VRAM_FG_TILE_MAP + 10u);
    for (y = 0; y < 29; ++y) {
        TILE_DATA = 1u;
    }
    vram_set_addr(VRAM_FG_TILE_MAP + 11u);
    for (y = 0; y < 29; ++y) {
        TILE_DATA = 1u;
    }
    TILE_ADDR_STRIDE = 1;

    /* --- Sprite Art 0 (8x8): bright red/yellow gradient --- */
    vram_set_addr(VRAM_SPR_ART + 0u);
    for (y = 0; y < 8; ++y) {
        for (x = 0; x < 8; ++x) {
            TILE_DATA = (uint8_t)(0xE0u | (y << 2));
        }
    }

    /* --- Sprite Art 1 (16x16 @ index 1 -> +64 bytes): green/cyan box --- */
    vram_set_addr(VRAM_SPR_ART + 64u);
    for (y = 0; y < 16; ++y) {
        for (x = 0; x < 16; ++x) {
            if (x == 0 || x == 15 || y == 0 || y == 15) {
                TILE_DATA = TRANSPARENT_PIXEL;
            } else {
                TILE_DATA = (uint8_t)(((x >> 1) << 5) | ((y >> 1) << 2) | 0x03u);
            }
        }
    }

    /* --- OAM Sprite 0: 8x8, Layer 1 (behind FG) --- */
    vram_set_addr(VRAM_SPR_OAM + 0u);
    TILE_DATA = 0x80u | 0u;
    TILE_DATA = 40u;
    TILE_DATA = 80u;
    TILE_DATA = 0x00u;

    /* --- OAM Sprite 1: 16x16, Layer 2 (in front of FG) --- */
    vram_set_addr(VRAM_SPR_OAM + 4u);
    TILE_DATA = 0x80u | 1u;
    TILE_DATA = 40u;
    TILE_DATA = 112u;
    TILE_DATA = 0x21u;

    /* --- Control registers --- */
    vram_poke(VRAM_BG_DEF_COLOR, 0x01u);
    vram_poke(VRAM_FG_DEF_COLOR, 0x00u);
    vram_poke(VRAM_LAYER_CTRL,   0x0Fu); /* BG + SPR1 + FG + SPR2 */
}

static void wait_vsync(void)
{
    INT_PENDING = INT_VGA_VSYNC_MASK;
    while ((INT_PENDING & INT_VGA_VSYNC_MASK) == 0u) {
        /* wait */
    }
    INT_PENDING = INT_VGA_VSYNC_MASK;
}

int main(void)
{
    uint8_t bg_fx = 0, bg_fy = 0;
    uint8_t bg_cx = 0, bg_cy = 0;
    uint8_t fg_fx = 0, fg_cx = 0;
    uint8_t spr0_x = 20, spr1_x = 20;
    uint8_t frame = 0;
    uint8_t ch;

    VIDEO_CTRL = 0x00u;

    if (!test_vram_20k()) {
        return 1;
    }

    build_scene();
    VIDEO_CTRL = 0x01u;

    for (;;) {
        wait_vsync();
        ++frame;

        /* Scroll BG diagonally every 2 frames */
        if ((frame & 1u) == 0u) {
            if (++bg_fx == 8u) {
                bg_fx = 0;
                if (++bg_cx == 33u) bg_cx = 0;
            }
            if (++bg_fy == 8u) {
                bg_fy = 0;
                if (++bg_cy == 29u) bg_cy = 0;
            }
            vram_poke(VRAM_BG_FINE_SCROLL, (uint8_t)((bg_fy << 3) | bg_fx));
            vram_poke(VRAM_BG_OFF_X, bg_cx);
            vram_poke(VRAM_BG_OFF_Y, bg_cy);
        }

        /* Scroll FG horizontally every 4 frames for parallax */
        if ((frame & 3u) == 0u) {
            if (++fg_fx == 8u) {
                fg_fx = 0;
                if (++fg_cx == 33u) fg_cx = 0;
            }
            vram_poke(VRAM_FG_FINE_SCROLL, fg_fx);
            vram_poke(VRAM_FG_OFF_X, fg_cx);
        }

        /* Sweep both sprites across the FG column */
        spr0_x = (uint8_t)(spr0_x + 1u);
        spr1_x = (uint8_t)(spr1_x + 2u);
        vram_poke(VRAM_SPR_OAM + 1u, spr0_x);
        vram_poke(VRAM_SPR_OAM + 5u, spr1_x);

        if (UART_STATUS & UART_STATUS_RX_READY) {
            ch = UART_DATA;
            if (ch == 'q' || ch == 'Q') {
                break;
            }
        }
    }

    VIDEO_CTRL = 0x00u;
    c_puts("Returned to text mode.\n");
    uart_puts("Returned to text mode.\r\n");
    return 0;
}