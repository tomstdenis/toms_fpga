#include <stdint.h>
#include "timmy65.h"

/* ============================================================================
 * Configuration
 * ============================================================================ */
#define TEXT_BUF_MAX        24576u  /* 24 KB gap buffer (fits cleanly in 48 KB RAM) */
#define CUT_BUF_MAX         256u    /* Single-line cut/paste buffer */
#define NAME_MAX_LEN        25u     /* 31 max disk name - 6 ("~nano.") */
#define SEARCH_MAX_LEN      48u
#define TAB_WIDTH           4u

/* Set to 1 if your VGA textmode font renders bit 7 (0x80..0xFF) as inverse video.
 * When 0, the cursor blinks between the character under it and '_' / '|'. */
#define CURSOR_USE_BIT7     0

/* Screen layout (80x50) */
#define ROW_TITLE           0u
#define ROW_TEXT_START      1u
#define VIEW_ROWS           46u     /* Rows 1..46 */
#define ROW_STATUS          47u
#define ROW_HELP1           48u
#define ROW_HELP2           49u

#define APP_PREFIX          "~nano."
#define APP_PREFIX_LEN      6u

/* ============================================================================
 * Virtual Key Codes
 * ============================================================================ */
enum {
    KEY_NONE      = 0,
    KEY_UP        = 0x100,
    KEY_DOWN,
    KEY_LEFT,
    KEY_RIGHT,
    KEY_HOME,
    KEY_END,
    KEY_PGUP,
    KEY_PGDN,
    KEY_DEL,
    KEY_ESC,
    KEY_ALT_W,
    KEY_ALT_G,
    KEY_F3
};

#define CTRL_KEY(k) ((k) & 0x1Fu)

/* ============================================================================
 * Globals (kept static to minimize 6502 C-stack usage)
 * ============================================================================ */
static uint8_t  buf[TEXT_BUF_MAX];
static uint16_t gap_start;
static uint16_t gap_end;

static uint16_t view_line;          /* 0-based top visible line */
static uint16_t view_col;           /* 0-based horizontal scroll offset */
static uint16_t cur_line;           /* 0-based cursor line */
static uint16_t cur_col;            /* 0-based cursor visual column */
static uint16_t total_lines;        /* 1-based line count */
static uint16_t desired_col;        /* Sticky column for vertical movement */

static uint8_t  dirty;              /* 1 if unsaved modifications exist */
static char     cur_filename[NAME_MAX_LEN + 1];
static char     last_search[SEARCH_MAX_LEN + 1];
static char     status_msg[VGA_COLS + 1];

static uint8_t  cut_buf[CUT_BUF_MAX];
static uint16_t cut_len;

static uint8_t  io_chunk[256];      /* Separate from diskbuf[] to avoid aliasing */

/* Precomputed row offsets (y * 80) to avoid 16-bit multiplies on 65C02 */
static const uint16_t row_off[VGA_ROWS] = {
       0,   80,  160,  240,  320,  400,  480,  560,  640,  720,
     800,  880,  960, 1040, 1120, 1200, 1280, 1360, 1440, 1520,
    1600, 1680, 1760, 1840, 1920, 2000, 2080, 2160, 2240, 2320,
    2400, 2480, 2560, 2640, 2720, 2800, 2880, 2960, 3040, 3120,
    3200, 3280, 3360, 3440, 3520, 3600, 3680, 3760, 3840, 3920
};

/* ============================================================================
 * Minimal Self-Contained String / Memory Helpers
 * ============================================================================ */
static uint16_t str_len(const char *s) {
    uint16_t n = 0;
    while (s[n]) n++;
    return n;
}

static void str_copy(char *dst, const char *src, uint16_t max_len) {
    uint16_t i = 0;
    while (i < max_len && src[i]) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static uint8_t to_lower(uint8_t c) {
    if (c >= 'A' && c <= 'Z') return (uint8_t)(c + ('a' - 'A'));
    return c;
}

static void mem_move(uint8_t *dst, const uint8_t *src, uint16_t len) {
    uint16_t i;
    if (len == 0 || dst == src) return;
    if (dst < src) {
        for (i = 0; i < len; i++) dst[i] = src[i];
    } else {
        i = len;
        while (i > 0) {
            i--;
            dst[i] = src[i];
        }
    }
}

static uint8_t u16_to_str(uint16_t val, char *out) {
    char tmp[6];
    uint8_t n = 0;
    uint8_t i;
    if (val == 0) {
        out[0] = '0';
        out[1] = '\0';
        return 1;
    }
    while (val > 0) {
        tmp[n++] = (char)('0' + (val % 10u));
        val /= 10u;
    }
    for (i = 0; i < n; i++) {
        out[i] = tmp[n - 1u - i];
    }
    out[n] = '\0';
    return n;
}

static uint16_t str_to_u16(const char *s) {
    uint16_t v = 0;
    while (*s >= '0' && *s <= '9') {
        v = (uint16_t)(v * 10u + (uint16_t)(*s - '0'));
        s++;
    }
    return v;
}

/* ============================================================================
 * Gap Buffer Primitives
 * ============================================================================ */
static uint16_t doc_len(void) {
    return (uint16_t)(gap_start + (TEXT_BUF_MAX - gap_end));
}

static uint8_t doc_get(uint16_t pos) {
    if (pos < gap_start) return buf[pos];
    return buf[pos + (gap_end - gap_start)];
}

static void gap_clear(void) {
    gap_start = 0;
    gap_end = TEXT_BUF_MAX;
    view_line = 0;
    view_col = 0;
    cur_line = 0;
    cur_col = 0;
    desired_col = 0;
    dirty = 0;
}

static void gap_move(uint16_t pos) {
    uint16_t len = doc_len();
    uint16_t n;
    if (pos > len) pos = len;
    if (pos < gap_start) {
        n = (uint16_t)(gap_start - pos);
        gap_start = (uint16_t)(gap_start - n);
        gap_end   = (uint16_t)(gap_end - n);
        mem_move(&buf[gap_end], &buf[gap_start], n);
    } else if (pos > gap_start) {
        n = (uint16_t)(pos - gap_start);
        mem_move(&buf[gap_start], &buf[gap_end], n);
        gap_start = (uint16_t)(gap_start + n);
        gap_end   = (uint16_t)(gap_end + n);
    }
}

static uint8_t gap_insert(uint8_t c) {
    if (gap_start >= gap_end) return 0;
    buf[gap_start++] = c;
    dirty = 1;
    return 1;
}

static void gap_backspace(void) {
    if (gap_start > 0) {
        gap_start--;
        dirty = 1;
    }
}

static void gap_delete(void) {
    if (gap_end < TEXT_BUF_MAX) {
        gap_end++;
        dirty = 1;
    }
}

/* ============================================================================
 * Line & Column Geometry
 * ============================================================================ */
static uint16_t line_start(uint16_t pos) {
    while (pos > 0 && doc_get((uint16_t)(pos - 1u)) != '\n') {
        pos--;
    }
    return pos;
}

static uint16_t line_end(uint16_t pos) {
    uint16_t len = doc_len();
    while (pos < len && doc_get(pos) != '\n') {
        pos++;
    }
    return pos;
}

static uint16_t advance_col(uint16_t col, uint8_t c) {
    if (c == '\t') {
        return (uint16_t)((col + TAB_WIDTH) & (uint16_t)~(TAB_WIDTH - 1u));
    }
    return (uint16_t)(col + 1u);
}

static uint16_t col_at_pos(uint16_t pos) {
    uint16_t p = line_start(pos);
    uint16_t col = 0;
    while (p < pos) {
        col = advance_col(col, doc_get(p));
        p++;
    }
    return col;
}

static uint16_t pos_for_col(uint16_t ls, uint16_t le, uint16_t target_col) {
    uint16_t p = ls;
    uint16_t col = 0;
    while (p < le) {
        uint16_t next_col = advance_col(col, doc_get(p));
        if (next_col > target_col) break;
        col = next_col;
        p++;
    }
    return p;
}

static void update_cursor_metrics(void) {
    uint16_t len = doc_len();
    uint16_t p;
    uint16_t ln = 0;
    uint16_t col = 0;

    cur_line = 0;
    cur_col = 0;

    for (p = 0; p < len; p++) {
        uint8_t c;
        if (p == gap_start) {
            cur_line = ln;
            cur_col = col;
        }
        c = doc_get(p);
        if (c == '\n') {
            ln++;
            col = 0;
        } else {
            col = advance_col(col, c);
        }
    }
    if (gap_start == len) {
        cur_line = ln;
        cur_col = col;
    }
    total_lines = (uint16_t)(ln + 1u);

    /* Keep cursor within viewport */
    if (cur_line < view_line) {
        view_line = cur_line;
    } else if (cur_line >= (uint16_t)(view_line + VIEW_ROWS)) {
        view_line = (uint16_t)(cur_line - VIEW_ROWS + 1u);
    }

    if (cur_col < view_col) {
        view_col = cur_col;
    } else if (cur_col >= (uint16_t)(view_col + VGA_COLS)) {
        view_col = (uint16_t)(cur_col - VGA_COLS + 1u);
    }
}

/* ============================================================================
 * 80x50 VGA Textmode Rendering
 * ============================================================================ */
static void vga_fill_row(uint8_t y, uint8_t ch) {
    volatile uint8_t *dst = VGA_MEM + row_off[y];
    uint8_t x;
    for (x = 0; x < VGA_COLS; x++) {
        dst[x] = ch;
    }
}

static void vga_put_str(uint8_t x, uint8_t y, const char *s, uint8_t invert) {
    volatile uint8_t *dst = VGA_MEM + row_off[y];
    while (*s && x < VGA_COLS) {
        uint8_t c = (uint8_t)*s++;
#if CURSOR_USE_BIT7
        if (invert) c |= 0x80u;
#else
        (void)invert;
#endif
        dst[x++] = c;
    }
}

static void set_status(const char *msg) {
    str_copy(status_msg, msg, VGA_COLS);
}

static void draw_title_bar(void) {
    char num[8];
    uint8_t x;

    vga_fill_row(ROW_TITLE, ' ');
    vga_put_str(1, ROW_TITLE, "TIMMY65 nano", 1);
    vga_put_str(16, ROW_TITLE, "File:", 1);
    if (cur_filename[0]) {
        vga_put_str(22, ROW_TITLE, cur_filename, 1);
        x = (uint8_t)(22u + str_len(cur_filename));
    } else {
        vga_put_str(22, ROW_TITLE, "[New Buffer]", 1);
        x = 34u;
    }
    if (dirty && x + 2u < VGA_COLS) {
        vga_put_str((uint8_t)(x + 1u), ROW_TITLE, "*", 1);
    }

    /* Right-side cursor/size telemetry: Ln X/Y Col Z */
    x = 50;
    vga_put_str(x, ROW_TITLE, "Ln ", 1); x += 3;
    u16_to_str((uint16_t)(cur_line + 1u), num);
    vga_put_str(x, ROW_TITLE, num, 1); x = (uint8_t)(x + str_len(num));
    vga_put_str(x, ROW_TITLE, "/", 1); x += 1;
    u16_to_str(total_lines, num);
    vga_put_str(x, ROW_TITLE, num, 1); x = (uint8_t)(x + str_len(num));

    if (x < 66) x = 66;
    vga_put_str(x, ROW_TITLE, "Col ", 1); x += 4;
    u16_to_str((uint16_t)(cur_col + 1u), num);
    vga_put_str(x, ROW_TITLE, num, 1);
}

static void draw_status_and_help(void) {
    vga_fill_row(ROW_STATUS, ' ');
    if (status_msg[0]) {
        vga_put_str(0, ROW_STATUS, status_msg, 0);
    }

    vga_fill_row(ROW_HELP1, ' ');
    vga_fill_row(ROW_HELP2, ' ');
    vga_put_str(0, ROW_HELP1,
        "^O Save   ^R Load   ^W Find   ^G/F3 Next  ^_/M-G GoTo   ^K CutLn   ^U Paste", 0);
    vga_put_str(0, ROW_HELP2,
        "^X Exit   ^N New    ^A Home   ^E End      ^Y PgUp       ^V PgDn    ^L Redraw", 0);
}

static void draw_viewport(void) {
    uint16_t len = doc_len();
    uint16_t p = 0;
    uint16_t ln = 0;
    uint8_t  row;

    /* Advance p to the first character of view_line */
    while (p < len && ln < view_line) {
        if (doc_get(p) == '\n') ln++;
        p++;
    }

    for (row = 0; row < VIEW_ROWS; row++) {
        volatile uint8_t *dst = VGA_MEM + row_off[ROW_TEXT_START + row];
        uint8_t x = 0;
        uint16_t col = 0;
        uint8_t overflow_right = 0;

        while (p < len) {
            uint8_t c = doc_get(p++);
            if (c == '\n') break;

            if (c == '\t') {
                uint16_t next_col = advance_col(col, '\t');
                while (col < next_col) {
                    if (col >= view_col) {
                        if (x < VGA_COLS) {
                            dst[x++] = ' ';
                        } else {
                            overflow_right = 1;
                        }
                    }
                    col++;
                }
            } else {
                uint8_t disp = (c >= 0x20u && c <= 0x7Eu) ? c : '.';
                if (col >= view_col) {
                    if (x < VGA_COLS) {
                        dst[x++] = disp;
                    } else {
                        overflow_right = 1;
                    }
                }
                col++;
            }
        }

        while (x < VGA_COLS) {
            dst[x++] = ' ';
        }

        /* Classic nano horizontal-overflow markers */
        if (view_col > 0 && col > 0) {
            dst[0] = '<';
        }
        if (overflow_right) {
            dst[VGA_COLS - 1u] = '>';
        }
    }
}

static void render_all(void) {
    update_cursor_metrics();
    draw_title_bar();
    draw_viewport();
    draw_status_and_help();
}

/* ============================================================================
 * UART Input + Terminal Escape Sequence Decoder (with Blinking VGA Cursor)
 * ============================================================================ */
static int16_t uart_getc_timeout(uint16_t loops) {
    while (loops > 0) {
        if (UART_STATUS & UART_STATUS_RX_READY) {
            return (int16_t)UART_DATA;
        }
        loops--;
    }
    return -1;
}

static uint8_t wait_byte_with_cursor(uint8_t cx, uint8_t cy) {
    volatile uint8_t *cell = VGA_MEM + row_off[cy] + cx;
    uint8_t orig = *cell;
    uint8_t shown = 0;
    uint16_t ticks = 0;

    /* Show cursor immediately */
#if CURSOR_USE_BIT7
    *cell = (uint8_t)(orig ^ 0x80u);
#else
    *cell = (orig == '_') ? '|' : '_';
#endif
    shown = 1;

    while (!(UART_STATUS & UART_STATUS_RX_READY)) {
        ticks++;
        if (ticks == 25000u) {
            ticks = 0;
            shown = (uint8_t)!shown;
            if (shown) {
#if CURSOR_USE_BIT7
                *cell = (uint8_t)(orig ^ 0x80u);
#else
                *cell = (orig == '_') ? '|' : '_';
#endif
            } else {
                *cell = orig;
            }
        }
    }

    *cell = orig;
    return UART_DATA;
}

static uint16_t read_key(uint8_t cx, uint8_t cy) {
    uint8_t c = wait_byte_with_cursor(cx, cy);
    int16_t n1, n2, n3;

    if (c != 0x1Bu) {
        return (uint16_t)c;
    }

    /* Short timeout distinguishes standalone ESC from escape sequence */
    n1 = uart_getc_timeout(6000u);
    if (n1 < 0) {
        return KEY_ESC;
    }

    if (n1 == '[') {
        /* CSI sequence: ESC [ ... */
        n2 = uart_getc_timeout(6000u);
        if (n2 < 0) return KEY_ESC;

        switch (n2) {
            case 'A': return KEY_UP;
            case 'B': return KEY_DOWN;
            case 'C': return KEY_RIGHT;
            case 'D': return KEY_LEFT;
            case 'H': return KEY_HOME;
            case 'F': return KEY_END;
            default:
                break;
        }

        if (n2 >= '0' && n2 <= '9') {
            uint16_t code = (uint16_t)(n2 - '0');
            /* Consume digits / modifiers until final CSI byte (0x40..0x7E) */
            for (;;) {
                n3 = uart_getc_timeout(6000u);
                if (n3 < 0) return KEY_NONE;
                if (n3 >= '0' && n3 <= '9') {
                    code = (uint16_t)(code * 10u + (uint16_t)(n3 - '0'));
                } else if (n3 == ';') {
                    /* Drain modifier parameter until final byte */
                    do {
                        n3 = uart_getc_timeout(6000u);
                    } while (n3 >= 0 && (n3 < 0x40 || n3 > 0x7E));
                    if (n3 == 'A') return KEY_UP;
                    if (n3 == 'B') return KEY_DOWN;
                    if (n3 == 'C') return KEY_RIGHT;
                    if (n3 == 'D') return KEY_LEFT;
                    if (n3 == 'H') return KEY_HOME;
                    if (n3 == 'F') return KEY_END;
                    return KEY_NONE;
                } else if (n3 == '~') {
                    switch (code) {
                        case 1: case 7: return KEY_HOME;
                        case 3:         return KEY_DEL;
                        case 4: case 8: return KEY_END;
                        case 5:         return KEY_PGUP;
                        case 6:         return KEY_PGDN;
                        default:        return KEY_NONE;
                    }
                } else if (n3 >= 0x40 && n3 <= 0x7E) {
                    return KEY_NONE;
                }
            }
        }
        return KEY_NONE;
    }

    if (n1 == 'O') {
        /* SS3 sequence (PuTTY / xterm application mode): ESC O ... */
        n2 = uart_getc_timeout(6000u);
        switch (n2) {
            case 'A': return KEY_UP;
            case 'B': return KEY_DOWN;
            case 'C': return KEY_RIGHT;
            case 'D': return KEY_LEFT;
            case 'H': return KEY_HOME;
            case 'F': return KEY_END;
            case 'R': return KEY_F3;
            default:  return KEY_NONE;
        }
    }

    /* Alt+key sequences (nano standard) */
    if (n1 == 'w' || n1 == 'W') return KEY_ALT_W;
    if (n1 == 'g' || n1 == 'G') return KEY_ALT_G;

    return KEY_NONE;
}

/* ============================================================================
 * Interactive Status-Line Prompt
 * Returns 1 on Enter, 0 on Cancel (ESC or ^C).
 * ============================================================================ */
static uint8_t prompt_line(const char *label, char *out, uint8_t max_len) {
    uint8_t label_len = (uint8_t)str_len(label);
    uint8_t len = (uint8_t)str_len(out);
    uint16_t key;

    for (;;) {
        uint8_t cx = (uint8_t)(label_len + len);
        if (cx >= VGA_COLS) cx = (uint8_t)(VGA_COLS - 1u);

        vga_fill_row(ROW_STATUS, ' ');
        vga_put_str(0, ROW_STATUS, label, 0);
        vga_put_str(label_len, ROW_STATUS, out, 0);

        key = read_key(cx, ROW_STATUS);
        if (key == '\r' || key == '\n') {
            out[len] = '\0';
            return 1;
        }
        if (key == KEY_ESC || key == CTRL_KEY('C')) {
            return 0;
        }
        if (key == 0x08u || key == 0x7Fu) {
            if (len > 0) {
                len--;
                out[len] = '\0';
            }
        } else if (key >= 0x20u && key <= 0x7Eu && len < max_len) {
            out[len++] = (char)key;
            out[len] = '\0';
        }
    }
}

/* ============================================================================
 * SD Disk Storage (~nano.<filename>)
 * ============================================================================ */
static void make_disk_name(const char *user_name, char *full_out) {
    uint8_t i = 0;
    uint8_t has_prefix = 1;

    /* Avoid double-prefixing if user already typed "~nano." */
    for (i = 0; i < APP_PREFIX_LEN; i++) {
        if (user_name[i] != APP_PREFIX[i]) {
            has_prefix = 0;
            break;
        }
    }

    if (has_prefix) {
        str_copy(full_out, user_name, 31u);
    } else {
        for (i = 0; i < APP_PREFIX_LEN; i++) {
            full_out[i] = APP_PREFIX[i];
        }
        str_copy(full_out + APP_PREFIX_LEN, user_name, NAME_MAX_LEN);
    }
}

static uint8_t is_invalid_sector(uint32_t sec) {
    return (sec == DISK_INVALID_SECTOR || sec == 0xFFFFUL);
}

static void cmd_save(void) {
    char name_in[NAME_MAX_LEN + 1];
    char disk_name[32];
    char num[8];
    uint32_t sec;
    uint16_t after_len;
    uint16_t total;
    uint8_t nul = 0;

    str_copy(name_in, cur_filename, NAME_MAX_LEN);
    if (!prompt_line("Save as (~nano.): ", name_in, NAME_MAX_LEN)) {
        set_status("[ Save cancelled ]");
        return;
    }
    if (name_in[0] == '\0') {
        set_status("[ Save cancelled: empty name ]");
        return;
    }

    make_disk_name(name_in, disk_name);
    if (!sd_is_init) sd_init_card(disk_bank);

    sec = disk_find_disk(disk_name);
    if (is_invalid_sector(sec)) {
        sec = disk_create_disk(disk_name);
        if (is_invalid_sector(sec)) {
            set_status("[ Error: unable to create disk entry ]");
            return;
        }
    }

    if (gap_start > 0) {
        disk_write_buf(sec, 0, buf, gap_start);
    }
    after_len = (uint16_t)(TEXT_BUF_MAX - gap_end);
    if (after_len > 0) {
        disk_write_buf(sec, (uint32_t)gap_start, &buf[gap_end], after_len);
    }

    total = (uint16_t)(gap_start + after_len);
    /* Write NUL terminator to mark EOF cleanly when overwriting longer files */
    disk_write_buf(sec, (uint32_t)total, &nul, 1u);

    str_copy(cur_filename, name_in, NAME_MAX_LEN);
    dirty = 0;

    /* Build status message */
    str_copy(status_msg, "[ Saved ", VGA_COLS);
    u16_to_str(total, num);
    str_copy(status_msg + str_len(status_msg), num, (uint16_t)(VGA_COLS - str_len(status_msg)));
    str_copy(status_msg + str_len(status_msg), "B to ", (uint16_t)(VGA_COLS - str_len(status_msg)));
    str_copy(status_msg + str_len(status_msg), disk_name, (uint16_t)(VGA_COLS - str_len(status_msg)));
    str_copy(status_msg + str_len(status_msg), " ]", (uint16_t)(VGA_COLS - str_len(status_msg)));
}

static void cmd_load(void) {
    char name_in[NAME_MAX_LEN + 1];
    char disk_name[32];
    char num[8];
    uint32_t sec;
    uint32_t off = 0;
    uint16_t out_pos = 0;
    uint8_t done = 0;
    uint8_t prev_cr = 0;

    str_copy(name_in, cur_filename, NAME_MAX_LEN);
    if (!prompt_line("Load file (~nano.): ", name_in, NAME_MAX_LEN)) {
        set_status("[ Load cancelled ]");
        return;
    }
    if (name_in[0] == '\0') {
        set_status("[ Load cancelled: empty name ]");
        return;
    }

    make_disk_name(name_in, disk_name);
    if (!sd_is_init) sd_init_card(disk_bank);

    sec = disk_find_disk(disk_name);
    if (is_invalid_sector(sec)) {
        str_copy(status_msg, "[ Not found: ", VGA_COLS);
        str_copy(status_msg + str_len(status_msg), disk_name, (uint16_t)(VGA_COLS - str_len(status_msg)));
        str_copy(status_msg + str_len(status_msg), " ]", (uint16_t)(VGA_COLS - str_len(status_msg)));
        return;
    }

    gap_clear();

    while (!done && out_pos < TEXT_BUF_MAX && off < 48640UL) {
        uint16_t i;
        disk_read_buf(sec, off, io_chunk, (uint16_t)sizeof(io_chunk));
        off += (uint32_t)sizeof(io_chunk);

        for (i = 0; i < sizeof(io_chunk); i++) {
            uint8_t c = io_chunk[i];
            if (c == 0x00u) {
                done = 1;
                break;
            }
            /* Normalize CRLF / CR to LF */
            if (c == '\r') {
                if (out_pos < TEXT_BUF_MAX) buf[out_pos++] = '\n';
                prev_cr = 1;
            } else if (c == '\n' && prev_cr) {
                prev_cr = 0;
            } else {
                prev_cr = 0;
                if (out_pos < TEXT_BUF_MAX) buf[out_pos++] = c;
            }
            if (out_pos >= TEXT_BUF_MAX) {
                done = 1;
                break;
            }
        }
    }

    gap_start = out_pos;
    gap_end = TEXT_BUF_MAX;
    gap_move(0);
    dirty = 0;
    str_copy(cur_filename, name_in, NAME_MAX_LEN);

    str_copy(status_msg, "[ Loaded ", VGA_COLS);
    u16_to_str(out_pos, num);
    str_copy(status_msg + str_len(status_msg), num, (uint16_t)(VGA_COLS - str_len(status_msg)));
    str_copy(status_msg + str_len(status_msg), "B from ", (uint16_t)(VGA_COLS - str_len(status_msg)));
    str_copy(status_msg + str_len(status_msg), disk_name, (uint16_t)(VGA_COLS - str_len(status_msg)));
    str_copy(status_msg + str_len(status_msg), " ]", (uint16_t)(VGA_COLS - str_len(status_msg)));
}

/* ============================================================================
 * Navigation, Search, Go To Line, and Cut/Paste
 * ============================================================================ */
static void move_up(uint8_t lines) {
    while (lines > 0) {
        uint16_t ls = line_start(gap_start);
        uint16_t prev_end, prev_start;
        if (ls == 0) break;
        prev_end = (uint16_t)(ls - 1u);
        prev_start = line_start(prev_end);
        gap_move(pos_for_col(prev_start, prev_end, desired_col));
        lines--;
    }
}

static void move_down(uint8_t lines) {
    uint16_t len = doc_len();
    while (lines > 0) {
        uint16_t le = line_end(gap_start);
        uint16_t next_start, next_end;
        if (le >= len) break;
        next_start = (uint16_t)(le + 1u);
        next_end = line_end(next_start);
        gap_move(pos_for_col(next_start, next_end, desired_col));
        lines--;
    }
}

static void cmd_goto_line(void) {
    char num_in[8];
    uint16_t target;
    uint16_t len = doc_len();
    uint16_t p = 0;
    uint16_t ln = 1;

    num_in[0] = '\0';
    if (!prompt_line("Go to line #: ", num_in, 6u)) {
        set_status("[ Cancelled ]");
        return;
    }
    target = str_to_u16(num_in);
    if (target == 0) target = 1;

    while (p < len && ln < target) {
        if (doc_get(p) == '\n') ln++;
        p++;
    }
    gap_move(p);
    desired_col = 0;
    set_status("");
}

static uint8_t match_at(uint16_t pos, const char *needle, uint16_t nlen) {
    uint16_t i;
    for (i = 0; i < nlen; i++) {
        if (to_lower(doc_get((uint16_t)(pos + i))) != to_lower((uint8_t)needle[i])) {
            return 0;
        }
    }
    return 1;
}

static void find_next_internal(void) {
    uint16_t nlen = str_len(last_search);
    uint16_t len = doc_len();
    uint16_t start, p;

    if (nlen == 0) {
        set_status("[ No previous search ]");
        return;
    }
    if (len < nlen) {
        set_status("[ Not found ]");
        return;
    }

    start = (gap_start < len) ? (uint16_t)(gap_start + 1u) : 0u;

    /* Search forward to end of buffer */
    for (p = start; p + nlen <= len; p++) {
        if (match_at(p, last_search, nlen)) {
            gap_move(p);
            desired_col = col_at_pos(gap_start);
            set_status("[ Match found ]");
            return;
        }
    }

    /* Wrap around from start of buffer */
    for (p = 0; p < start && p + nlen <= len; p++) {
        if (match_at(p, last_search, nlen)) {
            gap_move(p);
            desired_col = col_at_pos(gap_start);
            set_status("[ Search wrapped to top ]");
            return;
        }
    }

    set_status("[ Not found ]");
}

static void cmd_find(void) {
    char query[SEARCH_MAX_LEN + 1];
    query[0] = '\0';

    if (!prompt_line("Find (Enter=repeat): ", query, SEARCH_MAX_LEN)) {
        set_status("[ Search cancelled ]");
        return;
    }
    if (query[0] != '\0') {
        str_copy(last_search, query, SEARCH_MAX_LEN);
    }
    find_next_internal();
}

static void cmd_cut_line(void) {
    uint16_t ls = line_start(gap_start);
    uint16_t le = line_end(gap_start);
    uint16_t len = doc_len();
    uint16_t end_del = (le < len) ? (uint16_t)(le + 1u) : le;
    uint16_t count = (uint16_t)(end_del - ls);
    uint16_t i;

    gap_move(ls);
    cut_len = (count < CUT_BUF_MAX) ? count : CUT_BUF_MAX;
    for (i = 0; i < cut_len; i++) {
        cut_buf[i] = doc_get((uint16_t)(gap_start + i));
    }
    for (i = 0; i < count; i++) {
        gap_delete();
    }
    desired_col = 0;
    set_status("[ Cut line ]");
}

static void cmd_paste_line(void) {
    uint16_t i;
    if (cut_len == 0) return;
    for (i = 0; i < cut_len; i++) {
        if (!gap_insert(cut_buf[i])) {
            set_status("[ Buffer full ]");
            return;
        }
    }
    desired_col = col_at_pos(gap_start);
    set_status("[ Pasted ]");
}

static uint8_t confirm_discard(const char *action_prompt) {
    uint16_t key;
    if (!dirty) return 1;

    vga_fill_row(ROW_STATUS, ' ');
    vga_put_str(0, ROW_STATUS, action_prompt, 0);
    for (;;) {
        key = read_key((uint8_t)str_len(action_prompt), ROW_STATUS);
        if (key == 'y' || key == 'Y') return 1;
        if (key == 'n' || key == 'N' || key == KEY_ESC || key == CTRL_KEY('C')) {
            set_status("[ Cancelled ]");
            return 0;
        }
    }
}

/* ============================================================================
 * Main Loop
 * ============================================================================ */
int main(void) {
    uint8_t running = 1;

    /* Ensure 80x50 VGA textmode */
    VIDEO_CTRL = 0;
    c_clear(' ');

    if (!sd_is_init) {
        sd_init_card(disk_bank);
    }

    gap_clear();
    cur_filename[0] = '\0';
    last_search[0] = '\0';
    cut_len = 0;
    set_status("Ready. Files save/load under ~nano.<name>");

    while (running) {
        uint16_t key;
        uint8_t cx, cy;

        render_all();
        cx = (uint8_t)(cur_col - view_col);
        cy = (uint8_t)(ROW_TEXT_START + (cur_line - view_line));
        key = read_key(cx, cy);

        /* Clear transient status message on next action */
        status_msg[0] = '\0';

        switch (key) {
            case KEY_NONE:
            case KEY_ESC:
                break;

            /* Navigation */
            case KEY_UP:
                move_up(1u);
                break;
            case KEY_DOWN:
                move_down(1u);
                break;
            case KEY_LEFT:
                if (gap_start > 0) gap_move((uint16_t)(gap_start - 1u));
                desired_col = col_at_pos(gap_start);
                break;
            case KEY_RIGHT:
                if (gap_start < doc_len()) gap_move((uint16_t)(gap_start + 1u));
                desired_col = col_at_pos(gap_start);
                break;
            case KEY_HOME:
            case CTRL_KEY('A'):
                gap_move(line_start(gap_start));
                desired_col = 0;
                break;
            case KEY_END:
            case CTRL_KEY('E'):
                gap_move(line_end(gap_start));
                desired_col = col_at_pos(gap_start);
                break;
            case KEY_PGUP:
            case CTRL_KEY('Y'):
                move_up(VIEW_ROWS);
                break;
            case KEY_PGDN:
            case CTRL_KEY('V'):
                move_down(VIEW_ROWS);
                break;

            /* File & Buffer Commands */
            case CTRL_KEY('O'):
                cmd_save();
                break;
            case CTRL_KEY('R'):
                if (confirm_discard("Unsaved changes! Load anyway? (y/n): ")) {
                    cmd_load();
                }
                break;
            case CTRL_KEY('N'):
                if (confirm_discard("Unsaved changes! Clear buffer? (y/n): ")) {
                    gap_clear();
                    cur_filename[0] = '\0';
                    set_status("[ New buffer ]");
                }
                break;
            case CTRL_KEY('X'):
                if (confirm_discard("Unsaved changes! Exit without saving? (y/n): ")) {
                    running = 0;
                }
                break;

            /* Search & Jump */
            case CTRL_KEY('W'):
                cmd_find();
                break;
            case CTRL_KEY('G'):
            case KEY_ALT_W:
            case KEY_F3:
                find_next_internal();
                break;
            case 0x1Fu:         /* Ctrl+_ or Ctrl+/ */
            case CTRL_KEY('T'):
            case KEY_ALT_G:
                cmd_goto_line();
                break;

            /* Editing */
            case CTRL_KEY('K'):
                cmd_cut_line();
                break;
            case CTRL_KEY('U'):
                cmd_paste_line();
                break;
            case CTRL_KEY('L'):
                c_clear(' ');
                break;
            case 0x08u:         /* Backspace (^H) */
            case 0x7Fu:         /* DEL (most terminals send 0x7F for Backspace) */
                gap_backspace();
                desired_col = col_at_pos(gap_start);
                break;
            case KEY_DEL:
            case CTRL_KEY('D'):
                gap_delete();
                desired_col = col_at_pos(gap_start);
                break;
            case '\r':
            case '\n':
                if (!gap_insert('\n')) set_status("[ Buffer full ]");
                desired_col = 0;
                break;
            case '\t':
                if (!gap_insert('\t')) set_status("[ Buffer full ]");
                desired_col = col_at_pos(gap_start);
                break;

            default:
                if (key >= 0x20u && key <= 0x7Eu) {
                    if (!gap_insert((uint8_t)key)) {
                        set_status("[ Buffer full ]");
                    }
                    desired_col = col_at_pos(gap_start);
                }
                break;
        }
    }

    c_clear(' ');
    c_gotoxy(0, 0);
    c_puts("Exited ~nano.\n");
    return 0;
}
