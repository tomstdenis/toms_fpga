/*
 * TimmyBASIC - Applesoft-style Integer BASIC for timmy65 (65C02 / cc65)
 *
 * Statements:
 *   PRINT (with ; , CHR$() TAB()), INPUT, GET, LET (optional),
 *   IF ... THEN <stmt|line>, GOTO, GOSUB, RETURN, FOR ... TO ... [STEP],
 *   NEXT, HOME, HTAB, VTAB, PLOT x,y[,ch], POKE a,v, WAIT n, REM, END, STOP
 *
 * Commands:
 *   RUN, LIST [a[-b]], NEW, DEMO, BYE
 *
 * Functions:
 *   PEEK(a), SCRN(x,y), RND(n), ABS(n), SGN(n), KEY(), FRE(0)
 *
 * Ctrl-C breaks out of a running program.
 */

#include <stdint.h>
#include <stddef.h>
#include "timmy65.h"

/* --- Config --- */
#define PROG_SIZE     8192u
#define LINE_MAX      80u
#define GOSUB_MAX     16u
#define FOR_MAX       8u

/* --- Program storage: [lo][hi][len][text... \0], terminated by lineno=0 --- */
static uint8_t  prog[PROG_SIZE];
static uint16_t prog_end;

/* --- Runtime state --- */
static int16_t  vars[26];
static char     line_buf[LINE_MAX];
static const char *tp;          /* text pointer */
static uint16_t cur_line;       /* 0 = immediate mode */
static uint8_t  running;
static uint8_t  err_flag;
static uint16_t rng = 0xACE1u;

/* --- Stacks --- */
static uint16_t    gosub_line[GOSUB_MAX];
static const char *gosub_tp[GOSUB_MAX];
static uint8_t     gosub_sp;

static uint8_t     for_var[FOR_MAX];
static int16_t     for_limit[FOR_MAX];
static int16_t     for_step[FOR_MAX];
static uint16_t    for_line[FOR_MAX];
static const char *for_tp[FOR_MAX];
static uint8_t     for_sp;

/* --- Forward declarations --- */
static int16_t parse_expr(void);
static void    exec_stmt(void);

/* ============================================================================
 * I/O Helpers (VGA + UART mirror)
 * ============================================================================ */
static void out_putc(char c) {
    c_putc(c);
    if (c == '\n') {
        uart_putc_blocking('\r');
    }
    uart_putc_blocking(c);
}

static void out_puts(const char *s) {
    while (*s) {
        out_putc(*s++);
    }
}

static void out_num(int16_t v) {
    char buf[7];
    uint8_t i = 0u;
    uint16_t u;
    if (v < 0) {
        out_putc('-');
        u = (uint16_t)(-v);
    } else {
        u = (uint16_t)v;
    }
    do {
        buf[i++] = (char)('0' + (u % 10u));
        u /= 10u;
    } while (u > 0u);
    while (i > 0u) {
        out_putc(buf[--i]);
    }
}

static void out_u16(uint16_t u) {
    char buf[6];
    uint8_t i = 0u;
    do {
        buf[i++] = (char)('0' + (u % 10u));
        u /= 10u;
    } while (u > 0u);
    while (i > 0u) {
        out_putc(buf[--i]);
    }
}

static void error(const char *msg) {
    out_puts("\n?");
    out_puts(msg);
    out_puts(" ERROR");
    if (cur_line) {
        out_puts(" IN ");
        out_u16(cur_line);
    }
    out_putc('\n');
    running = 0u;
    err_flag = 1u;
}

static uint8_t check_break(void) {
    if (UART_STATUS & UART_STATUS_RX_READY) {
        if (UART_DATA == 0x03u) { /* Ctrl-C */
            out_puts("\nBREAK");
            if (cur_line) {
                out_puts(" IN ");
                out_u16(cur_line);
            }
            out_putc('\n');
            running = 0u;
            return 1u;
        }
    }
    return 0u;
}

/* ============================================================================
 * String / Lexer Helpers
 * ============================================================================ */
static char upcase(char c) {
    return (c >= 'a' && c <= 'z') ? (char)(c - 32) : c;
}

static uint8_t is_alpha(char c) {
    c = upcase(c);
    return (c >= 'A' && c <= 'Z');
}

static uint8_t is_digit(char c) {
    return (c >= '0' && c <= '9');
}

static void skip_ws(void) {
    while (*tp == ' ' || *tp == '\t') {
        ++tp;
    }
}

static uint8_t match_kw(const char *kw) {
    const char *p = tp;
    skip_ws();
    p = tp;
    while (*kw) {
        if (upcase(*p) != *kw) {
            return 0u;
        }
        ++p;
        ++kw;
    }
    /* Avoid matching prefix of a longer identifier */
    if (is_alpha(*p) && is_alpha(kw[-1])) {
        return 0u;
    }
    tp = p;
    return 1u;
}

static uint8_t match_ch(char c) {
    skip_ws();
    if (*tp == c) {
        ++tp;
        return 1u;
    }
    return 0u;
}

static uint16_t parse_u16(void) {
    uint16_t v = 0u;
    skip_ws();
    while (is_digit(*tp)) {
        v = (uint16_t)(v * 10u + (uint16_t)(*tp - '0'));
        ++tp;
    }
    return v;
}

static uint8_t rnd_next(void) {
    rng ^= rng << 7;
    rng ^= rng >> 9;
    rng ^= rng << 8;
    return (uint8_t)rng;
}

/* ============================================================================
 * Program Buffer Management
 * ============================================================================ */
static void prog_new(void) {
    prog[0] = 0u;
    prog[1] = 0u;
    prog_end = 2u;
}

static uint16_t read_u16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint8_t *find_line(uint16_t num, uint8_t *exact) {
    uint8_t *p = prog;
    uint16_t ln;
    *exact = 0u;
    while ((ln = read_u16(p)) != 0u) {
        if (ln == num) {
            *exact = 1u;
            return p;
        }
        if (ln > num) {
            return p;
        }
        p += 3u + p[2];
    }
    return p;
}

static void prog_store(uint16_t num, const char *text) {
    uint8_t exact;
    uint8_t *pos;
    uint16_t old_sz = 0u, new_sz = 0u, len = 0u;
    uint16_t tail, i;

    while (*text == ' ') ++text;
    while (text[len]) ++len;
    if (len > 0u) {
        ++len; /* include NUL */
        new_sz = (uint16_t)(3u + len);
    }

    pos = find_line(num, &exact);
    if (exact) {
        old_sz = (uint16_t)(3u + pos[2]);
    }

    if ((uint32_t)prog_end - old_sz + new_sz > PROG_SIZE) {
        error("OUT OF MEMORY");
        return;
    }

    tail = (uint16_t)((prog + prog_end) - (pos + old_sz));
    if (new_sz > old_sz) {
        uint16_t diff = (uint16_t)(new_sz - old_sz);
        for (i = tail; i > 0u; --i) {
            pos[old_sz + diff + i - 1u] = pos[old_sz + i - 1u];
        }
    } else if (new_sz < old_sz) {
        uint16_t diff = (uint16_t)(old_sz - new_sz);
        for (i = 0u; i < tail; ++i) {
            pos[new_sz + i] = pos[new_sz + diff + i];
        }
    }

    prog_end = (uint16_t)(prog_end - old_sz + new_sz);

    if (new_sz > 0u) {
        pos[0] = (uint8_t)(num & 0xFFu);
        pos[1] = (uint8_t)(num >> 8);
        pos[2] = (uint8_t)len;
        for (i = 0u; i < len; ++i) {
            pos[3u + i] = (uint8_t)text[i];
        }
    }
}

/* ============================================================================
 * Recursive-Descent Expression Evaluator
 * ============================================================================ */
static int16_t parse_factor(void) {
    int16_t v = 0;
    skip_ws();

    if (match_ch('(')) {
        v = parse_expr();
        if (!match_ch(')')) error("SYNTAX");
        return v;
    }
    if (match_ch('-')) {
        return (int16_t)(-parse_factor());
    }
    if (match_ch('+')) {
        return parse_factor();
    }
    if (match_kw("NOT")) {
        return parse_factor() ? 0 : 1;
    }
    if (match_kw("PEEK")) {
        if (!match_ch('(')) { error("SYNTAX"); return 0; }
        v = parse_expr();
        if (!match_ch(')')) { error("SYNTAX"); return 0; }
        return (int16_t)(*(volatile uint8_t *)(uint16_t)v);
    }
    if (match_kw("SCRN")) {
        int16_t x, y;
        if (!match_ch('(')) { error("SYNTAX"); return 0; }
        x = parse_expr();
        if (!match_ch(',')) { error("SYNTAX"); return 0; }
        y = parse_expr();
        if (!match_ch(')')) { error("SYNTAX"); return 0; }
        if (x < 0 || x >= VGA_COLS || y < 0 || y >= VGA_ROWS) return 0;
        return (int16_t)(*vga_cell_ptr((uint8_t)x, (uint8_t)y));
    }
    if (match_kw("RND")) {
        if (!match_ch('(')) { error("SYNTAX"); return 0; }
        v = parse_expr();
        if (!match_ch(')')) { error("SYNTAX"); return 0; }
        if (v <= 0) return 0;
        return (int16_t)(((uint16_t)rnd_next() | ((uint16_t)rnd_next() << 8)) % (uint16_t)v);
    }
    if (match_kw("ABS")) {
        if (!match_ch('(')) { error("SYNTAX"); return 0; }
        v = parse_expr();
        if (!match_ch(')')) { error("SYNTAX"); return 0; }
        return (v < 0) ? (int16_t)(-v) : v;
    }
    if (match_kw("SGN")) {
        if (!match_ch('(')) { error("SYNTAX"); return 0; }
        v = parse_expr();
        if (!match_ch(')')) { error("SYNTAX"); return 0; }
        return (v > 0) ? 1 : ((v < 0) ? -1 : 0);
    }
    if (match_kw("KEY")) {
        if (match_ch('(')) {
            if (!match_ch(')')) { error("SYNTAX"); return 0; }
        }
        if (UART_STATUS & UART_STATUS_RX_READY) {
            return (int16_t)UART_DATA;
        }
        return 0;
    }
    if (match_kw("FRE")) {
        if (!match_ch('(')) { error("SYNTAX"); return 0; }
        (void)parse_expr();
        if (!match_ch(')')) { error("SYNTAX"); return 0; }
        return (int16_t)(PROG_SIZE - prog_end);
    }
    if (is_digit(*tp)) {
        return (int16_t)parse_u16();
    }
    if (is_alpha(*tp)) {
        uint8_t idx = (uint8_t)(upcase(*tp++) - 'A');
        return vars[idx];
    }

    error("SYNTAX");
    return 0;
}

static int16_t parse_term(void) {
    int16_t lhs = parse_factor();
    for (;;) {
        skip_ws();
        if (*tp == '*') {
            ++tp;
            lhs = (int16_t)(lhs * parse_factor());
        } else if (*tp == '/') {
            int16_t rhs;
            ++tp;
            rhs = parse_factor();
            if (rhs == 0) { error("DIV BY ZERO"); return 0; }
            lhs = (int16_t)(lhs / rhs);
        } else if (match_kw("MOD")) {
            int16_t rhs = parse_factor();
            if (rhs == 0) { error("DIV BY ZERO"); return 0; }
            lhs = (int16_t)(lhs % rhs);
        } else {
            break;
        }
    }
    return lhs;
}

static int16_t parse_add(void) {
    int16_t lhs = parse_term();
    for (;;) {
        skip_ws();
        if (*tp == '+') {
            ++tp;
            lhs = (int16_t)(lhs + parse_term());
        } else if (*tp == '-') {
            ++tp;
            lhs = (int16_t)(lhs - parse_term());
        } else {
            break;
        }
    }
    return lhs;
}

static int16_t parse_rel(void) {
    int16_t lhs = parse_add();
    skip_ws();
    if (*tp == '=') {
        ++tp;
        return (lhs == parse_add()) ? 1 : 0;
    }
    if (tp[0] == '<' && tp[1] == '>') {
        tp += 2;
        return (lhs != parse_add()) ? 1 : 0;
    }
    if (tp[0] == '<' && tp[1] == '=') {
        tp += 2;
        return (lhs <= parse_add()) ? 1 : 0;
    }
    if (tp[0] == '>' && tp[1] == '=') {
        tp += 2;
        return (lhs >= parse_add()) ? 1 : 0;
    }
    if (*tp == '<') {
        ++tp;
        return (lhs < parse_add()) ? 1 : 0;
    }
    if (*tp == '>') {
        ++tp;
        return (lhs > parse_add()) ? 1 : 0;
    }
    return lhs;
}

static int16_t parse_expr(void) {
    int16_t lhs = parse_rel();
    for (;;) {
        if (match_kw("AND")) {
            int16_t rhs = parse_rel();
            lhs = (lhs && rhs) ? 1 : 0;
        } else if (match_kw("OR")) {
            int16_t rhs = parse_rel();
            lhs = (lhs || rhs) ? 1 : 0;
        } else {
            break;
        }
    }
    return lhs;
}

/* ============================================================================
 * Statement Execution
 * ============================================================================ */
static uint8_t *next_line_ptr;

static void jump_to(uint16_t target) {
    uint8_t exact;
    uint8_t *p = find_line(target, &exact);
    if (!exact) {
        error("UNDEF'D STATEMENT");
        return;
    }
    next_line_ptr = p;
    tp = ""; /* end current line */
}

static void exec_print(void) {
    uint8_t need_nl = 1u;
    skip_ws();
    while (*tp && *tp != ':') {
        need_nl = 1u;
        if (*tp == '"') {
            ++tp;
            while (*tp && *tp != '"') {
                out_putc(*tp++);
            }
            if (*tp == '"') ++tp;
        } else if (match_kw("CHR$")) {
            int16_t c;
            if (!match_ch('(')) { error("SYNTAX"); return; }
            c = parse_expr();
            if (!match_ch(')')) { error("SYNTAX"); return; }
            out_putc((char)(c & 0xFF));
        } else if (match_kw("TAB")) {
            int16_t col;
            if (!match_ch('(')) { error("SYNTAX"); return; }
            col = parse_expr();
            if (!match_ch(')')) { error("SYNTAX"); return; }
            if (col < 1) col = 1;
            if (col > VGA_COLS) col = VGA_COLS;
            c_gotoxy((uint8_t)(col - 1), c_gety());
        } else {
            out_num(parse_expr());
            if (err_flag) return;
        }

        skip_ws();
        if (*tp == ';') {
            ++tp;
            need_nl = 0u;
            skip_ws();
        } else if (*tp == ',') {
            uint8_t next_tab = (uint8_t)((c_getx() + 8u) & ~7u);
            ++tp;
            need_nl = 0u;
            if (next_tab >= VGA_COLS) out_putc('\n');
            else c_gotoxy(next_tab, c_gety());
            skip_ws();
        } else {
            break;
        }
    }
    if (need_nl) {
        out_putc('\n');
    }
}

static void exec_wait_ticks(int16_t n) {
    while (n > 0) {
        if (check_break()) return;
        while ((INT_PENDING & INT_TIMER_MASK) == 0u) {
            if (check_break()) return;
        }
        INT_PENDING = INT_TIMER_MASK;
        --n;
    }
}

static void load_demo(void) {
    prog_new();
    prog_store(10u, "HOME : HTAB 28 : PRINT \"TIMMY65 BASIC DEMO\"");
    prog_store(20u, "FOR X = 10 TO 69 : PLOT X, 3, 205 : PLOT X, 46, 205 : NEXT X");
    prog_store(30u, "FOR Y = 4 TO 45 : PLOT 10, Y, 186 : PLOT 69, Y, 186 : NEXT Y");
    prog_store(40u, "X = 40 : Y = 25 : A = 1 : B = 1");
    prog_store(50u, "PLOT X, Y, 32");
    prog_store(60u, "X = X + A : Y = Y + B");
    prog_store(70u, "IF X <= 11 OR X >= 68 THEN A = -A");
    prog_store(80u, "IF Y <= 4 OR Y >= 45 THEN B = -B");
    prog_store(90u, "PLOT X, Y, 15 : WAIT 8 : GOTO 50");
    out_puts("DEMO LOADED. TYPE LIST OR RUN.\n");
}

static void exec_list(void) {
    uint16_t lo = 0u, hi = 65535u;
    uint8_t *p = prog;
    uint16_t ln;

    skip_ws();
    if (is_digit(*tp)) {
        lo = parse_u16();
        hi = lo;
        if (match_ch('-')) {
            skip_ws();
            hi = is_digit(*tp) ? parse_u16() : 65535u;
        }
    }

    while ((ln = read_u16(p)) != 0u) {
        if (ln >= lo && ln <= hi) {
            out_u16(ln);
            out_putc(' ');
            out_puts((const char *)(p + 3u));
            out_putc('\n');
        }
        p += 3u + p[2];
    }
}

static void exec_stmt(void) {
    skip_ws();
    if (!*tp || *tp == ':') return;

    if (match_kw("REM")) {
        while (*tp) ++tp;
        return;
    }
    if (match_kw("PRINT") || match_ch('?')) {
        exec_print();
        return;
    }
    if (match_kw("HOME")) {
        c_clear(' ');
        c_gotoxy(0u, 0u);
        return;
    }
    if (match_kw("HTAB")) {
        int16_t x = parse_expr();
        if (x < 1) x = 1;
        if (x > VGA_COLS) x = VGA_COLS;
        c_gotoxy((uint8_t)(x - 1), c_gety());
        return;
    }
    if (match_kw("VTAB")) {
        int16_t y = parse_expr();
        if (y < 1) y = 1;
        if (y > VGA_ROWS) y = VGA_ROWS;
        c_gotoxy(c_getx(), (uint8_t)(y - 1));
        return;
    }
    if (match_kw("PLOT")) {
        int16_t x = parse_expr();
        int16_t y, ch = 0xDB;
        if (!match_ch(',')) { error("SYNTAX"); return; }
        y = parse_expr();
        if (match_ch(',')) {
            ch = parse_expr();
        }
        if (x >= 0 && x < VGA_COLS && y >= 0 && y < VGA_ROWS) {
            *vga_cell_ptr((uint8_t)x, (uint8_t)y) = (uint8_t)ch;
        }
        return;
    }
    if (match_kw("POKE")) {
        int16_t addr = parse_expr();
        int16_t val;
        if (!match_ch(',')) { error("SYNTAX"); return; }
        val = parse_expr();
        *(volatile uint8_t *)(uint16_t)addr = (uint8_t)val;
        return;
    }
    if (match_kw("WAIT")) {
        exec_wait_ticks(parse_expr());
        return;
    }
    if (match_kw("GOTO")) {
        jump_to((uint16_t)parse_expr());
        return;
    }
    if (match_kw("GOSUB")) {
        uint16_t target = (uint16_t)parse_expr();
        if (gosub_sp >= GOSUB_MAX) { error("OUT OF MEMORY"); return; }
        gosub_line[gosub_sp] = cur_line;
        gosub_tp[gosub_sp]   = tp;
        ++gosub_sp;
        jump_to(target);
        return;
    }
    if (match_kw("RETURN")) {
        uint8_t exact;
        if (gosub_sp == 0u) { error("RETURN WITHOUT GOSUB"); return; }
        --gosub_sp;
        cur_line = gosub_line[gosub_sp];
        tp = gosub_tp[gosub_sp];
        if (cur_line) {
            uint8_t *p = find_line(cur_line, &exact);
            next_line_ptr = exact ? (p + 3u + p[2]) : NULL;
        }
        return;
    }
    if (match_kw("IF")) {
        int16_t cond = parse_expr();
        if (!match_kw("THEN")) { error("SYNTAX"); return; }
        if (cond) {
            skip_ws();
            if (is_digit(*tp)) {
                jump_to(parse_u16());
            } else {
                exec_stmt();
            }
        } else {
            while (*tp) ++tp; /* Applesoft: false IF skips rest of line */
        }
        return;
    }
    if (match_kw("FOR")) {
        uint8_t v;
        int16_t start_v, end_v, step_v = 1;
        skip_ws();
        if (!is_alpha(*tp)) { error("SYNTAX"); return; }
        v = (uint8_t)(upcase(*tp++) - 'A');
        if (!match_ch('=')) { error("SYNTAX"); return; }
        start_v = parse_expr();
        if (!match_kw("TO")) { error("SYNTAX"); return; }
        end_v = parse_expr();
        if (match_kw("STEP")) {
            step_v = parse_expr();
        }
        vars[v] = start_v;
        if (for_sp >= FOR_MAX) { error("OUT OF MEMORY"); return; }
        for_var[for_sp]   = v;
        for_limit[for_sp] = end_v;
        for_step[for_sp]  = step_v;
        for_line[for_sp]  = cur_line;
        for_tp[for_sp]    = tp;
        ++for_sp;
        return;
    }
    if (match_kw("NEXT")) {
        uint8_t v, idx;
        int16_t nv;
        if (for_sp == 0u) { error("NEXT WITHOUT FOR"); return; }
        idx = (uint8_t)(for_sp - 1u);
        skip_ws();
        if (is_alpha(*tp)) {
            v = (uint8_t)(upcase(*tp++) - 'A');
            if (v != for_var[idx]) { error("NEXT WITHOUT FOR"); return; }
        } else {
            v = for_var[idx];
        }
        nv = (int16_t)(vars[v] + for_step[idx]);
        vars[v] = nv;
        if ((for_step[idx] >= 0 && nv <= for_limit[idx]) ||
            (for_step[idx] <  0 && nv >= for_limit[idx])) {
            uint8_t exact;
            cur_line = for_line[idx];
            tp = for_tp[idx];
            if (cur_line) {
                uint8_t *p = find_line(cur_line, &exact);
                next_line_ptr = exact ? (p + 3u + p[2]) : NULL;
            }
        } else {
            --for_sp;
        }
        return;
    }
    if (match_kw("INPUT")) {
        char ibuf[24];
        const char *save_tp;
        uint8_t v;
        skip_ws();
        if (*tp == '"') {
            ++tp;
            while (*tp && *tp != '"') out_putc(*tp++);
            if (*tp == '"') ++tp;
            match_ch(';');
        } else {
            out_puts("? ");
        }
        skip_ws();
        if (!is_alpha(*tp)) { error("SYNTAX"); return; }
        v = (uint8_t)(upcase(*tp++) - 'A');
        c_gets(ibuf, sizeof(ibuf), 1u);
        out_putc('\n');
        save_tp = tp;
        tp = ibuf;
        vars[v] = parse_expr();
        tp = save_tp;
        return;
    }
    if (match_kw("GET")) {
        uint8_t v;
        skip_ws();
        if (!is_alpha(*tp)) { error("SYNTAX"); return; }
        v = (uint8_t)(upcase(*tp++) - 'A');
        vars[v] = (int16_t)uart_getc_blocking();
        return;
    }
    if (match_kw("END") || match_kw("STOP")) {
        running = 0u;
        return;
    }
    if (match_kw("NEW")) {
        prog_new();
        running = 0u;
        return;
    }
    if (match_kw("LIST")) {
        exec_list();
        return;
    }
    if (match_kw("DEMO")) {
        load_demo();
        return;
    }
    if (match_kw("RUN")) {
        uint8_t i;
        for (i = 0u; i < 26u; ++i) vars[i] = 0;
        gosub_sp = 0u;
        for_sp   = 0u;
        next_line_ptr = prog;
        running = 1u;
        tp = "";
        return;
    }

    /* Optional LET + assignment */
    (void)match_kw("LET");
    skip_ws();
    if (is_alpha(*tp)) {
        uint8_t v = (uint8_t)(upcase(*tp++) - 'A');
        if (!match_ch('=')) { error("SYNTAX"); return; }
        vars[v] = parse_expr();
        return;
    }

    error("SYNTAX");
}

static void run_loop(void) {
    while (running && !err_flag) {
        uint16_t ln;
        if (check_break()) break;
        if (!next_line_ptr) {
            running = 0u;
            break;
        }
        ln = read_u16(next_line_ptr);
        if (ln == 0u) {
            running = 0u;
            break;
        }
        cur_line = ln;
        tp = (const char *)(next_line_ptr + 3u);
        next_line_ptr = next_line_ptr + 3u + next_line_ptr[2];

        while (running && !err_flag) {
            exec_stmt();
            skip_ws();
            if (*tp == ':') {
                ++tp;
            } else {
                break;
            }
        }
    }
    cur_line = 0u;
}

int main(void) {
    INT_PENDING = INT_TIMER_MASK;
    TIMER_SET_RELOAD(0xFFFFu);

    prog_new();
    c_clear(' ');
    c_gotoxy(0u, 0u);
    out_puts("TIMMYBASIC 1.0 (65C02)\n");
    out_u16((uint16_t)(PROG_SIZE - prog_end));
    out_puts(" BYTES FREE\n");
    out_puts("TYPE DEMO THEN RUN, OR BYE TO EXIT.\n");

    for (;;) {
        out_puts("]");
        c_gets(line_buf, sizeof(line_buf), 1u);
        out_putc('\n');

        err_flag = 0u;
        cur_line = 0u;
        tp = line_buf;
        skip_ws();
        if (!*tp) continue;

        if (match_kw("BYE")) {
            break;
        }

        if (is_digit(*tp)) {
            uint16_t ln = parse_u16();
            if (ln == 0u) {
                error("SYNTAX");
            } else {
                prog_store(ln, tp);
            }
        } else {
            while (!err_flag) {
                exec_stmt();
                if (running) {
                    run_loop();
                    break;
                }
                skip_ws();
                if (*tp == ':') {
                    ++tp;
                } else {
                    break;
                }
            }
        }
    }

    out_puts("BYE!\n");
    return 0;
}