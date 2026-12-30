#include "timmy65.h"

#define SD_BANK_DEFAULT 2u
#define NES_BANK        3u

#define SYNC0           0xAAu
#define SYNC1           0x55u
#define CMD_PING        0x00u
#define CMD_BANK        0x01u
#define CMD_READ        0x02u
#define CMD_WRITE       0x03u
#define RESP_ACK        0x06u
#define RESP_NAK        0x15u

#define MAX_DISKS       256u
#define NAME_LEN        32u
#define PAGE_SIZE       16u
#define NAME_VIS        22u

#define LIST_ROW        5u
#define STATUS_ROW      26u

/* RGB332 colors */
#define COL_BG_BASE     0x01u   /* deep navy */
#define COL_BG_GRID     0x02u   /* subtle blue grid */
#define COL_BG_STAR1    0x4Bu   /* dim cyan star */
#define COL_BG_STAR2    0xFFu   /* bright white star */
#define COL_TEXT_MAIN   0xFFu   /* white */
#define COL_TEXT_SHADOW 0x01u   /* dark drop shadow */
#define COL_BAR_GLOW    0x27u   /* cyan-blue sat_add highlight */
#define COL_CURSOR      0xFCu   /* bright yellow-gold */
#define COL_CURSOR_HI   0xFFu   /* white tip */

/* BG tile indices */
#define BG_TILE_GRID    0u
#define BG_TILE_STAR1   1u
#define BG_TILE_STAR2   2u

/* Sprite art indices */
#define SPR_CURSOR      0u      /* 8x8 arrow */
#define SPR_BAR         1u      /* 16x16 highlight strip (uses 4 64B slots: 1..4) */

static uint8_t  bank = SD_BANK_DEFAULT;
static uint8_t  secbuf[512];
static uint32_t sector;

static uint8_t  disk_slots[MAX_DISKS];
static char     disk_names[MAX_DISKS][NAME_LEN + 1];
static uint16_t num_disks = 0;

static uint8_t  cur_page   = 0;
static uint8_t  cur_row    = 0;   /* 0..PAGE_SIZE-1 */
static uint8_t  launch_slot;

/* Animation & marquee state */
static uint8_t  frame_cnt    = 0;
static uint8_t  scroll_x     = 0;
static uint8_t  scroll_y     = 0;
static uint8_t  marquee_off  = 0;
static uint8_t  marquee_wait = 45;
static uint8_t  rep_timer    = 0;

/* Compact 8x8 1bpp font for ASCII 0x20..0x5F (64 glyphs) */
static const uint8_t font_8x8[64][8] = {
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}, /* ' ' */
    {0x18,0x18,0x18,0x18,0x18,0x00,0x18,0x00}, /* '!' */
    {0x6C,0x6C,0x24,0x00,0x00,0x00,0x00,0x00}, /* '"' */
    {0x6C,0x6C,0xFE,0x6C,0xFE,0x6C,0x6C,0x00}, /* '#' */
    {0x18,0x3E,0x60,0x3C,0x06,0x7C,0x18,0x00}, /* '$' */
    {0x00,0xC6,0xCC,0x18,0x30,0x66,0xC6,0x00}, /* '%' */
    {0x38,0x6C,0x38,0x76,0xDC,0xCC,0x76,0x00}, /* '&' */
    {0x18,0x18,0x30,0x00,0x00,0x00,0x00,0x00}, /* ''' */
    {0x0C,0x18,0x30,0x30,0x30,0x18,0x0C,0x00}, /* '(' */
    {0x30,0x18,0x0C,0x0C,0x0C,0x18,0x30,0x00}, /* ')' */
    {0x00,0x66,0x3C,0xFF,0x3C,0x66,0x00,0x00}, /* '*' */
    {0x00,0x18,0x18,0x7E,0x18,0x18,0x00,0x00}, /* '+' */
    {0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x30}, /* ',' */
    {0x00,0x00,0x00,0x7E,0x00,0x00,0x00,0x00}, /* '-' */
    {0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x00}, /* '.' */
    {0x06,0x0C,0x18,0x30,0x60,0xC0,0x80,0x00}, /* '/' */
    {0x3C,0x66,0x6E,0x76,0x66,0x66,0x3C,0x00}, /* '0' */
    {0x18,0x38,0x18,0x18,0x18,0x18,0x7E,0x00}, /* '1' */
    {0x3C,0x66,0x06,0x1C,0x30,0x60,0x7E,0x00}, /* '2' */
    {0x3C,0x66,0x06,0x1C,0x06,0x66,0x3C,0x00}, /* '3' */
    {0x0C,0x1C,0x3C,0x6C,0x7E,0x0C,0x0C,0x00}, /* '4' */
    {0x7E,0x60,0x7C,0x06,0x06,0x66,0x3C,0x00}, /* '5' */
    {0x3C,0x60,0x7C,0x66,0x66,0x66,0x3C,0x00}, /* '6' */
    {0x7E,0x06,0x0C,0x18,0x30,0x30,0x30,0x00}, /* '7' */
    {0x3C,0x66,0x66,0x3C,0x66,0x66,0x3C,0x00}, /* '8' */
    {0x3C,0x66,0x66,0x3E,0x06,0x0C,0x38,0x00}, /* '9' */
    {0x00,0x18,0x18,0x00,0x18,0x18,0x00,0x00}, /* ':' */
    {0x00,0x18,0x18,0x00,0x18,0x18,0x30,0x00}, /* ';' */
    {0x0C,0x18,0x30,0x60,0x30,0x18,0x0C,0x00}, /* '<' */
    {0x00,0x00,0x7E,0x00,0x7E,0x00,0x00,0x00}, /* '=' */
    {0x30,0x18,0x0C,0x06,0x0C,0x18,0x30,0x00}, /* '>' */
    {0x3C,0x66,0x06,0x1C,0x18,0x00,0x18,0x00}, /* '?' */
    {0x3C,0x66,0x6E,0x6E,0x60,0x62,0x3C,0x00}, /* '@' */
    {0x18,0x3C,0x66,0x66,0x7E,0x66,0x66,0x00}, /* 'A' */
    {0x7C,0x66,0x66,0x7C,0x66,0x66,0x7C,0x00}, /* 'B' */
    {0x3C,0x66,0x60,0x60,0x60,0x66,0x3C,0x00}, /* 'C' */
    {0x78,0x6C,0x66,0x66,0x66,0x6C,0x78,0x00}, /* 'D' */
    {0x7E,0x60,0x60,0x7C,0x60,0x60,0x7E,0x00}, /* 'E' */
    {0x7E,0x60,0x60,0x7C,0x60,0x60,0x60,0x00}, /* 'F' */
    {0x3C,0x66,0x60,0x6E,0x66,0x66,0x3E,0x00}, /* 'G' */
    {0x66,0x66,0x66,0x7E,0x66,0x66,0x66,0x00}, /* 'H' */
    {0x3C,0x18,0x18,0x18,0x18,0x18,0x3C,0x00}, /* 'I' */
    {0x1E,0x0C,0x0C,0x0C,0x6C,0x6C,0x38,0x00}, /* 'J' */
    {0x66,0x6C,0x78,0x70,0x78,0x6C,0x66,0x00}, /* 'K' */
    {0x60,0x60,0x60,0x60,0x60,0x60,0x7E,0x00}, /* 'L' */
    {0xC6,0xEE,0xFE,0xD6,0xC6,0xC6,0xC6,0x00}, /* 'M' */
    {0x66,0x76,0x7E,0x7E,0x6E,0x66,0x66,0x00}, /* 'N' */
    {0x3C,0x66,0x66,0x66,0x66,0x66,0x3C,0x00}, /* 'O' */
    {0x7C,0x66,0x66,0x7C,0x60,0x60,0x60,0x00}, /* 'P' */
    {0x3C,0x66,0x66,0x66,0x6A,0x6C,0x36,0x00}, /* 'Q' */
    {0x7C,0x66,0x66,0x7C,0x6C,0x66,0x66,0x00}, /* 'R' */
    {0x3C,0x66,0x60,0x3C,0x06,0x66,0x3C,0x00}, /* 'S' */
    {0x7E,0x18,0x18,0x18,0x18,0x18,0x18,0x00}, /* 'T' */
    {0x66,0x66,0x66,0x66,0x66,0x66,0x3C,0x00}, /* 'U' */
    {0x66,0x66,0x66,0x66,0x66,0x3C,0x18,0x00}, /* 'V' */
    {0xC6,0xC6,0xC6,0xD6,0xFE,0xEE,0xC6,0x00}, /* 'W' */
    {0x66,0x66,0x3C,0x18,0x3C,0x66,0x66,0x00}, /* 'X' */
    {0x66,0x66,0x66,0x3C,0x18,0x18,0x18,0x00}, /* 'Y' */
    {0x7E,0x06,0x0C,0x18,0x30,0x60,0x7E,0x00}, /* 'Z' */
    {0x3C,0x30,0x30,0x30,0x30,0x30,0x3C,0x00}, /* '[' */
    {0xC0,0x60,0x30,0x18,0x0C,0x06,0x02,0x00}, /* '\' */
    {0x3C,0x0C,0x0C,0x0C,0x0C,0x0C,0x3C,0x00}, /* ']' */
    {0x10,0x38,0x6C,0xC6,0x00,0x00,0x00,0x00}, /* '^' */
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xFF}  /* '_' */
};

/* ---- VRAM Helpers ---- */

static void vram_set_addr(uint16_t addr, uint8_t stride)
{
    TILE_ADDR_LO     = (uint8_t)(addr & 0xFFu);
    TILE_ADDR_HI     = (uint8_t)(addr >> 8);
    TILE_ADDR_STRIDE = stride;
}

static void vram_poke(uint16_t addr, uint8_t val)
{
    vram_set_addr(addr, 0);
    TILE_DATA = val;
}

static uint8_t char_to_tile(char c)
{
    if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    if (c < 0x20 || c > 0x5F) return 0; /* space */
    return (uint8_t)(c - 0x20);
}

static void fg_puts(uint8_t x, uint8_t y, const char *s)
{
    uint16_t addr = VRAM_FG_TILE_MAP + (uint16_t)y * 33u + (uint16_t)x;
    vram_set_addr(addr, 1);
    while (*s && x < 32u) {
        TILE_DATA = TILE_PACK(char_to_tile(*s++), 0, 0);
        x++;
    }
}

static void fg_put_hex8(uint8_t x, uint8_t y, uint8_t v)
{
    static const char hex[] = "0123456789ABCDEF";
    char buf[3];
    buf[0] = hex[v >> 4];
    buf[1] = hex[v & 0x0Fu];
    buf[2] = '\0';
    fg_puts(x, y, buf);
}

static void fg_clear_row(uint8_t y)
{
    uint8_t x;
    vram_set_addr(VRAM_FG_TILE_MAP + (uint16_t)y * 33u, 1);
    for (x = 0; x < 32u; x++) TILE_DATA = 0;
}

static void set_status(const char *msg)
{
    fg_clear_row(STATUS_ROW);
    fg_puts(1, STATUS_ROW, msg);
}

static void set_status_hex32(const char *prefix, uint32_t v)
{
    uint8_t x = 1;
    fg_clear_row(STATUS_ROW);
    fg_puts(x, STATUS_ROW, prefix);
    while (*prefix++) x++;
    fg_put_hex8(x,     STATUS_ROW, (uint8_t)(v >> 24));
    fg_put_hex8(x + 2, STATUS_ROW, (uint8_t)(v >> 16));
    fg_put_hex8(x + 4, STATUS_ROW, (uint8_t)(v >> 8));
    fg_put_hex8(x + 6, STATUS_ROW, (uint8_t)(v & 0xFFu));
}

/* ---- Tilemode Graphics Setup ---- */

static void load_graphics(void)
{
    uint8_t g, r, c, bits;
    uint16_t i;

    VIDEO_CTRL = VIDEO_CTRL_TILEMODE_MASK | VIDEO_CTRL_DISPLAYOFF_MASK;

    /* 1. Expand 64-glyph 1bpp font into FG tile art (0x0000..0x0FFF) */
    vram_set_addr(VRAM_FG_TILE_ART, 1);
    for (g = 0; g < 64u; g++) {
        for (r = 0; r < 8u; r++) {
            bits = font_8x8[g][r];
            for (c = 0; c < 8u; c++) {
                if (bits & 0x80u) {
                    TILE_DATA = COL_TEXT_MAIN;
                } else {
                    TILE_DATA = TRANSPARENT_PIXEL;
                }
                bits <<= 1;
            }
        }
    }

    /* 2. Build 3 BG tiles: subtle grid + 2 starfield tiles */
    vram_set_addr(VRAM_BG_TILE_ART, 1);
    for (r = 0; r < 8u; r++) {
        for (c = 0; c < 8u; c++) {
            TILE_DATA = (r == 0 || c == 0) ? COL_BG_GRID : COL_BG_BASE;
        }
    }
    for (r = 0; r < 8u; r++) {
        for (c = 0; c < 8u; c++) {
            if (r == 3 && c == 5) TILE_DATA = COL_BG_STAR1;
            else TILE_DATA = (r == 0 || c == 0) ? COL_BG_GRID : COL_BG_BASE;
        }
    }
    for (r = 0; r < 8u; r++) {
        for (c = 0; c < 8u; c++) {
            if (r == 5 && c == 2) TILE_DATA = COL_BG_STAR2;
            else TILE_DATA = (r == 0 || c == 0) ? COL_BG_GRID : COL_BG_BASE;
        }
    }

    /* 3. Fill BG tilemap (33x29) with grid + sparse stars */
    vram_set_addr(VRAM_BG_TILE_MAP, 1);
    for (i = 0; i < 33u * 29u; i++) {
        uint8_t h = (uint8_t)((i * 37u) ^ (i >> 3));
        if ((h & 0x1Fu) == 0u)      TILE_DATA = BG_TILE_STAR2;
        else if ((h & 0x0Fu) == 5u) TILE_DATA = BG_TILE_STAR1;
        else                        TILE_DATA = BG_TILE_GRID;
    }

    /* 4. Clear FG tilemap & FG attributes */
    vram_set_addr(VRAM_FG_TILE_MAP, 1);
    for (i = 0; i < 33u * 29u; i++) TILE_DATA = 0;
    vram_set_addr(VRAM_FG_TILE_ATTR, 1);
    for (i = 0; i < 33u * 29u; i++) TILE_DATA = TILE_ATTR_COMP_COPY;

    /* 5. Sprite 0 (8x8): Cursor arrow */
    {
        static const uint8_t arrow[8] = {
            0xC0, 0xF0, 0xFC, 0xFF, 0xFF, 0xFC, 0xF0, 0xC0
        };
        vram_set_addr(VRAM_SPR_ART + ((uint16_t)SPR_CURSOR << 6), 1);
        for (r = 0; r < 8u; r++) {
            bits = arrow[r];
            for (c = 0; c < 8u; c++) {
                if (bits & 0x80u) {
                    TILE_DATA = (c >= 5u) ? COL_CURSOR_HI : COL_CURSOR;
                } else {
                    TILE_DATA = TRANSPARENT_PIXEL;
                }
                bits <<= 1;
            }
        }
    }

    /* 6. Sprite 1 (16x16, top 8 rows filled): Glowing selection bar segment */
    vram_set_addr(VRAM_SPR_ART + ((uint16_t)SPR_BAR << 6), 1);
    for (r = 0; r < 16u; r++) {
        for (c = 0; c < 16u; c++) {
            TILE_DATA = (r < 8u) ? COL_BAR_GLOW : TRANSPARENT_PIXEL;
        }
    }

    /* 7. Disable all 64 OAM slots */
    vram_set_addr(VRAM_SPR_OAM, 1);
    for (i = 0; i < 256u; i++) TILE_DATA = 0;

    /* 8. Control registers */
    vram_poke(VRAM_BG_DEF_COLOR, COL_BG_BASE);
    vram_poke(VRAM_BG_FINE_SCROLL, 0);
    vram_poke(VRAM_BG_OFF_X, 0);
    vram_poke(VRAM_BG_OFF_Y, 0);
    vram_poke(VRAM_FG_FINE_SCROLL, 0);
    vram_poke(VRAM_FG_OFF_X, 0);
    vram_poke(VRAM_FG_OFF_Y, 0);
    vram_poke(VRAM_BG_SAT_ADD, 0);
    vram_poke(VRAM_BG_SAT_SUB, 0);
    vram_poke(VRAM_LAYER_CTRL, LAYER_ALL_EN);

    VIDEO_CTRL = VIDEO_CTRL_TILEMODE_MASK;
}

static void update_cursor_sprites(void)
{
    uint8_t i, y, bob;

    if (num_disks == 0) {
        /* Hide cursor & bar */
        for (i = 0; i < 16u; i++) vram_poke(OAM_SLOT_ADDR(i), 0);
        return;
    }

    y = (uint8_t)((LIST_ROW + cur_row) * 8u);
    bob = ((frame_cnt >> 4) & 1u) ? 2u : 0u;

    /* Slot 0: Bobbing cursor arrow (Layer 2, in front of FG) */
    vram_set_addr(OAM_SLOT_ADDR(0), 1);
    TILE_DATA = OAM0_PACK(1, SPR_CURSOR);
    TILE_DATA = (uint8_t)(6u + bob);
    TILE_DATA = y;
    TILE_DATA = OAM3_PACK(0, 0, 0, 0, 0, 1, OAM3_COMP_COPY);

    /* Slots 1..15: 15 x 16px glowing bar across selected row (Layer 1, sat_add) */
    for (i = 0; i < 15u; i++) {
        vram_set_addr(OAM_SLOT_ADDR(1u + i), 1);
        TILE_DATA = OAM0_PACK(1, SPR_BAR);
        TILE_DATA = (uint8_t)(8u + i * 16u);
        TILE_DATA = y;
        TILE_DATA = OAM3_PACK(1, 0, 0, 0, 0, 0, OAM3_COMP_SATADD);
    }
}

/* ---- Disk List Rendering & Marquee ---- */

static uint8_t total_pages(void)
{
    if (num_disks == 0) return 1;
    return (uint8_t)((num_disks + PAGE_SIZE - 1u) / PAGE_SIZE);
}

static uint8_t page_item_count(void)
{
    uint16_t start = (uint16_t)cur_page * PAGE_SIZE;
    if (start >= num_disks) return 0;
    return (uint8_t)((num_disks - start > PAGE_SIZE) ? PAGE_SIZE : (num_disks - start));
}

static uint8_t str_len(const char *s)
{
    uint8_t n = 0;
    while (s[n]) n++;
    return n;
}

static void draw_row_name(uint8_t row, uint16_t idx, uint8_t offset)
{
    const char *name = disk_names[idx];
    uint8_t len = str_len(name);
    uint8_t i, pos, wrap_len;
    char ch;

    vram_set_addr(VRAM_FG_TILE_MAP + (uint16_t)(LIST_ROW + row) * 33u + 8u, 1);

    if (len <= NAME_VIS) {
        for (i = 0; i < NAME_VIS; i++) {
            ch = (i < len) ? name[i] : ' ';
            TILE_DATA = TILE_PACK(char_to_tile(ch), 0, 0);
        }
    } else {
        wrap_len = (uint8_t)(len + 3u); /* 3-space gap between wraps */
        for (i = 0; i < NAME_VIS; i++) {
            pos = (uint8_t)((offset + i) % wrap_len);
            ch = (pos < len) ? name[pos] : ' ';
            TILE_DATA = TILE_PACK(char_to_tile(ch), 0, 0);
        }
    }
}

static void draw_ui(void)
{
    uint8_t i, pages, cnt;
    uint16_t start, idx;

    for (i = 0; i < 28u; i++) fg_clear_row(i);

    /* Header */
    fg_puts(1, 1, "TIMMY65 DOS-LITE LAUNCHER");
    fg_puts(27, 1, "B#");
    fg_put_hex8(29, 1, bank);

    /* Divider */
    vram_set_addr(VRAM_FG_TILE_MAP + 2u * 33u + 1u, 1);
    for (i = 0; i < 30u; i++) TILE_DATA = TILE_PACK(char_to_tile('-'), 0, 0);

    pages = total_pages();
    if (cur_page >= pages) cur_page = (uint8_t)(pages - 1u);
    cnt = page_item_count();
    if (cnt == 0) cur_row = 0;
    else if (cur_row >= cnt) cur_row = (uint8_t)(cnt - 1u);

    fg_puts(1, 3, "SLOT  APPLICATION");
    fg_puts(22, 3, "PG ");
    fg_put_hex8(25, 3, (uint8_t)(cur_page + 1u));
    fg_puts(27, 3, "/");
    fg_put_hex8(28, 3, pages);

    start = (uint16_t)cur_page * PAGE_SIZE;
    for (i = 0; i < PAGE_SIZE; i++) {
        idx = start + i;
        if (idx < num_disks) {
            fg_puts(3, (uint8_t)(LIST_ROW + i), "$");
            fg_put_hex8(4, (uint8_t)(LIST_ROW + i), disk_slots[idx]);
            draw_row_name(i, idx, 0);
        }
    }

    if (num_disks == 0) {
        fg_puts(6, LIST_ROW + 2, sd_is_init ? "NO DISKS FOUND" : "SD CARD NOT READY");
    }

    /* Footer */
    vram_set_addr(VRAM_FG_TILE_MAP + 23u * 33u + 1u, 1);
    for (i = 0; i < 30u; i++) TILE_DATA = TILE_PACK(char_to_tile('-'), 0, 0);
    fg_puts(1, 24, "A/START:RUN  L/R:PG  SEL:SCAN");
    set_status("READY (NES OR TIMMY_SD)");

    marquee_off  = 0;
    marquee_wait = 45;
    update_cursor_sprites();
}

static void reset_marquee(void)
{
    uint16_t idx = (uint16_t)cur_page * PAGE_SIZE + cur_row;
    marquee_off  = 0;
    marquee_wait = 45;
    if (idx < num_disks) draw_row_name(cur_row, idx, 0);
}

static void launch_disk(uint8_t slot)
{
    uint8_t f;
    set_status("LAUNCHING...");

    /* Quick fade-out using full-frame sat_sub */
    for (f = 0; f < 8u; f++) {
        while (!(INT_PENDING & INT_VGA_VSYNC_MASK)) {}
        INT_PENDING = INT_VGA_VSYNC_MASK;
        vram_poke(VRAM_BG_SAT_SUB, (uint8_t)((f << 5) | (f << 2) | (f >> 1)));
    }

    /* Return to text mode so text-based apps start cleanly */
    VIDEO_CTRL = 0;

    launch_slot = slot;
    __asm__("lda %v", launch_slot);
    __asm__("jmp $F800");
}

/* ---- SD Catalog ---- */

static void scan_disks(void)
{
    uint16_t slot;
    uint8_t i;
    uint32_t sec;

    num_disks = 0;
    cur_page  = 0;
    cur_row   = 0;

    if (!sd_is_init) {
        draw_ui();
        return;
    }

    set_status("SCANNING SD CARD...");
    for (slot = 0; slot < MAX_DISKS; slot++) {
        sec = ((uint32_t)slot << 6) + ((uint32_t)slot << 5);
        sd_read_sector(bank, sec, secbuf);

        if (secbuf[0] == 0x00u) {
            break; /* end of populated table */
        }
        if (secbuf[0] != 0xE5u) {
            disk_slots[num_disks] = (uint8_t)slot;
            for (i = 0; i < NAME_LEN; i++) {
                disk_names[num_disks][i] = (char)secbuf[i];
            }
            disk_names[num_disks][NAME_LEN] = '\0';
            num_disks++;
        }
    }

    draw_ui();
}

/* ---- UART Protocol (compatible with timmy_sd) ---- */

static uint8_t uart_getc_timeout(uint8_t *out)
{
    uint16_t hi;
    uint8_t  lo;

    for (hi = 0; hi < 400u; hi++) {
        for (lo = 0; lo < 255u; lo++) {
            if (UART_STATUS & UART_STATUS_RX_READY) {
                *out = UART_DATA;
                return 1;
            }
        }
    }
    return 0;
}

static void uart_drain(void)
{
    uint8_t dummy;
    uint16_t idle = 0;

    while (idle < 4000u) {
        if (UART_STATUS & UART_STATUS_RX_READY) {
            dummy = UART_DATA;
            (void)dummy;
            idle = 0;
        } else {
            idle++;
        }
    }
}

static uint8_t read_sector_no(void)
{
    uint8_t b0, b1, b2, b3;

    if (!uart_getc_timeout(&b0)) return 0;
    if (!uart_getc_timeout(&b1)) return 0;
    if (!uart_getc_timeout(&b2)) return 0;
    if (!uart_getc_timeout(&b3)) return 0;

    sector = ((uint32_t)b0 << 24) |
             ((uint32_t)b1 << 16) |
             ((uint32_t)b2 <<  8) |
              (uint32_t)b3;
    return 1;
}

static void upl_read_sector(void)
{
    uint16_t x;
    uint8_t csum = 0;

    if (!read_sector_no()) {
        uart_putc_blocking(RESP_NAK);
        set_status("UART READ TIMEOUT");
        return;
    }

    set_status_hex32("UART READ  $", sector);
    sd_read_sector(bank, sector, secbuf);

    uart_putc_blocking(RESP_ACK);
    for (x = 0; x < 512u; x++) {
        uint8_t b = secbuf[x];
        csum += b;
        uart_putc_blocking(b);
    }
    uart_putc_blocking(csum);
}

static void upl_write_sector(void)
{
    uint16_t x;
    uint8_t b, rx_csum, csum = 0;

    if (!read_sector_no()) {
        uart_putc_blocking(RESP_NAK);
        set_status("UART WRITE ADDR TIMEOUT");
        return;
    }

    uart_putc_blocking(RESP_ACK);

    /* Tight RX loop: zero VRAM writes until all 513 bytes arrive */
    for (x = 0; x < 512u; x++) {
        if (!uart_getc_timeout(&b)) {
            uart_drain();
            uart_putc_blocking(RESP_NAK);
            set_status("UART WRITE DATA TIMEOUT");
            return;
        }
        secbuf[x] = b;
        csum += b;
    }

    if (!uart_getc_timeout(&rx_csum) || rx_csum != csum) {
        uart_drain();
        uart_putc_blocking(RESP_NAK);
        set_status("UART CHECKSUM ERROR");
        return;
    }

    set_status_hex32("UART WRITE $", sector);
    sd_write_sector(bank, sector, secbuf);
    uart_putc_blocking(RESP_ACK);
}

static void handle_uart_byte(uint8_t ch)
{
    uint8_t cmd, new_bank, cnt;
    uint16_t idx;

    if (ch == SYNC0) {
        if (!uart_getc_timeout(&ch) || ch != SYNC1) return;
        if (!uart_getc_timeout(&cmd)) return;

        switch (cmd) {
            case CMD_PING:
                uart_putc_blocking(RESP_ACK);
                set_status("TIMMY_SD SYNCED");
                break;

            case CMD_BANK:
                if (!uart_getc_timeout(&new_bank)) {
                    uart_putc_blocking(RESP_NAK);
                    break;
                }
                bank = new_bank;
                sd_init_card(bank);
                draw_ui();
                uart_putc_blocking(sd_is_init ? RESP_ACK : RESP_NAK);
                break;

            case CMD_READ:
                upl_read_sector();
                break;

            case CMD_WRITE:
                upl_write_sector();
                break;

            default:
                uart_drain();
                uart_putc_blocking(RESP_NAK);
                set_status("UNKNOWN UART CMD");
                break;
        }
        return;
    }

    /* Optional keyboard control over tio */
    cnt = page_item_count();
    if (ch == 'r' || ch == 'R') {
        sd_init_card(bank);
        scan_disks();
    } else if (ch == 'n' || ch == 'N') {
        if ((uint8_t)(cur_page + 1u) < total_pages()) {
            cur_page++;
            cur_row = 0;
            draw_ui();
        }
    } else if (ch == 'p' || ch == 'P') {
        if (cur_page > 0) {
            cur_page--;
            cur_row = 0;
            draw_ui();
        }
    } else if (ch == 'w' || ch == 'W') {
        if (cnt > 0) {
            reset_marquee();
            cur_row = (cur_row == 0) ? (uint8_t)(cnt - 1u) : (uint8_t)(cur_row - 1u);
            reset_marquee();
            update_cursor_sprites();
        }
    } else if (ch == 's' || ch == 'S') {
        if (cnt > 0) {
            reset_marquee();
            cur_row = (uint8_t)((cur_row + 1u) % cnt);
            reset_marquee();
            update_cursor_sprites();
        }
    } else if (ch == '\r' || ch == '\n' || ch == ' ') {
        idx = (uint16_t)cur_page * PAGE_SIZE + cur_row;
        if (idx < num_disks) launch_disk(disk_slots[idx]);
    }
}

/* ---- NES Input & Per-Frame Animation ---- */

static void handle_nes(void)
{
    uint16_t pressed;
    uint8_t cnt, move_up = 0, move_dn = 0;
    uint16_t idx;

    controller_poll_update(NES_BANK);
    pressed = (uint16_t)(pad1_state & ~pad1_prev);

    if (pressed & (NES_BTN_UP | NES_BTN_DOWN)) {
        rep_timer = 18;
        if (pressed & NES_BTN_UP)   move_up = 1;
        if (pressed & NES_BTN_DOWN) move_dn = 1;
    } else if (pad1_state & (NES_BTN_UP | NES_BTN_DOWN)) {
        if (rep_timer > 0) {
            rep_timer--;
        } else {
            rep_timer = 6;
            if (pad1_state & NES_BTN_UP)   move_up = 1;
            if (pad1_state & NES_BTN_DOWN) move_dn = 1;
        }
    }

    cnt = page_item_count();
    if (move_up && cnt > 0) {
        reset_marquee();
        cur_row = (cur_row == 0) ? (uint8_t)(cnt - 1u) : (uint8_t)(cur_row - 1u);
        reset_marquee();
        update_cursor_sprites();
    } else if (move_dn && cnt > 0) {
        reset_marquee();
        cur_row = (uint8_t)((cur_row + 1u) % cnt);
        reset_marquee();
        update_cursor_sprites();
    }

    if (pressed & NES_BTN_RIGHT) {
        if ((uint8_t)(cur_page + 1u) < total_pages()) {
            cur_page++;
            cur_row = 0;
            draw_ui();
        }
    } else if (pressed & NES_BTN_LEFT) {
        if (cur_page > 0) {
            cur_page--;
            cur_row = 0;
            draw_ui();
        }
    } else if (pressed & NES_BTN_SELECT) {
        sd_init_card(bank);
        scan_disks();
    } else if (pressed & (NES_BTN_A | NES_BTN_START)) {
        idx = (uint16_t)cur_page * PAGE_SIZE + cur_row;
        if (idx < num_disks) launch_disk(disk_slots[idx]);
    }
}

static void tick_animations(void)
{
    uint16_t idx;
    uint8_t len;

    frame_cnt++;

    /* Gentle diagonal BG scroll */
    if ((frame_cnt & 1u) == 0u) {
        scroll_x = (uint8_t)((scroll_x + 1u) & 7u);
        if ((frame_cnt & 3u) == 0u) {
            scroll_y = (uint8_t)((scroll_y + 1u) & 7u);
        }
        vram_poke(VRAM_BG_FINE_SCROLL, FINE_SCROLL_PACK(scroll_x, scroll_y));
    }

    /* Cursor bobbing */
    if ((frame_cnt & 0x0Fu) == 0u) {
        update_cursor_sprites();
    }

    /* Marquee scroll for long selected names */
    idx = (uint16_t)cur_page * PAGE_SIZE + cur_row;
    if (idx < num_disks) {
        len = str_len(disk_names[idx]);
        if (len > NAME_VIS) {
            if (marquee_wait > 0) {
                marquee_wait--;
            } else if ((frame_cnt & 7u) == 0u) {
                marquee_off++;
                if (marquee_off >= (uint8_t)(len + 3u)) {
                    marquee_off = 0;
                    marquee_wait = 35;
                }
                draw_row_name(cur_row, idx, marquee_off);
            }
        }
    }
}

int main(void)
{
    controller_init(NES_BANK);
    load_graphics();

    sd_init_card(bank);
    scan_disks();

    INT_PENDING = INT_VGA_VSYNC_MASK;

    for (;;) {
        /* Poll UART continuously so timmy_sd never misses a byte */
        if (UART_STATUS & UART_STATUS_RX_READY) {
            handle_uart_byte(UART_DATA);
            continue;
        }

        /* Run NES input & animations once per VSYNC (60 Hz) */
        if (INT_PENDING & INT_VGA_VSYNC_MASK) {
            INT_PENDING = INT_VGA_VSYNC_MASK;
            handle_nes();
            tick_animations();
        }
    }
}