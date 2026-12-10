#if !defined(APPLE2_DISPLAY_H) && defined(ENABLE)
#define APPLE2_DISPLAY_H

#ifdef BOARD_APPLE2

uint16_t apple2_textmode_addr = 0x400;
uint8_t apple2_textmode = 1, apple2_mixedmode = 0, apple2_display_dirty = 1, apple2_display_dirty_matrix[24];

uint16_t display_apple2_load(uint16_t offset)
{
    mem_read_block(MEM_PAGE_TO_OFFSET(MEM_PAGE_SAVE_SLOT) + offset, sizeof(apple2_textmode_addr), (uint8_t *)&apple2_textmode_addr); offset += sizeof(apple2_textmode_addr);
    mem_read_block(MEM_PAGE_TO_OFFSET(MEM_PAGE_SAVE_SLOT) + offset, sizeof(apple2_textmode), (uint8_t *)&apple2_textmode); offset += sizeof(apple2_textmode);
    mem_read_block(MEM_PAGE_TO_OFFSET(MEM_PAGE_SAVE_SLOT) + offset, sizeof(apple2_mixedmode), (uint8_t *)&apple2_mixedmode); offset += sizeof(apple2_mixedmode);
    return offset;
}

uint16_t display_apple2_save(uint16_t offset)
{
    mem_write_block(MEM_PAGE_TO_OFFSET(MEM_PAGE_SAVE_SLOT) + offset, sizeof(apple2_textmode_addr), (uint8_t *)&apple2_textmode_addr); offset += sizeof(apple2_textmode_addr);
    mem_write_block(MEM_PAGE_TO_OFFSET(MEM_PAGE_SAVE_SLOT) + offset, sizeof(apple2_textmode), (uint8_t *)&apple2_textmode); offset += sizeof(apple2_textmode);
    mem_write_block(MEM_PAGE_TO_OFFSET(MEM_PAGE_SAVE_SLOT) + offset, sizeof(apple2_mixedmode), (uint8_t *)&apple2_mixedmode); offset += sizeof(apple2_mixedmode);
    return offset;
}

#if defined(TRACE) && defined(HOSTPC)
#include <stdio.h>
#define LOG printf
#else
#define LOG(...)
#endif

#ifdef HOSTPC
#include <ncurses.h>
#include <stdio.h>
#include <unistd.h>

void display_apple2_init(void) {
    apple2_textmode_addr = 0x400;
    apple2_textmode = 1;
    apple2_mixedmode = 0;
    start_color();
    // Apple II Color Mapping (approximate for 8-color terminals)
    init_pair(0, COLOR_BLACK, COLOR_BLACK);   // 0: Black
    init_pair(1, COLOR_MAGENTA, COLOR_BLACK); // 1: Magenta
    init_pair(2, COLOR_BLUE, COLOR_BLACK);    // 2: Dark Blue
    init_pair(3, COLOR_MAGENTA, COLOR_BLACK); // 3: Purple
    init_pair(4, COLOR_GREEN, COLOR_BLACK);   // 4: Dark Green
    init_pair(5, COLOR_WHITE, COLOR_BLACK);   // 5: Grey 1
    init_pair(6, COLOR_BLUE, COLOR_BLACK);    // 6: Med Blue
    init_pair(7, COLOR_CYAN, COLOR_BLACK);    // 7: Light Blue
    init_pair(8, COLOR_YELLOW, COLOR_BLACK);  // 8: Brown
    init_pair(9, COLOR_RED, COLOR_BLACK);     // 9: Orange
    init_pair(10, COLOR_WHITE, COLOR_BLACK);  // 10: Grey 2
    init_pair(11, COLOR_RED, COLOR_BLACK);    // 11: Pink
    init_pair(12, COLOR_GREEN, COLOR_BLACK);  // 12: Green
    init_pair(13, COLOR_YELLOW, COLOR_BLACK); // 13: Yellow
    init_pair(14, COLOR_CYAN, COLOR_BLACK);   // 14: Aqua
    init_pair(15, COLOR_WHITE, COLOR_BLACK);  // 15: White
}

void display_apple2_draw(void)
{
    uint16_t x, y;
    y = 0;
    if (apple2_textmode == 1) {
        static uint8_t first = 1;
textonly:
        for (; y < 24; y++) {
            uint16_t row_addr = apple2_textmode_addr + ((y & 7) << 7) + (y >> 3) * 40;
            uint8_t shadow[40];
            mem_read_block(SHADOW_TEXT_BUF + (apple2_textmode_addr - row_addr), 40, shadow); // read the shadow buffer here

            for (x = 0; x < 40; x++) {
                uint8_t raw = cache_read_byte(row_addr + x);
                uint8_t visual;

                if (!first && raw == shadow[x]) {
                    continue;
                } else {
                    shadow[x] = raw;
                    // 1. Determine the character to show
                    if (raw >= 0x80) {
                        // NORMAL TEXT (0x80 - 0xFF)
                        visual = raw & 0x7F;
                    } else {
                        // INVERSE OR FLASHING (0x00 - 0x7F)
                        visual = raw;
                        attron(A_REVERSE);
                    }

                    // 2. Apple II internal mapping to ASCII
                    // Apple II stores 'A'-'Z' at 0x01-0x1A (for inverse)
                    // and 0xC1-0xDA (for normal). ASCII wants them at 0x41.
                    if (visual < 0x20) {
                        visual += 0x40; // Convert 0x00 (@) to 0x40 (@), 0x01 (A) to 0x41 (A), etc.
                    }

                    if (apple2_textmode == 0) {
                        mvaddch(y+20, x, visual);
                    } else {
                        mvaddch(y, x, visual);
                    }
                    if (raw < 0x80) attroff(A_REVERSE);
                }
            }
            mem_write_block(SHADOW_TEXT_BUF + (apple2_textmode_addr - row_addr), 40, shadow);
        }
        first = 0;
    } else {
        static uint8_t first = 1;
        uint8_t max = apple2_mixedmode ? 20 : 24;
        // we're in graphics mode
        // Inside display_apple2_draw, graphics branch:
        for (y = 0; y < max; y++) {
            uint16_t row_addr = apple2_textmode_addr + ((y & 7) << 7) + ((y >> 3) * 40);
            uint8_t shadow[40];
            mem_read_block(SHADOW_TEXT_BUF + (apple2_textmode_addr - row_addr), 40, shadow); // read the shadow buffer here
            for (x = 0; x < 40; x++) {
                uint8_t raw = cache_read_byte(row_addr + x);
                
                if (!first && raw == shadow[x]) {
                    continue;
                } else {
                    shadow[x] = raw;
                    // Low nibble = Top Pixel, High nibble = Bottom Pixel
                    uint8_t color_top = raw & 0x0F;
                    uint8_t color_bottom = (raw >> 4) & 0x0F;

                    // Draw top pixel
                    attron(COLOR_PAIR(color_top));
                    mvaddch(2*y, x*2, ' ' | A_REVERSE | ((color_top >> 3)  ? A_BOLD: 0));
                    mvaddch(2*y, x*2+1, ' ' | A_REVERSE | ((color_top >> 3)  ? A_BOLD: 0));
                    attroff(COLOR_PAIR(color_top));

                    // Draw bottom pixel
                    attron(COLOR_PAIR(color_bottom));
                    mvaddch(2*y + 1, x*2, ' ' | A_REVERSE  | ((color_bottom >> 3)  ? A_BOLD: 0));
                    mvaddch(2*y + 1, x*2+1, ' ' | A_REVERSE  | ((color_bottom >> 3)  ? A_BOLD: 0));
                    attroff(COLOR_PAIR(color_bottom));
                }
            }
            mem_write_block(SHADOW_TEXT_BUF + (apple2_textmode_addr - row_addr), 40, shadow);
        }
        if (apple2_mixedmode) {
            y = 20;
        } else {
            y = 24;
        }
        first = 0;
        goto textonly;
    }
    uint8_t cursor_x = cache_read_byte(0x24);
    uint8_t cursor_y = cache_read_byte(0x25);

    // Ensure coordinates are within bounds to prevent ncurses crashes
    if (apple2_textmode == 0) {
        if (cursor_x < 40 && cursor_y < 48) {
            move(cursor_y+20, cursor_x);
        }
    } else {
        if (cursor_x < 40 && cursor_y < 24) {
            move(cursor_y, cursor_x);
        }
    }
    refresh();
}

#else

#define DISPLAY_SERIAL Serial1

// Track current state to avoid redundant commands
static uint8_t current_ansi_bg; // 255 = Force initial update
static bool current_inverse;

static void reset_state() {
    DISPLAY_SERIAL.print("\x1b[32;40m");
    current_ansi_bg = 255;
    current_inverse = false;
}

void display_apple2_init(void)
{
    apple2_display_dirty = 1;
    memset(apple2_display_dirty_matrix, 1, 24);
    apple2_textmode_addr = 0x400;
    apple2_textmode = 1;
    apple2_mixedmode = 0;
    reset_state();
}

static void setCursor(uint8_t x, uint8_t y) {
  // ANSI uses 1-based indexing: \e[y;xH
  if (!(x > 39 || y > 24)) {
    DISPLAY_SERIAL.print("\e[");
    DISPLAY_SERIAL.print(y + 1);
    DISPLAY_SERIAL.print(";");
    DISPLAY_SERIAL.print(x + 1);
    DISPLAY_SERIAL.print("H");
  }
}

#include <stdint.h>

// Map Apple II Lo-Res colors (0..15) to VT100/ANSI SGR color codes.
// Adjust these to match your Tang Nano 1K palette (e.g. 30-37 / 90-97 or 256-color indices).
static const uint8_t apple_to_ansi_fg[16] = {
    30, // 0: Black
    91, // 1: Magenta / Dark Red
    34, // 2: Dark Blue
    95, // 3: Purple
    32, // 4: Dark Green
    90, // 5: Grey 1
    94, // 6: Medium Blue
    96, // 7: Light Blue
    33, // 8: Brown
    93, // 9: Orange
    37, // 10: Grey 2
    92, // 11: Pink
    92, // 12: Light Green
    93, // 13: Yellow
    96, // 14: Aqua
    97  // 15: White
};

// If using standard 30-37 FG + 10 offset (40-47) for BG, or a separate BG table:
static const uint8_t apple_to_ansi_bg[16] = {
    40,  // 0: Black
    101, // 1: Magenta / Dark Red
    44,  // 2: Dark Blue
    105, // 3: Purple
    42,  // 4: Dark Green
    100, // 5: Grey 1
    104, // 6: Medium Blue
    106, // 7: Light Blue
    43,  // 8: Brown
    103, // 9: Orange
    47,  // 10: Grey 2
    102, // 11: Pink
    102, // 12: Light Green
    103, // 13: Yellow
    106, // 14: Aqua
    107  // 15: White
};

static inline void apple2_emit_half_bar_glyph(void) {
    DISPLAY_SERIAL.write(0xDF);
}

static inline void apple2_emit_vt100_fg_bg(uint8_t fg_code, uint8_t bg_code) {
    // Emits: ESC [ <fg> ; <bg> m
    // Fast formatting or direct Serial1 writes for minimal overhead:
    DISPLAY_SERIAL.write('\x1b');
    DISPLAY_SERIAL.write('[');
    if (fg_code >= 100) {
        DISPLAY_SERIAL.write('1');
        DISPLAY_SERIAL.write('0');
        DISPLAY_SERIAL.write('0' + (fg_code - 100));
    } else {
        DISPLAY_SERIAL.write('0' + (fg_code / 10));
        DISPLAY_SERIAL.write('0' + (fg_code % 10));
    }
    DISPLAY_SERIAL.write(';');
    if (bg_code >= 100) {
        DISPLAY_SERIAL.write('1');
        DISPLAY_SERIAL.write('0');
        DISPLAY_SERIAL.write('0' + (bg_code - 100));
    } else {
        DISPLAY_SERIAL.write('0' + (bg_code / 10));
        DISPLAY_SERIAL.write('0' + (bg_code % 10));
    }
    DISPLAY_SERIAL.write('m');
}

// Convert one raw Apple II Lo-Res byte into FG/BG colors + half-bar symbol
void apple2_emit_lrg_cell(uint8_t raw_byte) {
    uint8_t top_idx = raw_byte & 0x0F;
    uint8_t bot_idx = raw_byte >> 4;

    // Top nybble -> FG, Bottom nybble -> BG (matches upper half-block / top-over-bottom)
    uint8_t fg = apple_to_ansi_fg[top_idx];
    uint8_t bg = apple_to_ansi_bg[bot_idx];

    apple2_emit_vt100_fg_bg(fg, bg);
    apple2_emit_half_bar_glyph();
}

static void setInverseOptimized(bool enable) {
    if (enable != current_inverse) {
        DISPLAY_SERIAL.print(enable ? "\x1b[32;40;7m" : "\x1b[27;32;40m");
        current_inverse = enable;
        // Resetting to normal text often clears color, force color update if needed
        if (!enable) current_ansi_bg = 255; 
    }
}

static void draw_text_rows(uint8_t start_y, uint8_t end_y, uint8_t force) {
    uint8_t first = 1;
    for (uint8_t y = start_y; y < end_y; y++) {
        uint16_t row_addr = apple2_textmode_addr + ((y & 7) << 7) + ((uint8_t)(y >> 3) * 40);
        uint16_t sh_addr  = SHADOW_TEXT_BUF + (row_addr - apple2_textmode_addr);
        uint8_t shadow[40], real[40], delta = 0, s = 1;

        if (!force && !apple2_display_dirty_matrix[y]) continue;
        apple2_display_dirty_matrix[y] = 0;

        mem_read_block(sh_addr, 40, shadow);
        mem_read_block(row_addr, 40, real);

        for (uint8_t x = 0; x < 40; x++) {
            uint8_t raw = real[x];
            if (!force && raw == shadow[x]) {
                s = 1;
                continue;
            }
            if (s) {
                setCursor(x, y);
                s = 0;
                delta = 1;
            }
            shadow[x] = raw;

            uint8_t visual = (raw < 0x80) ? raw : (raw & 0x7F);
            if (visual < 0x20) visual += 0x40;

            if (first) {
                first = 0;
                DISPLAY_SERIAL.print("\x1b[32;40m");
            }
            setInverseOptimized(raw < 0x80);
            DISPLAY_SERIAL.write(visual);
        }

        if (delta || force) {
            mem_write_block(sh_addr, 40, shadow);
        }
    }
}

void display_apple2_draw(void) {
    // 0 = text, 1 = LRG full, 2 = LRG mixed
    static uint8_t lastmode = 255;
    if (!apple2_display_dirty) {
        return;
    }
    apple2_display_dirty = 0;

    uint8_t mode = apple2_textmode ? 0 : (apple2_mixedmode ? 2 : 1);
    uint8_t force = 0;
    if (mode != lastmode) {
        // enable or disable X doubling depending on if we're in text mode
        DISPLAY_SERIAL.print(apple2_textmode ? "\x1b[250h" : "\x1b[250l");
        // clear the display since we force redrawing it should keep coherent with the apple2 state
        DISPLAY_SERIAL.print("\x1b[0m\x1b[H\x1b[2J");
        lastmode = mode;
        force = 1;
        reset_state();
        memset(apple2_display_dirty_matrix, 1, 24);
    }

    if (mode == 0) {
        draw_text_rows(0, 24, force);
    } else {
        uint8_t max_y = (mode == 2) ? 20 : 24;
        for (uint8_t y = 0; y < max_y; y++) {
            uint16_t row_addr = apple2_textmode_addr + ((y & 7) << 7) + ((uint8_t)(y >> 3) * 40);
            uint16_t sh_addr  = SHADOW_TEXT_BUF + (row_addr - apple2_textmode_addr);
            uint8_t shadow[40], real[40], delta = 0, s = 1;

            if (!force && !apple2_display_dirty_matrix[y]) continue;
            apple2_display_dirty_matrix[y] = 0;

            mem_read_block(sh_addr, 40, shadow);
            mem_read_block(row_addr, 40, real);

            for (uint8_t x = 0; x < 40; x++) {
                uint8_t raw = real[x];
                if (!force && raw == shadow[x]) {
                    s = 1;
                    continue;
                }
                if (s) {
                    setCursor(x, y);
                    s = 0;
                    delta = 1;
                }
                shadow[x] = raw;
                apple2_emit_lrg_cell(raw);
            }

            if (delta || force) {
                mem_write_block(sh_addr, 40, shadow);
            }
        }

        if (mode == 2) {
            // Draw bottom 4 mixed-mode text lines (rows 20..23)
            draw_text_rows(20, 24, force);
        }
    }

    // Handle Hardware Cursor
    uint8_t cursor_x = cache_read_byte(0x24);
    uint8_t cursor_y = cache_read_byte(0x25);
    uint8_t final_y = (!apple2_textmode && apple2_mixedmode) ? (cursor_y - 20) : cursor_y;
    static uint8_t cache_cursor_x = 255, cache_cursor_y = 255;
    if (cache_cursor_x != cursor_x || cache_cursor_y != final_y) {
        setCursor(cursor_x, final_y);
        cache_cursor_x = cursor_x;
        cache_cursor_y = final_y;
    }
}

#undef DISPLAY_SERIAL

#endif // HOSTPC

#endif // BOARD_APPLE2

#endif // APPLE2_DISPLAY_H