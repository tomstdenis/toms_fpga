/*
 * TimmyBASIC 2.0 - tokenised integer BASIC for timmy65 (65C02 / cc65)
 *
 * Statements: PRINT/?  INPUT  GET  LET  IF..THEN  GOTO  GOSUB  RETURN
 *   ON x GOTO/GOSUB  FOR..TO..STEP  NEXT  DIM  DATA  READ  RESTORE
 *   HOME  HTAB  VTAB  PLOT  HLIN x1,x2 AT y[,ch]  VLIN y1,y2 AT x[,ch]
 *   SCROLL n  POKE  WAIT  REM  END  STOP
 * Commands:   RUN  LIST [a[-b]]  NEW  DEMO  HELP  BYE
 * Functions:  PEEK SCRN RND ABS SGN SIN COS KEY FRE
 *   SIN/COS: 256 steps per turn, result -64..64
 *
 * Ctrl-C breaks out of a running program.
 */

#include <stdint.h>
#include <stddef.h>
#include "timmy65.h"

#define PROG_SIZE   8192u
#define LINE_MAX    80u
#define GOSUB_MAX   16u
#define FOR_MAX     8u
#define ARR_MAX     512u

/* --- Keywords. Order must match the token enum. --- */
enum {
    T_PRINT = 0x80, T_INPUT, T_GET, T_LET, T_IF, T_THEN, T_GOTO, T_GOSUB,
    T_RETURN, T_FOR, T_TO, T_STEP, T_NEXT, T_HOME, T_HTAB, T_VTAB, T_PLOT,
    T_HLIN, T_VLIN, T_AT, T_SCROLL, T_POKE, T_WAIT, T_REM, T_END, T_STOP,
    T_DIM, T_DATA, T_READ, T_RESTORE, T_ON, T_RUN, T_LIST, T_NEW, T_DEMO,
    T_HELP, T_BYE, T_AND, T_OR, T_NOT, T_MOD, T_PEEK, T_SCRN, T_RND, T_ABS,
    T_SGN, T_SIN, T_COS, T_KEY, T_FRE, T_CHR, T_TAB, T_END_OF_LIST
};

static const char *const kw[T_END_OF_LIST - 0x80] = {
    "PRINT","INPUT","GET","LET","IF","THEN","GOTO","GOSUB",
    "RETURN","FOR","TO","STEP","NEXT","HOME","HTAB","VTAB","PLOT",
    "HLIN","VLIN","AT","SCROLL","POKE","WAIT","REM","END","STOP",
    "DIM","DATA","READ","RESTORE","ON","RUN","LIST","NEW","DEMO",
    "HELP","BYE","AND","OR","NOT","MOD","PEEK","SCRN","RND","ABS",
    "SGN","SIN","COS","KEY","FRE","CHR$","TAB"
};

static const uint8_t sine[65] = { 0, 2, 3, 5, 6, 8, 9, 11, 12, 14, 16, 17, 19, 20, 22, 23, 24, 26, 27, 29, 30, 32, 33, 34, 36, 37, 38, 39, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 56, 57, 58, 59, 59, 60, 60, 61, 61, 62, 62, 62, 63, 63, 63, 64, 64, 64, 64, 64, 64 };

/* --- Program: [lo][hi][len][tokens... \0], terminated by lineno 0 --- */
static uint8_t  prog[PROG_SIZE];
static uint16_t prog_end;

static int16_t  vars[26];
static int16_t  arr[ARR_MAX];
static uint16_t arr_base[26], arr_len[26], arr_used;

static char     line_buf[LINE_MAX];
static uint8_t  tok_buf[LINE_MAX];     /* immediate-mode line */
static uint8_t  load_buf[LINE_MAX];    /* scratch for DEMO */
static const uint8_t *tp;
static uint8_t *next_line_ptr;
static uint16_t cur_line;
static uint8_t  running, err_flag, quit_flag;
static uint8_t  key_pending, brk;
static uint16_t rng = 0xACE1u;

static uint16_t    gosub_line[GOSUB_MAX];
static const uint8_t *gosub_tp[GOSUB_MAX];
static uint8_t     gosub_for[GOSUB_MAX];
static uint8_t    *gosub_next[GOSUB_MAX];
static uint8_t     gosub_sp;

static uint8_t     for_var[FOR_MAX];
static int16_t     for_limit[FOR_MAX], for_step[FOR_MAX];
static uint16_t    for_line[FOR_MAX];
static const uint8_t *for_tp[FOR_MAX];
static uint8_t    *for_next[FOR_MAX];
static uint8_t     for_sp;

static uint8_t       *data_line;       /* next line to search for DATA */
static const uint8_t *data_tp;         /* next item, or NULL */

static const uint8_t empty[1] = { 0 };

static int16_t parse_expr(void);
static void    exec_stmt(void);
static void    load_demo(void);

/* ============================ I/O ============================ */
static void out_putc(char c) {
    c_putc(c);
    if (c == '\n') uart_putc_blocking('\r');
    uart_putc_blocking(c);
}

static void out_puts(const char *s) {
    while (*s) out_putc(*s++);
}

static void out_u16(uint16_t u) {
    char buf[6];
    uint8_t i = 0u;
    do {
        buf[i++] = (char)('0' + (u % 10u));
        u /= 10u;
    } while (u);
    while (i) out_putc(buf[--i]);
}

static void out_num(int16_t v) {
    if (v < 0) {
        out_putc('-');
        out_u16((uint16_t)(0u - (uint16_t)v));
    } else {
        out_u16((uint16_t)v);
    }
}

static void error(const char *msg) {
    if (err_flag) return;               /* report only the first */
    out_puts("\n?");
    out_puts(msg);
    out_puts(" ERROR");
    if (cur_line) { out_puts(" IN "); out_u16(cur_line); }
    out_putc('\n');
    running = 0u;
    err_flag = 1u;
}

static void syntax(void) { error("SYNTAX"); }

/* One place reads the UART, so break checks never swallow KEY() input. */
static void poll(void) {
    uint8_t c;
    if ((UART_STATUS & UART_STATUS_RX_READY) == 0u) return;
    c = UART_DATA;
    if (c == 0x03u) brk = 1u;
    else key_pending = c;
}

static uint8_t check_break(void) {
    poll();
    if (!brk) return 0u;
    brk = 0u;
    out_puts("\nBREAK");
    if (cur_line) { out_puts(" IN "); out_u16(cur_line); }
    out_putc('\n');
    running = 0u;
    err_flag = 1u;
    return 1u;
}

/* ============================ Tokeniser ============================ */
static char upcase(char c) {
    return (c >= 'a' && c <= 'z') ? (char)(c - 32) : c;
}
static uint8_t is_alpha(uint8_t c) { return (c >= 'A' && c <= 'Z'); }
static uint8_t is_digit(uint8_t c) { return (c >= '0' && c <= '9'); }

/* Keywords become one byte; strings and REM text are left alone. */
static void tokenize(const char *s, uint8_t *d) {
    uint8_t quoted = 0u, rem = 0u, i, n;
    const char *k;
    while (*s) {
        if (*s == '"') quoted ^= 1u;
        if (quoted || rem || *s == '"') { *d++ = (uint8_t)*s++; continue; }
        if (*s == '?') { *d++ = T_PRINT; ++s; continue; }
        if (is_alpha((uint8_t)upcase(*s))) {
            for (i = 0u; i < T_END_OF_LIST - 0x80; ++i) {
                k = kw[i];
                for (n = 0u; k[n] && upcase(s[n]) == k[n]; ++n) {}
                if (!k[n]) break;
            }
            if (i < T_END_OF_LIST - 0x80) {
                *d++ = (uint8_t)(0x80u + i);
                s += n;
                if (i == T_REM - 0x80) rem = 1u;
                continue;
            }
        }
        *d++ = (uint8_t)upcase(*s++);
    }
    *d = 0u;
}

static void skip_ws(void) {
    while (*tp == ' ') ++tp;
}

static uint8_t match(uint8_t c) {
    skip_ws();
    if (*tp == c) { ++tp; return 1u; }
    return 0u;
}

static uint8_t expect(uint8_t c) {
    if (match(c)) return 1u;
    syntax();
    return 0u;
}

static uint16_t parse_u16(void) {
    uint16_t v = 0u;
    skip_ws();
    while (is_digit(*tp)) v = (uint16_t)(v * 10u + (*tp++ - '0'));
    return v;
}

/* ============================ Program store ============================ */
static void reset_run_state(void) {
    uint8_t i;
    for (i = 0u; i < 26u; ++i) { vars[i] = 0; arr_len[i] = 0u; }
    arr_used = 0u;
    gosub_sp = for_sp = 0u;
    data_line = prog;
    data_tp = NULL;
}

static void prog_new(void) {
    prog[0] = prog[1] = 0u;
    prog_end = 2u;
    reset_run_state();
}

static uint16_t read_u16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint8_t *find_line(uint16_t num, uint8_t *exact) {
    uint8_t *p = prog;
    uint16_t ln;
    *exact = 0u;
    while ((ln = read_u16(p)) != 0u) {
        if (ln >= num) { *exact = (uint8_t)(ln == num); break; }
        p += 3u + p[2];
    }
    return p;
}

static void prog_store(uint16_t num, const uint8_t *text) {
    uint8_t exact, *pos;
    uint16_t old_sz = 0u, new_sz = 0u, len = 0u, tail, i;

    while (*text == ' ') ++text;
    while (text[len]) ++len;
    if (len) { ++len; new_sz = (uint16_t)(3u + len); }

    pos = find_line(num, &exact);
    if (exact) old_sz = (uint16_t)(3u + pos[2]);
    if (prog_end - old_sz + new_sz > PROG_SIZE) { error("OUT OF MEMORY"); return; }

    tail = (uint16_t)((prog + prog_end) - (pos + old_sz));
    if (new_sz > old_sz) {
        for (i = tail; i > 0u; --i) pos[new_sz + i - 1u] = pos[old_sz + i - 1u];
    } else if (new_sz < old_sz) {
        for (i = 0u; i < tail; ++i) pos[new_sz + i] = pos[old_sz + i];
    }
    prog_end = (uint16_t)(prog_end - old_sz + new_sz);

    if (new_sz) {
        pos[0] = (uint8_t)num;
        pos[1] = (uint8_t)(num >> 8);
        pos[2] = (uint8_t)len;
        for (i = 0u; i < len; ++i) pos[3u + i] = text[i];
    }
    data_line = prog;
    data_tp = NULL;
}

/* ============================ Expressions ============================ */
static int16_t rnd16(void) {
    rng ^= rng << 7;
    rng ^= rng >> 9;
    rng ^= rng << 8;
    return (int16_t)(rng & 0x7FFFu);
}

static int16_t isin(uint8_t a) {
    uint8_t q = (uint8_t)(a & 63u);
    int16_t v = sine[(a & 64u) ? 64u - q : q];
    return (a & 128u) ? -v : v;
}

/* Variable or array element named at tp. */
static int16_t *parse_lvalue(void) {
    uint8_t v;
    int16_t i;
    skip_ws();
    if (!is_alpha(*tp)) { syntax(); return NULL; }
    v = (uint8_t)(*tp++ - 'A');
    if (*tp != '(') return &vars[v];
    ++tp;
    i = parse_expr();
    if (!expect(')')) return NULL;
    if ((uint16_t)i >= arr_len[v]) { error("BAD SUBSCRIPT"); return NULL; }
    return &arr[arr_base[v] + (uint16_t)i];
}

static int16_t paren(void) {
    int16_t v;
    if (!expect('(')) return 0;
    v = parse_expr();
    expect(')');
    return v;
}

static int16_t parse_factor(void) {
    int16_t v, x, y;
    int16_t *p;
    uint8_t c;
    skip_ws();
    c = *tp;
    if (is_digit(c)) return (int16_t)parse_u16();
    if (is_alpha(c)) {
        p = parse_lvalue();
        return p ? *p : 0;
    }
    if (c) ++tp;
    switch (c) {
    case '(':
        v = parse_expr();
        expect(')');
        return v;
    case '-': return (int16_t)(-parse_factor());
    case '+': return parse_factor();
    case T_NOT: return (int16_t)!parse_factor();
    case T_PEEK: return (int16_t)(*(volatile uint8_t *)(uintptr_t)(uint16_t)paren());
    case T_RND:
        v = paren();
        return v > 0 ? (int16_t)(rnd16() % v) : 0;
    case T_ABS: v = paren(); return v < 0 ? (int16_t)(-v) : v;
    case T_SGN: v = paren(); return (int16_t)((v > 0) - (v < 0));
    case T_SIN: return isin((uint8_t)paren());
    case T_COS: return isin((uint8_t)(paren() + 64));
    case T_FRE: paren(); return (int16_t)(PROG_SIZE - prog_end);
    case T_KEY:
        if (match('(')) expect(')');
        poll();
        c = key_pending;
        key_pending = 0u;
        return (c >= 'a' && c <= 'z') ? c - 32 : c;   /* always upper case */
    case T_SCRN:
        if (!expect('(')) return 0;
        x = parse_expr();
        if (!expect(',')) return 0;
        y = parse_expr();
        expect(')');
        if ((uint16_t)x >= VGA_COLS || (uint16_t)y >= VGA_ROWS) return 0;
        return *vga_cell_ptr((uint8_t)x, (uint8_t)y);
    }
    syntax();
    return 0;
}

static int16_t parse_term(void) {
    int16_t l = parse_factor(), r;
    uint8_t op;
    for (;;) {
        skip_ws();
        op = *tp;
        if (op != '*' && op != '/' && op != T_MOD) return l;
        ++tp;
        r = parse_factor();
        if (op == '*') l = (int16_t)(l * r);
        else if (r == 0) { error("DIV BY ZERO"); return 0; }
        else if (op == '/') l = (int16_t)(l / r);
        else l = (int16_t)(l % r);
    }
}

static int16_t parse_add(void) {
    int16_t l = parse_term();
    for (;;) {
        skip_ws();
        if (*tp == '+')      { ++tp; l = (int16_t)(l + parse_term()); }
        else if (*tp == '-') { ++tp; l = (int16_t)(l - parse_term()); }
        else return l;
    }
}

static int16_t parse_rel(void) {
    int16_t l = parse_add(), r;
    uint8_t mask = 0u;                 /* 1 '<'  2 '='  4 '>' */
    skip_ws();
    for (;; ++tp) {
        if (*tp == '<') mask |= 1u;
        else if (*tp == '=') mask |= 2u;
        else if (*tp == '>') mask |= 4u;
        else break;
    }
    if (!mask) return l;
    r = parse_add();
    return (int16_t)((mask & (l < r ? 1u : (l == r ? 2u : 4u))) != 0u);
}

static int16_t parse_expr(void) {
    int16_t l = parse_rel(), r;
    for (;;) {
        if (match(T_AND))     { r = parse_rel(); l = (int16_t)(l && r); }
        else if (match(T_OR)) { r = parse_rel(); l = (int16_t)(l || r); }
        else return l;
    }
}

/* ============================ Statements ============================ */
static void jump_to(uint16_t target) {
    uint8_t exact;
    uint8_t *p;
    if (err_flag) return;
    p = find_line(target, &exact);
    if (!exact) { error("UNDEF'D STATEMENT"); return; }
    next_line_ptr = p;
    tp = empty;
    running = 1u;                       /* also makes immediate GOTO work */
}

static void gosub(uint16_t target) {
    if (gosub_sp >= GOSUB_MAX) { error("OUT OF MEMORY"); return; }
    gosub_line[gosub_sp] = cur_line;
    gosub_tp[gosub_sp] = tp;
    gosub_for[gosub_sp] = for_sp;
    gosub_next[gosub_sp] = next_line_ptr;
    ++gosub_sp;
    jump_to(target);
}

static void exec_print(void) {
    uint8_t newline = 1u, tab;
    int16_t v;
    for (;;) {
        skip_ws();
        if (!*tp || *tp == ':' || err_flag) break;
        newline = 1u;
        if (*tp == '"') {
            ++tp;
            while (*tp && *tp != '"') out_putc((char)*tp++);
            if (*tp) ++tp;
        } else if (match(T_CHR)) {
            out_putc((char)paren());
        } else if (match(T_TAB)) {
            v = paren();
            if (v >= 1 && v <= VGA_COLS) c_gotoxy((uint8_t)(v - 1), c_gety());
        } else if (*tp == ';' || *tp == ',') {
            if (*tp++ == ',') {
                tab = (uint8_t)((c_getx() + 8u) & ~7u);
                if (tab >= VGA_COLS) out_putc('\n');
                else c_gotoxy(tab, c_gety());
            }
            newline = 0u;
        } else {
            v = parse_expr();
            if (!err_flag) out_num(v);
        }
    }
    if (newline) out_putc('\n');
}

static void plot(int16_t x, int16_t y, uint8_t ch) {
    if ((uint16_t)x < VGA_COLS && (uint16_t)y < VGA_ROWS) {
        *vga_cell_ptr((uint8_t)x, (uint8_t)y) = ch;
    }
}

/* HLIN a,b AT c[,ch]  and  VLIN a,b AT c[,ch] */
static void exec_line(uint8_t vertical) {
    int16_t a = parse_expr(), b, c, ch;
    if (!expect(',')) return;
    b = parse_expr();
    if (!expect(T_AT)) return;
    c = parse_expr();
    ch = vertical ? 0xBA : 0xCD;
    if (match(',')) ch = parse_expr();
    if (err_flag) return;
    if (a < 0) a = 0;
    if (b >= VGA_COLS) b = VGA_COLS - 1;
    for (; a <= b; ++a) {
        if (vertical) plot(c, a, (uint8_t)ch);
        else          plot(a, c, (uint8_t)ch);
    }
}

static void exec_list(void) {
    uint16_t lo = 0u, hi = 65535u, ln;
    uint8_t *p = prog;
    const uint8_t *s;

    skip_ws();
    if (is_digit(*tp)) {
        lo = hi = parse_u16();
        if (match('-')) {
            skip_ws();
            hi = is_digit(*tp) ? parse_u16() : 65535u;
        }
    }
    while ((ln = read_u16(p)) != 0u && !check_break()) {
        if (ln >= lo && ln <= hi) {
            uint8_t quoted = 0u;
            out_u16(ln);
            out_putc(' ');
            for (s = p + 3u; *s; ++s) {
                if (*s == '"') quoted ^= 1u;
                if (!quoted && *s >= 0x80u && *s < T_END_OF_LIST) out_puts(kw[*s - 0x80u]);
                else out_putc((char)*s);
            }
            out_putc('\n');
        }
        p += 3u + p[2];
    }
}

/* Point data_tp at the next DATA item. */
static uint8_t next_data(void) {
    const uint8_t *s;
    uint8_t quoted;
    if (data_tp) return 1u;
    while (read_u16(data_line)) {
        quoted = 0u;
        for (s = data_line + 3u; *s; ++s) {
            if (*s == '"') quoted ^= 1u;
            else if (!quoted && *s == T_REM) break;
            else if (!quoted && *s == T_DATA) {
                data_tp = s + 1;
                data_line += 3u + data_line[2];
                return 1u;
            }
        }
        data_line += 3u + data_line[2];
    }
    error("OUT OF DATA");
    return 0u;
}

static void exec_read(void) {
    int16_t *dst;
    int16_t v;
    const uint8_t *save;
    do {
        dst = parse_lvalue();
        if (!dst || !next_data()) return;
        save = tp;
        tp = data_tp;
        v = parse_expr();
        data_tp = match(',') ? tp : NULL;
        tp = save;
        *dst = v;
    } while (match(','));
}

static void exec_help(void) {
    out_puts("PRINT INPUT GET IF..THEN GOTO GOSUB RETURN ON FOR NEXT DIM READ DATA\n");
    out_puts("RESTORE HOME HTAB VTAB PLOT HLIN VLIN SCROLL POKE WAIT REM END\n");
    out_puts("PEEK SCRN RND ABS SGN SIN COS KEY FRE   AND OR NOT MOD\n");
    out_puts("RUN LIST NEW DEMO HELP BYE.  CTRL-C BREAKS.\n");
}

static void exec_stmt(void) {
    int16_t a, b, c;
    int16_t *dst;
    uint8_t t, v, i;

    skip_ws();
    t = *tp;
    if (!t || t == ':') return;
    if (t < 0x80u) t = T_LET;
    else ++tp;

    switch (t) {
    case T_LET:
        dst = parse_lvalue();
        if (!dst || !expect('=')) return;
        a = parse_expr();
        if (!err_flag) *dst = a;
        return;
    case T_REM:
    case T_DATA:
        while (*tp) ++tp;
        return;
    case T_PRINT: exec_print(); return;
    case T_HOME:
        c_clear(' ');
        c_gotoxy(0u, 0u);
        return;
    case T_HTAB:
        a = parse_expr();
        if (a >= 1 && a <= VGA_COLS) c_gotoxy((uint8_t)(a - 1), c_gety());
        return;
    case T_VTAB:
        a = parse_expr();
        if (a >= 1 && a <= VGA_ROWS) c_gotoxy(c_getx(), (uint8_t)(a - 1));
        return;
    case T_PLOT:
        a = parse_expr();
        if (!expect(',')) return;
        b = parse_expr();
        c = 0xDB;
        if (match(',')) c = parse_expr();
        if (!err_flag) plot(a, b, (uint8_t)c);
        return;
    case T_HLIN: exec_line(0u); return;
    case T_VLIN: exec_line(1u); return;
    case T_SCROLL:
        a = parse_expr();
        if (a > 0 && a <= VGA_ROWS) c_scroll((uint8_t)a, ' ');
        return;
    case T_POKE:
        a = parse_expr();
        if (!expect(',')) return;
        b = parse_expr();
        if (!err_flag) *(volatile uint8_t *)(uintptr_t)(uint16_t)a = (uint8_t)b;
        return;
    case T_WAIT:                        /* in timer ticks */
        for (a = parse_expr(); a > 0; --a) {
            do {
                if (check_break()) return;
            } while ((INT_PENDING & INT_TIMER_MASK) == 0u);
            INT_PENDING = INT_TIMER_MASK;
        }
        return;
    case T_GOTO: jump_to((uint16_t)parse_expr()); return;
    case T_GOSUB: gosub((uint16_t)parse_expr()); return;
    case T_ON:
        a = parse_expr();
        skip_ws();
        v = *tp;
        if (v != T_GOTO && v != T_GOSUB) { syntax(); return; }
        ++tp;
        c = 0;
        i = 1u;
        do {
            b = (int16_t)parse_u16();
            if (a == i++) c = b;
        } while (match(','));
        if (!c) return;                 /* out of range: fall through */
        if (v == T_GOTO) jump_to((uint16_t)c);
        else gosub((uint16_t)c);
        return;
    case T_RETURN:
        if (!gosub_sp) { error("RETURN WITHOUT GOSUB"); return; }
        --gosub_sp;
        for_sp = gosub_for[gosub_sp];   /* drop loops left open inside */
        cur_line = gosub_line[gosub_sp];
        tp = gosub_tp[gosub_sp];
        next_line_ptr = gosub_next[gosub_sp];
        return;
    case T_IF:
        a = parse_expr();
        if (!match(T_THEN)) { syntax(); return; }
        if (!a) { while (*tp) ++tp; return; }
        skip_ws();
        if (is_digit(*tp)) jump_to(parse_u16());
        else exec_stmt();
        return;
    case T_FOR:
        skip_ws();
        if (!is_alpha(*tp)) { syntax(); return; }
        v = (uint8_t)(*tp++ - 'A');
        if (!expect('=')) return;
        a = parse_expr();
        if (!match(T_TO)) { syntax(); return; }
        b = parse_expr();
        c = 1;
        if (match(T_STEP)) c = parse_expr();
        vars[v] = a;
        for (i = 0u; i < for_sp && for_var[i] != v; ++i) {}
        for_sp = i;                     /* reusing a variable closes its loop */
        if (for_sp >= FOR_MAX) { error("OUT OF MEMORY"); return; }
        for_var[i] = v;
        for_limit[i] = b;
        for_step[i] = c;
        for_line[i] = cur_line;
        for_tp[i] = tp;
        for_next[i] = next_line_ptr;
        ++for_sp;
        return;
    case T_NEXT:
        skip_ws();
        if (is_alpha(*tp)) {
            v = (uint8_t)(*tp++ - 'A');
            while (for_sp && for_var[for_sp - 1u] != v) --for_sp;
        }
        if (!for_sp) { error("NEXT WITHOUT FOR"); return; }
        i = (uint8_t)(for_sp - 1u);
        v = for_var[i];
        vars[v] = (int16_t)(vars[v] + for_step[i]);
        if (for_step[i] >= 0 ? vars[v] <= for_limit[i] : vars[v] >= for_limit[i]) {
            cur_line = for_line[i];
            tp = for_tp[i];
            next_line_ptr = for_next[i];
            check_break();              /* so immediate loops can break */
        } else {
            --for_sp;
        }
        return;
    case T_DIM:
        do {
            skip_ws();
            if (!is_alpha(*tp)) { syntax(); return; }
            v = (uint8_t)(*tp++ - 'A');
            a = paren();
            if (err_flag) return;
            if (arr_len[v]) { error("REDIM'D ARRAY"); return; }
            if (a < 0 || (uint16_t)a >= ARR_MAX - arr_used) { error("OUT OF MEMORY"); return; }
            arr_base[v] = arr_used;
            arr_len[v] = (uint16_t)a + 1u;
            for (b = 0; b <= a; ++b) arr[arr_used++] = 0;
        } while (match(','));
        return;
    case T_READ: exec_read(); return;
    case T_RESTORE: data_line = prog; data_tp = NULL; return;
    case T_INPUT:
        skip_ws();
        if (*tp == '"') {
            ++tp;
            while (*tp && *tp != '"') out_putc((char)*tp++);
            if (*tp) ++tp;
            match(';');
        } else {
            out_puts("? ");
        }
        dst = parse_lvalue();
        if (!dst) return;
        {
            char in[24];
            uint8_t code[24];
            const uint8_t *save = tp;
            c_gets(in, sizeof(in), 1u);
            out_putc('\n');
            tokenize(in, code);
            tp = code;
            *dst = parse_expr();
            tp = save;
        }
        return;
    case T_GET:
        dst = parse_lvalue();
        if (!dst) return;
        while (!key_pending) if (check_break()) return;
        *dst = key_pending;
        key_pending = 0u;
        return;
    case T_END:
    case T_STOP:
        running = 0u;
        next_line_ptr = NULL;
        tp = empty;
        return;
    case T_NEW:
        prog_new();
        running = 0u;
        tp = empty;
        return;
    case T_RUN:
        reset_run_state();
        next_line_ptr = prog;
        running = 1u;
        tp = empty;
        return;
    case T_LIST: exec_list(); return;
    case T_DEMO:
        load_demo();
        running = 0u;
        next_line_ptr = NULL;
        tp = empty;
        return;
    case T_HELP: exec_help(); return;
    case T_BYE:
        quit_flag = 1u;
        running = 0u;
        tp = empty;
        return;
    }
    syntax();
}

/* Run the ':'-separated statements at tp. */
static void exec_line_stmts(void) {
    while (!err_flag) {
        exec_stmt();
        if (!match(':')) {
            if (*tp) syntax();
            break;
        }
    }
}

static void run_loop(void) {
    while (running && !err_flag && !check_break()) {
        if (!next_line_ptr || !read_u16(next_line_ptr)) break;
        cur_line = read_u16(next_line_ptr);
        tp = next_line_ptr + 3u;
        next_line_ptr += 3u + next_line_ptr[2];
        exec_line_stmts();
    }
    running = 0u;
    cur_line = 0u;
}

/* ============================ Built-in demo ============================ */
static const char *const demo[] = {
    "10 REM *** TIMMY65 SHOWCASE ***",
    "20 DIM X(23),Y(23) : M=0",
    "100 GOSUB 800 : REM TITLE + MENU",
    "110 K=0 : FOR W=1 TO 400",
    "120 PLOT 2+RND(76),38+RND(10),32 : PLOT 2+RND(76),38+RND(10),250",
    "130 K=KEY() : IF K THEN 160",
    "140 WAIT 1 : NEXT W",
    "150 M=M+1 : IF M>5 THEN M=1",
    "155 GOTO 170",
    "160 IF K=81 THEN HOME : PRINT \"BACK TO BASIC.\" : END",
    "165 IF K<49 OR K>53 THEN 140",
    "167 M=K-48",
    "170 K=0 : ON M GOSUB 1000,2000,3000,4000,5000",
    "180 GOTO 100",
    "800 HOME : RESTORE : FOR L=0 TO 6",
    "810 FOR R=0 TO 4 : READ N : B=16",
    "820 FOR C=0 TO 4 : IF N<B THEN 840",
    "830 H=2+L*11+C*2 : PLOT H,4+R : PLOT H+1,4+R : N=N-B",
    "840 B=B/2 : NEXT C : NEXT R : NEXT L",
    "850 HLIN 2,77 AT 2 : HLIN 2,77 AT 10",
    "860 VTAB 13 : HTAB 27 : PRINT \"A 65C02 ON AN FPGA. NEAT.\"",
    "870 VTAB 18 : HTAB 30 : PRINT \"1  WARP DRIVE\"",
    "880 VTAB 20 : HTAB 30 : PRINT \"2  FIREWORKS\"",
    "890 VTAB 22 : HTAB 30 : PRINT \"3  DOUBLE HELIX\"",
    "900 VTAB 24 : HTAB 30 : PRINT \"4  THE CLASSIC MAZE\"",
    "910 VTAB 26 : HTAB 30 : PRINT \"5  METEOR DIVE  (A/D)\"",
    "920 VTAB 29 : HTAB 30 : PRINT \"Q  QUIT TO BASIC\"",
    "930 VTAB 33 : HTAB 22 : PRINT \"PICK ONE, OR SIT BACK AND WATCH\"",
    "940 RETURN",
    "950 DATA 31,4,4,4,4, 31,4,4,4,31, 17,27,21,17,17",
    "960 DATA 17,27,21,17,17, 17,10,4,4,4",
    "970 DATA 31,16,31,17,31, 31,16,31,1,31",
    "1000 HOME : FOR I=0 TO 23 : GOSUB 1100 : NEXT I",
    "1010 FOR T=1 TO 150 : FOR I=0 TO 23",
    "1020 PLOT 40+X(I)/8,25+Y(I)/8,32",
    "1030 X(I)=X(I)+X(I)/8 : Y(I)=Y(I)+Y(I)/8",
    "1040 IF ABS(X(I))>311 OR ABS(Y(I))>191 THEN GOSUB 1100",
    "1050 C=250 : IF ABS(X(I))+ABS(Y(I))>120 THEN C=42",
    "1060 PLOT 40+X(I)/8,25+Y(I)/8,C : NEXT I",
    "1070 IF KEY() THEN RETURN",
    "1080 NEXT T : RETURN",
    "1100 X(I)=RND(97)-48 : Y(I)=RND(65)-32",
    "1110 IF ABS(X(I))<8 AND ABS(Y(I))<8 THEN 1100",
    "1120 RETURN",
    "2000 HOME : FOR T=1 TO 8 : X=16+RND(48) : H=10+RND(16)",
    "2010 FOR Y=48 TO H STEP -2 : PLOT X,Y,124 : PLOT X,Y+2,32 : NEXT Y",
    "2020 PLOT X,H,32 : PLOT X,H+1,32",
    "2030 FOR I=0 TO 15 : X(I)=X : Y(I)=H : NEXT I",
    "2040 FOR R=2 TO 14 STEP 2 : C=42 : IF R>8 THEN C=250",
    "2050 FOR I=0 TO 15 : PLOT X(I),Y(I),32",
    "2060 X(I)=X+COS(I*16)*R/48 : Y(I)=H+SIN(I*16)*R/80+R*R/32",
    "2070 PLOT X(I),Y(I),C : NEXT I",
    "2080 IF KEY() THEN RETURN",
    "2090 NEXT R : FOR I=0 TO 15 : PLOT X(I),Y(I),32 : NEXT I",
    "2100 NEXT T : RETURN",
    "3000 HOME : FOR T=1 TO 250",
    "3010 A=40+SIN(T*9)/3 : B=80-A : L=A : R=B",
    "3020 IF A>B THEN L=B : R=A",
    "3030 IF T MOD 3=0 THEN HLIN L,R AT 49,196",
    "3040 PLOT A,49,2 : PLOT B,49,1",
    "3050 SCROLL 1 : IF KEY() THEN RETURN",
    "3060 NEXT T : RETURN",
    "4000 HOME : FOR T=1 TO 3200",
    "4010 PRINT CHR$(47+45*RND(2));",
    "4020 IF KEY() THEN RETURN",
    "4030 NEXT T : RETURN",
    "5000 HOME : S=40 : N=0 : P=0 : REM P=1 ONCE A HUMAN STEERS",
    "5010 PLOT RND(80),49,15 : PLOT RND(80),49,15",
    "5020 IF N MOD 3=0 THEN PLOT RND(80),49,30",
    "5030 PLOT S,6,32 : SCROLL 1 : N=N+1",
    "5040 K=KEY() : IF K=65 THEN S=S-2 : P=1",
    "5050 IF K=68 THEN S=S+2 : P=1",
    "5060 IF K AND K<>65 AND K<>68 THEN RETURN",
    "5070 IF P=0 THEN GOSUB 5200",
    "5080 IF S<0 THEN S=0",
    "5090 IF S>79 THEN S=79",
    "5100 IF SCRN(S,6)<>32 THEN 5300",
    "5110 PLOT S,6,31 : VTAB 1 : HTAB 2 : PRINT \"DEPTH \";N;\"  \";",
    "5120 IF P=0 THEN PRINT \"AUTOPILOT - PRESS A/D\";",
    "5130 IF P=0 AND N>250 THEN RETURN",
    "5140 GOTO 5010",
    "5200 IF SCRN(S,7)=32 AND SCRN(S,8)=32 THEN RETURN",
    "5210 D=1 : IF RND(2) THEN D=-1",
    "5220 IF SCRN(S+D,6)=32 AND SCRN(S+D,7)=32 THEN S=S+D : RETURN",
    "5230 S=S-D : RETURN",
    "5300 PLOT S,6,42 : VTAB 25 : HTAB 30 : PRINT \" CRASH AT DEPTH \";N;\" \"",
    "5310 WAIT 250 : K=KEY() : RETURN",
};

static void load_demo(void) {
    uint8_t i;
    prog_new();
    for (i = 0u; i < sizeof(demo) / sizeof(demo[0]); ++i) {
        tokenize(demo[i], load_buf);
        tp = load_buf;
        {
            uint16_t ln = parse_u16();
            prog_store(ln, tp);
        }
    }
    out_puts("SHOWCASE LOADED. TYPE LIST OR RUN.\n");
}
int main(void) {
    INT_PENDING = INT_TIMER_MASK;
    TIMER_SET_RELOAD(0xFFFFu);

    prog_new();
    c_clear(' ');
    c_gotoxy(0u, 0u);
    out_puts("TIMMYBASIC 2.0 (65C02)\n");
    out_u16((uint16_t)(PROG_SIZE - prog_end));
    out_puts(" BYTES FREE\nTYPE DEMO THEN RUN. HELP LISTS KEYWORDS.\n");

    while (!quit_flag) {
        out_puts("]");
        c_gets(line_buf, sizeof(line_buf), 1u);
        out_putc('\n');

        err_flag = running = brk = 0u;
        key_pending = 0u;
        cur_line = 0u;
        rng ^= rng << 3 ^ line_buf[0];
        if (!rng) rng = 0xACE1u;
        tokenize(line_buf, tok_buf);
        tp = tok_buf;
        skip_ws();
        if (!*tp) continue;

        if (is_digit(*tp)) {
            uint16_t ln = parse_u16();
            if (!ln) syntax();
            else prog_store(ln, tp);
            gosub_sp = for_sp = 0u;     /* saved positions are now stale */
        } else {
            next_line_ptr = NULL;
            exec_line_stmts();
            if (running) run_loop();
        }
    }
    out_puts("BYE!\n");
    return 0;
}