/*
 * Timmy65 Tilemode v2 Interactive Test & Demo
 * Target: 65C02 (cc65) + Timmy65 Tilemode v2 Engine
 *         (X8/Y8 clipping, FG/SPR compositing, SAT add/sub, Display ON/OFF)
 *
 * Controls (NES Controller on NES_BANK):
 *   SELECT         : Cycle target (BG -> SPR1 -> FG -> SPR2 -> SAT -> COMP -> DISP)
 *   D-PAD          : BG/FG/SPR = Scroll or move (supports negative X/Y)
 *                    SAT       = LEFT/RIGHT step sat_add, UP/DOWN step sat_sub
 *                    COMP      = LEFT/RIGHT step FG comp, UP=SPR1 comp, DOWN=SPR2 comp
 *   START          : BG/FG/SPR = Toggle active layer ON/OFF
 *                    SAT       = Toggle order (ADD->SUB vs SUB->ADD)
 *                    COMP      = Cycle FG compositing (COPY/BLEND/SATADD/SATSUB/MIXED)
 *                    DISP      = Toggle display ON/OFF (VIDEO_CTRL[1])
 *   A              : BG/FG/SPR = Cycle X/Y flip (NONE -> X -> Y -> XY)
 *                    SAT       = Next sat_add preset
 *                    COMP      = Cycle SPR1 compositing (COPY/BLEND/SATADD/SATSUB)
 *                    DISP      = Toggle display ON/OFF
 *   B              : SPR1/SPR2 = Toggle 8x8 / 16x16
 *                    BG        = Cycle BG_DEF_COLOR
 *                    FG        = Toggle FG tile density
 *                    SAT       = Next sat_sub preset
 *                    COMP      = Cycle SPR2 compositing (COPY/BLEND/SATADD/SATSUB)
 *                    DISP      = Toggle display ON/OFF
 *   SELECT + START : Quit to text mode (or 'q' / 'Q' over UART)
 *   UART 'c' / 'C' : Cycle compositing for active target (FG / SPR1 / SPR2)
 *   UART 'd' / 'D' : Toggle display ON/OFF at any time
 */

#include <stdint.h>
#include "timmy65.h"

/* ============================================================================
 * Configuration
 * ============================================================================ */
#define NES_BANK            3u

/* RGB332 Colors (0xE3 = hardware transparent) */
#define COL_TRANS           TRANSPARENT_PIXEL
#define COL_BLACK           0x00u
#define COL_NAVY            0x02u
#define COL_DBLUE           0x06u
#define COL_BLUE            0x13u
#define COL_CYAN            0x1Fu
#define COL_WHITE           0xFFu
#define COL_RED             0xE0u
#define COL_DRED            0x60u
#define COL_ORG             0xF0u
#define COL_YEL             0xFCu
#define COL_GOLD            0xD4u
#define COL_GRN             0x1Cu
#define COL_LGRN            0x7Du
#define COL_PINK            0xEAu
#define COL_PURP            0x8Bu

/* Sprite art slots (64-byte aligned; 16x16 takes 4 slots) */
#define ART_SPR1_8          0u
#define ART_SPR2_8          1u
#define ART_SPR1_16         4u
#define ART_SPR2_16         8u

/* Target IDs (0..4 map 1:1 to layer_ctrl bits 0..4) */
#define TGT_BG              0u
#define TGT_SPR1            1u
#define TGT_FG              2u
#define TGT_SPR2            3u
#define TGT_SAT             4u
#define TGT_COMP            5u
#define TGT_DISP            6u
#define TGT_COUNT           7u

/* Compositing mode counts */
#define COMP_SPR_COUNT      4u      /* COPY, BLEND, SATADD, SATSUB */
#define COMP_FG_MIXED       4u      /* Per-tile (x + y) & 3 test pattern */
#define COMP_FG_COUNT       5u

#define SAT_PRESET_COUNT    12u

/* ============================================================================
 * Demo State
 * ============================================================================ */
static uint8_t target;
static uint8_t layer_ctrl;
static uint8_t display_off;

/* BG state */
static uint16_t bg_sx, bg_sy;     /* 0..263, 0..231 */
static uint8_t  bg_flip;          /* bit0=fx, bit1=fy */
static uint8_t  bg_def_idx;

/* FG state */
static uint16_t fg_sx, fg_sy;     /* 0..263, 0..231 */
static uint8_t  fg_flip;          /* bit0=fx, bit1=fy */
static uint8_t  fg_dense;
static uint8_t  fg_comp;          /* 0..3 = uniform mode, 4 = mixed */

/* Sprite Layer 1 & Layer 2 state */
static int16_t  spr_x[2];
static int16_t  spr_y[2];
static uint8_t  spr_flip[2];      /* bit0=fx, bit1=fy */
static uint8_t  spr_size16[2];    /* 0=8x8, 1=16x16 */
static uint8_t  spr_comp[2];      /* 0..3 */

/* Saturated add/sub state */
static uint8_t  sat_add_idx;
static uint8_t  sat_sub_idx;

static const uint8_t bg_def_colors[3] = { COL_NAVY, COL_DRED, COL_BLACK };

static const uint8_t fg_attr_bits[4] = {
    TILE_ATTR_COMP_COPY,
    TILE_ATTR_COMP_BLEND,
    TILE_ATTR_COMP_SATADD,
    TILE_ATTR_COMP_SATSUB
};

static const uint8_t oam_comp_bits[4] = {
    OAM3_COMP_COPY,
    OAM3_COMP_BLEND,
    OAM3_COMP_SATADD,
    OAM3_COMP_SATSUB
};

static const char *comp_names[COMP_FG_COUNT] = {
    "COPY", "BLEND", "SATADD", "SATSUB", "MIXED"
};

static const uint8_t sat_presets[SAT_PRESET_COUNT] = {
    0x00u,  /* NOP (0,0,0) */
    0x25u,  /* +1/+1/+1 */
    0x49u,  /* +2/+2/+1 */
    0x6Du,  /* +3/+3/+1 */
    0x92u,  /* +4/+4/+2 */
    0xFFu,  /* MAX (7,7,3) */
    0x60u,  /* RED mid (3,0,0) */
    0xE0u,  /* RED max (7,0,0) */
    0x0Cu,  /* GRN mid (0,3,0) */
    0x1Cu,  /* GRN max (0,7,0) */
    0x03u,  /* BLU max (0,0,3) */
    0xFCu   /* YEL max (7,7,0) */
};

static const char *sat_names[SAT_PRESET_COUNT] = {
    "NOP", "STEP1", "STEP2", "STEP3", "STEP4", "FULL",
    "R_MID", "R_MAX", "G_MID", "G_MAX", "B_MAX", "Y_MAX"
};

/* ============================================================================
 * Helpers: UART, VRAM, VSync, Input
 * ============================================================================ */
static void uart_puts(const char *s) {
    while (*s) {
        uart_putc_blocking(*s++);
    }
}

static void uart_put_hex8(uint8_t v) {
    static const char hex[16] = "0123456789ABCDEF";
    uart_putc_blocking(hex[(v >> 4) & 0x0Fu]);
    uart_putc_blocking(hex[v & 0x0Fu]);
}

static void uart_put_i16(int16_t v) {
    char buf[7];
    uint8_t i = 0u;
    uint16_t mag;

    if (v < 0) {
        uart_putc_blocking('-');
        mag = (uint16_t)(-v);
    } else {
        mag = (uint16_t)v;
    }
    if (mag == 0u) {
        uart_putc_blocking('0');
        return;
    }
    while (mag > 0u) {
        buf[i++] = (char)('0' + (mag % 10u));
        mag /= 10u;
    }
    while (i > 0u) {
        uart_putc_blocking(buf[--i]);
    }
}

static void vram_set_addr(uint16_t addr, uint8_t stride) {
    TILE_ADDR_LO     = (uint8_t)(addr & 0xFFu);
    TILE_ADDR_HI     = (uint8_t)(addr >> 8);
    TILE_ADDR_STRIDE = stride;
}

static void wait_vsync(void) {
    while (!(INT_PENDING & INT_VGA_VSYNC_MASK)) {
    }
    INT_PENDING = INT_VGA_VSYNC_MASK;
}

static void delay_frame_approx(void) {
    volatile uint16_t d;
    for (d = 0; d < 8000u; ++d) {
    }
}

static void apply_video_ctrl(void) {
    VIDEO_CTRL = (uint8_t)(VIDEO_CTRL_TILEMODE_MASK |
                           (display_off ? VIDEO_CTRL_DISPLAYOFF_MASK : 0u));
}

static uint8_t btn_edge(uint16_t mask) {
    return ((pad1_state & mask) && !(pad1_prev & mask)) ? 1u : 0u;
}

static void print_status(void) {
    static const char *names[TGT_COUNT] = {
        "BG  ", "SPR1", "FG  ", "SPR2", "SAT ", "COMP", "DISP"
    };
    static const char *flips[4] = { "NONE", "X", "Y", "XY" };

    uart_puts("[");
    uart_puts(names[target]);
    uart_puts("] ");

    if (target == TGT_DISP) {
        uart_puts("DISPLAY=");
        uart_puts(display_off ? "OFF" : "ON");
        uart_puts("\r\n");
        return;
    }

    if (target == TGT_COMP) {
        uart_puts("FG=");
        uart_puts(comp_names[fg_comp]);
        uart_puts(" SPR1=");
        uart_puts(comp_names[spr_comp[0]]);
        uart_puts(" SPR2=");
        uart_puts(comp_names[spr_comp[1]]);
        uart_puts("\r\n");
        return;
    }

    if (target == TGT_SAT) {
        uart_puts("ORDER=");
        uart_puts((layer_ctrl & LAYER_SAT_ORDER) ? "ADD->SUB" : "SUB->ADD");
        uart_puts(" ADD=0x");
        uart_put_hex8(sat_presets[sat_add_idx]);
        uart_putc_blocking('(');
        uart_puts(sat_names[sat_add_idx]);
        uart_puts(") SUB=0x");
        uart_put_hex8(sat_presets[sat_sub_idx]);
        uart_putc_blocking('(');
        uart_puts(sat_names[sat_sub_idx]);
        uart_puts(")\r\n");
        return;
    }

    uart_puts("EN=");
    uart_putc_blocking(((layer_ctrl >> target) & 1u) ? '1' : '0');

    if (target == TGT_BG) {
        uart_puts(" SCROLL=(");
        uart_put_i16((int16_t)bg_sx);
        uart_putc_blocking(',');
        uart_put_i16((int16_t)bg_sy);
        uart_puts(") FLIP=");
        uart_puts(flips[bg_flip & 3u]);
        uart_puts(" DEF=");
        uart_put_i16((int16_t)bg_def_idx);
    } else if (target == TGT_FG) {
        uart_puts(" SCROLL=(");
        uart_put_i16((int16_t)fg_sx);
        uart_putc_blocking(',');
        uart_put_i16((int16_t)fg_sy);
        uart_puts(") FLIP=");
        uart_puts(flips[fg_flip & 3u]);
        uart_puts(" DENSE=");
        uart_putc_blocking(fg_dense ? '1' : '0');
        uart_puts(" COMP=");
        uart_puts(comp_names[fg_comp]);
    } else {
        uint8_t s = (target == TGT_SPR1) ? 0u : 1u;
        uart_puts(" POS=(");
        uart_put_i16(spr_x[s]);
        uart_putc_blocking(',');
        uart_put_i16(spr_y[s]);
        uart_puts(") FLIP=");
        uart_puts(flips[spr_flip[s] & 3u]);
        uart_puts(" SIZE=");
        uart_puts(spr_size16[s] ? "16x16" : "8x8");
        uart_puts(" COMP=");
        uart_puts(comp_names[spr_comp[s]]);
    }
    uart_puts("\r\n");
}

/* ============================================================================
 * Asset Generation (Asymmetric so X/Y flips & clipping are unmistakable)
 * ============================================================================ */
static void load_assets(void) {
    uint8_t y, x;

    /* --- BG Tile 0: Dark blue tile with asymmetric cyan 'L' + 0xE3 corner --- */
    vram_set_addr(VRAM_BG_TILE_ART, 1u);
    for (y = 0; y < 8u; ++y) {
        for (x = 0; x < 8u; ++x) {
            uint8_t col = COL_DBLUE;
            if (x == 1u && y >= 1u && y <= 5u)      col = COL_CYAN;
            else if (y == 1u && x >= 1u && x <= 4u) col = COL_WHITE;
            else if (x >= 5u && y >= 5u)            col = COL_TRANS; /* shows BG_DEF_COLOR */
            TILE_DATA = col;
        }
    }

    /* --- BG Tile 1: Subtle grid tile --- */
    vram_set_addr((uint16_t)(VRAM_BG_TILE_ART + 64u), 1u);
    for (y = 0; y < 8u; ++y) {
        for (x = 0; x < 8u; ++x) {
            TILE_DATA = (x == 0u || y == 0u) ? COL_BLUE : COL_NAVY;
        }
    }

    /* --- FG Tile 0: Fully transparent --- */
    vram_set_addr(VRAM_FG_TILE_ART, 1u);
    for (y = 0; y < 64u; ++y) {
        TILE_DATA = COL_TRANS;
    }

    /* --- FG Tile 1: Asymmetric 'F' glyph with red top-left marker --- */
    vram_set_addr((uint16_t)(VRAM_FG_TILE_ART + 64u), 1u);
    for (y = 0; y < 8u; ++y) {
        for (x = 0; x < 8u; ++x) {
            uint8_t col = COL_TRANS;
            if (x == 1u && y == 1u)                 col = COL_RED;
            else if (x == 1u && y >= 2u && y <= 6u) col = COL_YEL;
            else if (y == 1u && x >= 2u && x <= 6u) col = COL_YEL;
            else if (y == 3u && x >= 2u && x <= 4u) col = COL_GOLD;
            TILE_DATA = col;
        }
    }

    /* --- SPR1 8x8 (slot 0): Green/yellow gradient + white top-left arrow --- */
    vram_set_addr((uint16_t)(VRAM_SPR_ART + ((uint16_t)ART_SPR1_8 << 6)), 1u);
    for (y = 0; y < 8u; ++y) {
        for (x = 0; x < 8u; ++x) {
            uint8_t col;
            if (x == 0u && y == 0u)               col = COL_RED;
            else if ((x < 3u && y == 0u) || (y < 3u && x == 0u)) col = COL_WHITE;
            else if (x == 7u && y == 7u)          col = COL_TRANS;
            else                                  col = (uint8_t)(((y >> 1) << 5) | ((x >> 1) << 2) | 0x1Cu);
            TILE_DATA = col;
        }
    }

    /* --- SPR2 8x8 (slot 1): Pink/purple asymmetric arrow --- */
    vram_set_addr((uint16_t)(VRAM_SPR_ART + ((uint16_t)ART_SPR2_8 << 6)), 1u);
    for (y = 0; y < 8u; ++y) {
        for (x = 0; x < 8u; ++x) {
            uint8_t col = COL_TRANS;
            if (x == 1u && y == 1u)                 col = COL_YEL;
            else if (x >= 1u && x <= 6u && y >= 1u && y <= 6u) {
                col = (x < y) ? COL_PURP : COL_PINK;
            }
            TILE_DATA = col;
        }
    }

    /* --- SPR1 16x16 (slot 4): Cyan/white asymmetric block w/ colored corners --- */
    vram_set_addr((uint16_t)(VRAM_SPR_ART + ((uint16_t)ART_SPR1_16 << 6)), 1u);
    for (y = 0; y < 16u; ++y) {
        for (x = 0; x < 16u; ++x) {
            uint8_t col = COL_TRANS;
            if (x >= 1u && x <= 14u && y >= 1u && y <= 14u) {
                if (x < 4u && y < 4u)           col = COL_RED;    /* top-left */
                else if (x > 11u && y < 4u)     col = COL_YEL;    /* top-right */
                else if (x < 4u && y > 11u)     col = COL_LGRN;   /* bottom-left */
                else if (x == 1u || x == 14u || y == 1u || y == 14u) col = COL_WHITE;
                else                            col = COL_CYAN;
            }
            TILE_DATA = col;
        }
    }

    /* --- SPR2 16x16 (slot 8): Orange/gold asymmetric chevron --- */
    vram_set_addr((uint16_t)(VRAM_SPR_ART + ((uint16_t)ART_SPR2_16 << 6)), 1u);
    for (y = 0; y < 16u; ++y) {
        for (x = 0; x < 16u; ++x) {
            uint8_t col = COL_TRANS;
            if (x >= 2u && x <= 13u && y >= 2u && y <= 13u) {
                if (x < 5u && y < 5u)           col = COL_WHITE;  /* top-left */
                else if (x > 10u && y > 10u)    col = COL_TRANS;  /* notch */
                else if (x == 2u || y == 2u)    col = COL_YEL;
                else                            col = COL_ORG;
            }
            TILE_DATA = col;
        }
    }
}

/* ============================================================================
 * Tilemap, Attribute Map & Hardware Register Updates
 * ============================================================================ */
static void rebuild_bg_map(void) {
    uint8_t y, x;
    uint8_t fx = bg_flip & 1u;
    uint8_t fy = (bg_flip >> 1) & 1u;

    vram_set_addr(VRAM_BG_TILE_MAP, 1u);
    for (y = 0; y < 29u; ++y) {
        for (x = 0; x < 33u; ++x) {
            uint8_t idx = ((x ^ y) & 1u) ? 1u : 0u;
            TILE_DATA = TILE_PACK(idx, fx, fy);
        }
    }
}

static void rebuild_fg_map(void) {
    uint8_t y, x;
    uint8_t fx = fg_flip & 1u;
    uint8_t fy = (fg_flip >> 1) & 1u;

    vram_set_addr(VRAM_FG_TILE_MAP, 1u);
    for (y = 0; y < 29u; ++y) {
        for (x = 0; x < 33u; ++x) {
            uint8_t show = fg_dense ? (((x & 1u) == 0u) && ((y & 1u) == 0u))
                                    : (((x & 3u) == 0u) && ((y & 3u) == 0u));
            TILE_DATA = show ? TILE_PACK(1u, fx, fy) : 0u;
        }
    }
}

static void rebuild_fg_attr(void) {
    uint8_t y, x;

    vram_set_addr(VRAM_FG_TILE_ATTR, 1u);
    for (y = 0; y < 29u; ++y) {
        for (x = 0; x < 33u; ++x) {
            if (fg_comp == COMP_FG_MIXED) {
                TILE_DATA = fg_attr_bits[(x + y) & 3u];
            } else {
                TILE_DATA = fg_attr_bits[fg_comp & 3u];
            }
        }
    }
}

static void write_oam_slot(uint8_t slot, uint8_t art, int16_t x, int16_t y,
                           uint8_t size16, uint8_t flip, uint8_t layer2,
                           uint8_t comp) {
    uint8_t oam3 = OAM3_PACK(size16,
                             (flip & 1u),
                             ((flip >> 1) & 1u),
                             (x < 0),
                             (y < 0),
                             layer2,
                             oam_comp_bits[comp & 3u]);

    vram_set_addr(OAM_SLOT_ADDR(slot), 1u);
    TILE_DATA = OAM0_PACK(1u, art);
    TILE_DATA = (uint8_t)(x & 0xFF);
    TILE_DATA = (uint8_t)(y & 0xFF);
    TILE_DATA = oam3;
}

static void sync_hw_regs(void) {
    /* 0x2900..0x290A: Layer control, BG/FG scroll & offsets, SAT add/sub */
    vram_set_addr(VRAM_LAYER_CTRL, 1u);
    TILE_DATA = layer_ctrl;
    TILE_DATA = FINE_SCROLL_PACK((uint8_t)(bg_sx & 7u), (uint8_t)(bg_sy & 7u));
    TILE_DATA = bg_def_colors[bg_def_idx];
    TILE_DATA = (uint8_t)(bg_sx >> 3);
    TILE_DATA = (uint8_t)(bg_sy >> 3);
    TILE_DATA = FINE_SCROLL_PACK((uint8_t)(fg_sx & 7u), (uint8_t)(fg_sy & 7u));
    TILE_DATA = COL_TRANS;
    TILE_DATA = (uint8_t)(fg_sx >> 3);
    TILE_DATA = (uint8_t)(fg_sy >> 3);
    TILE_DATA = sat_presets[sat_add_idx];   /* 0x2909: VRAM_BG_SAT_ADD */
    TILE_DATA = sat_presets[sat_sub_idx];   /* 0x290A: VRAM_BG_SAT_SUB */

    /* Update OAM slot 0 (SPR1) and slot 1 (SPR2) */
    write_oam_slot(0u,
                   spr_size16[0] ? ART_SPR1_16 : ART_SPR1_8,
                   spr_x[0], spr_y[0], spr_size16[0], spr_flip[0], 0u, spr_comp[0]);
    write_oam_slot(1u,
                   spr_size16[1] ? ART_SPR2_16 : ART_SPR2_8,
                   spr_x[1], spr_y[1], spr_size16[1], spr_flip[1], 1u, spr_comp[1]);
}

/* ============================================================================
 * Main
 * ============================================================================ */
int main(void) {
    uint8_t i;

    target      = TGT_COMP;
    layer_ctrl  = (uint8_t)(LAYER_ALL_EN | LAYER_SAT_ORDER);
    display_off = 0u;

    bg_sx = 0u; bg_sy = 0u; bg_flip = 0u; bg_def_idx = 0u;
    fg_sx = 0u; fg_sy = 0u; fg_flip = 0u; fg_dense   = 0u; fg_comp = 0u;

    spr_x[0] = 64;  spr_y[0] = 64;  spr_flip[0] = 0u; spr_size16[0] = 1u; spr_comp[0] = 0u;
    spr_x[1] = 120; spr_y[1] = 96;  spr_flip[1] = 0u; spr_size16[1] = 1u; spr_comp[1] = 0u;

    sat_add_idx = 0u;
    sat_sub_idx = 0u;

    controller_init(NES_BANK);
    apply_video_ctrl();

    load_assets();
    rebuild_bg_map();
    rebuild_fg_map();
    rebuild_fg_attr();

    /* Clear all 64 OAM slots */
    vram_set_addr(VRAM_SPR_OAM, 1u);
    for (i = 0; i < 255u; ++i) {
        TILE_DATA = 0u;
    }
    TILE_DATA = 0u;

    sync_hw_regs();

    uart_puts("\r\n=== TIMMY65 TILEMODE V2 DEMO ===\r\n");
    uart_puts("SELECT: Target (BG/SPR1/FG/SPR2/SAT/COMP/DISP) | START: Enable/Order/FG Comp/Disp\r\n");
    uart_puts("A: Flip/SAT_ADD/SPR1 Comp | B: Opt/SAT_SUB/SPR2 Comp | 'c': Comp | 'd': Disp | SEL+ST/'q': Quit\r\n");
    print_status();

    INT_PENDING = INT_VGA_VSYNC_MASK;

    while (1) {
        uint8_t dirty_status = 0u;

        if (display_off) {
            delay_frame_approx();
        } else {
            wait_vsync();
        }
        sync_hw_regs();

        controller_poll_update(NES_BANK);
        if ((pad1_state & (NES_BTN_SELECT | NES_BTN_START)) ==
            (NES_BTN_SELECT | NES_BTN_START)) {
            break;
        }

        /* UART commands: 'q'/'Q' = quit, 'd'/'D' = display, 'c'/'C' = cycle comp */
        if (UART_STATUS & UART_STATUS_RX_READY) {
            uint8_t c = UART_DATA;
            if (c == 'q' || c == 'Q') {
                break;
            }
            if (c == 'd' || c == 'D') {
                display_off ^= 1u;
                apply_video_ctrl();
                uart_puts("[DISP] DISPLAY=");
                uart_puts(display_off ? "OFF\r\n" : "ON\r\n");
            }
            if (c == 'c' || c == 'C') {
                if (target == TGT_FG || target == TGT_COMP) {
                    fg_comp = (fg_comp + 1u >= COMP_FG_COUNT) ? 0u : (uint8_t)(fg_comp + 1u);
                    rebuild_fg_attr();
                    dirty_status = 1u;
                } else if (target == TGT_SPR1) {
                    spr_comp[0] = (uint8_t)((spr_comp[0] + 1u) & 3u);
                    dirty_status = 1u;
                } else if (target == TGT_SPR2) {
                    spr_comp[1] = (uint8_t)((spr_comp[1] + 1u) & 3u);
                    dirty_status = 1u;
                }
            }
        }

        /* SELECT: cycle target */
        if (btn_edge(NES_BTN_SELECT)) {
            target = (uint8_t)(target + 1u);
            if (target >= TGT_COUNT) {
                target = 0u;
            }
            dirty_status = 1u;
        }

        /* START: toggle layer enable (0..3), sat_order (4), FG comp (5), or display (6) */
        if (btn_edge(NES_BTN_START)) {
            if (target == TGT_DISP) {
                display_off ^= 1u;
                apply_video_ctrl();
            } else if (target == TGT_COMP) {
                fg_comp = (fg_comp + 1u >= COMP_FG_COUNT) ? 0u : (uint8_t)(fg_comp + 1u);
                rebuild_fg_attr();
            } else {
                layer_ctrl ^= (uint8_t)(1u << target);
            }
            dirty_status = 1u;
        }

        /* A: cycle X/Y flip, next sat_add preset, SPR1 comp, or toggle display */
        if (btn_edge(NES_BTN_A)) {
            if (target == TGT_BG) {
                bg_flip = (uint8_t)((bg_flip + 1u) & 3u);
                rebuild_bg_map();
            } else if (target == TGT_FG) {
                fg_flip = (uint8_t)((fg_flip + 1u) & 3u);
                rebuild_fg_map();
            } else if (target == TGT_SAT) {
                sat_add_idx = (uint8_t)(sat_add_idx + 1u);
                if (sat_add_idx >= SAT_PRESET_COUNT) {
                    sat_add_idx = 0u;
                }
            } else if (target == TGT_COMP) {
                spr_comp[0] = (uint8_t)((spr_comp[0] + 1u) & 3u);
            } else if (target == TGT_DISP) {
                display_off ^= 1u;
                apply_video_ctrl();
            } else {
                uint8_t s = (target == TGT_SPR1) ? 0u : 1u;
                spr_flip[s] = (uint8_t)((spr_flip[s] + 1u) & 3u);
            }
            dirty_status = 1u;
        }

        /* B: context option (size / def color / density / sat_sub / SPR2 comp / display) */
        if (btn_edge(NES_BTN_B)) {
            if (target == TGT_BG) {
                bg_def_idx = (uint8_t)((bg_def_idx + 1u) % 3u);
            } else if (target == TGT_FG) {
                fg_dense ^= 1u;
                rebuild_fg_map();
            } else if (target == TGT_SAT) {
                sat_sub_idx = (uint8_t)(sat_sub_idx + 1u);
                if (sat_sub_idx >= SAT_PRESET_COUNT) {
                    sat_sub_idx = 0u;
                }
            } else if (target == TGT_COMP) {
                spr_comp[1] = (uint8_t)((spr_comp[1] + 1u) & 3u);
            } else if (target == TGT_DISP) {
                display_off ^= 1u;
                apply_video_ctrl();
            } else {
                uint8_t s = (target == TGT_SPR1) ? 0u : 1u;
                spr_size16[s] ^= 1u;
            }
            dirty_status = 1u;
        }

        /* D-PAD: move, scroll, step SAT presets, or step COMP modes */
        if (target == TGT_BG) {
            if (pad1_state & NES_BTN_LEFT)  bg_sx = (bg_sx == 0u)   ? 263u : (bg_sx - 1u);
            if (pad1_state & NES_BTN_RIGHT) bg_sx = (bg_sx == 263u) ? 0u   : (bg_sx + 1u);
            if (pad1_state & NES_BTN_UP)    bg_sy = (bg_sy == 0u)   ? 231u : (bg_sy - 1u);
            if (pad1_state & NES_BTN_DOWN)  bg_sy = (bg_sy == 231u) ? 0u   : (bg_sy + 1u);
        } else if (target == TGT_FG) {
            if (pad1_state & NES_BTN_LEFT)  fg_sx = (fg_sx == 0u)   ? 263u : (fg_sx - 1u);
            if (pad1_state & NES_BTN_RIGHT) fg_sx = (fg_sx == 263u) ? 0u   : (fg_sx + 1u);
            if (pad1_state & NES_BTN_UP)    fg_sy = (fg_sy == 0u)   ? 231u : (fg_sy - 1u);
            if (pad1_state & NES_BTN_DOWN)  fg_sy = (fg_sy == 231u) ? 0u   : (fg_sy + 1u);
        } else if (target == TGT_SAT) {
            if (btn_edge(NES_BTN_RIGHT)) {
                sat_add_idx = (sat_add_idx + 1u >= SAT_PRESET_COUNT) ? 0u : (uint8_t)(sat_add_idx + 1u);
                dirty_status = 1u;
            }
            if (btn_edge(NES_BTN_LEFT)) {
                sat_add_idx = (sat_add_idx == 0u) ? (uint8_t)(SAT_PRESET_COUNT - 1u) : (uint8_t)(sat_add_idx - 1u);
                dirty_status = 1u;
            }
            if (btn_edge(NES_BTN_UP)) {
                sat_sub_idx = (sat_sub_idx + 1u >= SAT_PRESET_COUNT) ? 0u : (uint8_t)(sat_sub_idx + 1u);
                dirty_status = 1u;
            }
            if (btn_edge(NES_BTN_DOWN)) {
                sat_sub_idx = (sat_sub_idx == 0u) ? (uint8_t)(SAT_PRESET_COUNT - 1u) : (uint8_t)(sat_sub_idx - 1u);
                dirty_status = 1u;
            }
        } else if (target == TGT_COMP) {
            if (btn_edge(NES_BTN_RIGHT)) {
                fg_comp = (fg_comp + 1u >= COMP_FG_COUNT) ? 0u : (uint8_t)(fg_comp + 1u);
                rebuild_fg_attr();
                dirty_status = 1u;
            }
            if (btn_edge(NES_BTN_LEFT)) {
                fg_comp = (fg_comp == 0u) ? (uint8_t)(COMP_FG_COUNT - 1u) : (uint8_t)(fg_comp - 1u);
                rebuild_fg_attr();
                dirty_status = 1u;
            }
            if (btn_edge(NES_BTN_UP)) {
                spr_comp[0] = (uint8_t)((spr_comp[0] + 1u) & 3u);
                dirty_status = 1u;
            }
            if (btn_edge(NES_BTN_DOWN)) {
                spr_comp[1] = (uint8_t)((spr_comp[1] + 1u) & 3u);
                dirty_status = 1u;
            }
        } else if (target == TGT_SPR1 || target == TGT_SPR2) {
            uint8_t s = (target == TGT_SPR1) ? 0u : 1u;
            if (pad1_state & NES_BTN_LEFT)  { if (spr_x[s] > -16) --spr_x[s]; }
            if (pad1_state & NES_BTN_RIGHT) { if (spr_x[s] < 256) ++spr_x[s]; }
            if (pad1_state & NES_BTN_UP)    { if (spr_y[s] > -16) --spr_y[s]; }
            if (pad1_state & NES_BTN_DOWN)  { if (spr_y[s] < 224) ++spr_y[s]; }
        }

        if (dirty_status) {
            print_status();
        }
    }

    VIDEO_CTRL = 0u;
    c_clear(' ');
    c_gotoxy(0u, 0u);
    c_puts("TILEMODE DEMO EXITED.\r\n");
    return 0;
}