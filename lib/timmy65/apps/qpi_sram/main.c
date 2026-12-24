#include <stdint.h>
#include "timmy65.h"

#define QPI_BANK          0u
#define QPI_DUMMY_NIBBLES 2u
#define SRAM_SIZE_BYTES   0x080000UL  /* 4Mbit = 512 KB (0x000000..0x07FFFF) */
#define CHUNK_LEN         256u

static uint8_t tx_buf[CHUNK_LEN];
static uint8_t rx_buf[CHUNK_LEN];

static uint16_t pass_num = 0;
static uint16_t err_count = 0;
static uint8_t  quit_req = 0;

static uint8_t poll_quit(void) {
    if (quit_req) {
        return 1u;
    }
    if (UART_STATUS & UART_STATUS_RX_READY) {
        uint8_t ch = UART_DATA;
        if (ch == 'q' || ch == 'Q') {
            quit_req = 1u;
            return 1u;
        }
    }
    return 0u;
}

static void print_hex24(uint32_t addr) {
    c_put_hex8((uint8_t)(addr >> 16));
    c_put_hex16((uint16_t)(addr & 0xFFFFu));
}

static void print_u16(uint16_t v) {
    char buf[6];
    uint8_t i = 5u;
    buf[5] = '\0';
    do {
        buf[--i] = (char)('0' + (v % 10u));
        v /= 10u;
    } while (v && i);
    while (i) {
        buf[--i] = ' ';
    }
    c_puts(buf);
}

static void update_header(const char *phase) {
    c_gotoxy(8, 2);
    print_u16(pass_num);
    c_gotoxy(24, 2);
    print_u16(err_count);
    c_gotoxy(8, 3);
    c_puts("                                        ");
    c_gotoxy(8, 3);
    c_puts(phase);
}

static void report_fail(const char *tag, uint32_t addr, uint8_t exp, uint8_t got) {
    ++err_count;
    c_gotoxy(24, 2);
    print_u16(err_count);

    c_gotoxy(0, 12);
    c_puts("LAST FAIL: ");
    c_puts(tag);
    c_puts(" @");
    print_hex24(addr);
    c_puts(" exp=");
    c_put_hex8(exp);
    c_puts(" got=");
    c_put_hex8(got);
    c_puts(" xor=");
    c_put_hex8((uint8_t)(exp ^ got));
    c_puts("   ");
}

static void log_phase_result(uint8_t row, const char *name, uint8_t ok) {
    c_gotoxy(0, row);
    c_puts(name);
    c_gotoxy(28, row);
    c_puts(ok ? "[PASS]" : "[FAIL]");
}

static uint8_t verify_buf(uint32_t addr, uint16_t len, const char *tag) {
    uint16_t i;
    qpi_read_bytes(QPI_BANK, addr, rx_buf, len, QPI_DUMMY_NIBBLES);
    for (i = 0; i < len; ++i) {
        if (rx_buf[i] != tx_buf[i]) {
            report_fail(tag, addr + i, tx_buf[i], rx_buf[i]);
            return 0u;
        }
    }
    return 1u;
}

/* 1. Data-bus & nibble crosstalk patterns at key boundaries */
static uint8_t test_patterns(uint8_t salt) {
    static const uint32_t addrs[5] = {
        0x000000UL,
        0x0000F0UL,  /* crosses 256B page */
        0x0003F0UL,  /* crosses 1KB boundary */
        0x03FF80UL,  /* mid-array / 256KB boundary */
        0x07FF00UL   /* top 256B of 512KB */
    };
    static const uint8_t fixed_pats[4] = { 0x00u, 0xFFu, 0x55u, 0xAAu };
    uint8_t a, p, ok = 1u;
    uint16_t i;

    update_header("1/4 Data-bus & boundary patterns");

    for (a = 0; a < 5u; ++a) {
        if (poll_quit()) return ok;

        /* Fixed bit patterns */
        for (p = 0; p < 4u; ++p) {
            for (i = 0; i < CHUNK_LEN; ++i) {
                tx_buf[i] = fixed_pats[p];
            }
            qpi_write_bytes(QPI_BANK, addrs[a], tx_buf, CHUNK_LEN);
            ok &= verify_buf(addrs[a], CHUNK_LEN, "FIXPAT");
            if (poll_quit()) return ok;
        }

        /* Walking 1s / 0s across both nibbles */
        for (i = 0; i < CHUNK_LEN; ++i) {
            uint8_t bit = (uint8_t)(1u << (i & 7u));
            tx_buf[i] = (i & 8u) ? (uint8_t)~bit : bit;
        }
        qpi_write_bytes(QPI_BANK, addrs[a], tx_buf, CHUNK_LEN);
        ok &= verify_buf(addrs[a], CHUNK_LEN, "WALKBIT");

        /* Salted PRNG-like mix */
        for (i = 0; i < CHUNK_LEN; ++i) {
            tx_buf[i] = (uint8_t)((addrs[a] + i) ^ (i * 13u) ^ salt ^ 0xA5u);
        }
        qpi_write_bytes(QPI_BANK, addrs[a], tx_buf, CHUNK_LEN);
        ok &= verify_buf(addrs[a], CHUNK_LEN, "MIX");
    }

    return ok;
}

/* 2. Walking address-line test (A0..A18) to catch stuck/shorted address lines */
static uint8_t test_address_lines(uint8_t salt) {
    uint8_t bit, ok = 1u;
    uint32_t addr;
    uint8_t val, got;

    update_header("2/4 Walking address lines (A0..A18)");

    /* Base sentinel at 0x000000 */
    val = (uint8_t)(0xA5u ^ salt);
    qpi_write_bytes(QPI_BANK, 0x000000UL, &val, 1u);

    /* Write unique byte at every power-of-two offset */
    for (bit = 0; bit < 19u; ++bit) {
        addr = 1UL << bit;
        val = (uint8_t)((bit + 1u) * 11u ^ salt);
        qpi_write_bytes(QPI_BANK, addr, &val, 1u);
        if (poll_quit()) return ok;
    }

    /* Verify sentinel wasn't clobbered */
    val = (uint8_t)(0xA5u ^ salt);
    qpi_read_bytes(QPI_BANK, 0x000000UL, &got, 1u, QPI_DUMMY_NIBBLES);
    if (got != val) {
        report_fail("ADDR0", 0x000000UL, val, got);
        ok = 0u;
    }

    /* Verify all 19 power-of-two locations */
    for (bit = 0; bit < 19u; ++bit) {
        addr = 1UL << bit;
        val = (uint8_t)((bit + 1u) * 11u ^ salt);
        qpi_read_bytes(QPI_BANK, addr, &got, 1u, QPI_DUMMY_NIBBLES);
        if (got != val) {
            report_fail("ADDRLINE", addr, val, got);
            ok = 0u;
        }
        if (poll_quit()) return ok;
    }

    return ok;
}

/* 3. Odd / unaligned lengths & offsets */
static uint8_t test_unaligned(uint8_t salt) {
    static const uint16_t lens[5] = { 1u, 3u, 7u, 17u, 127u };
    static const uint32_t offs[5] = { 0x000001UL, 0x0000FDUL, 0x010003UL, 0x040005UL, 0x07FF81UL };
    uint8_t k, ok = 1u;
    uint16_t i;

    update_header("3/4 Unaligned & odd-length transfers");

    for (k = 0; k < 5u; ++k) {
        for (i = 0; i < lens[k]; ++i) {
            tx_buf[i] = (uint8_t)((i * 29u) ^ salt ^ (k * 17u));
        }
        qpi_write_bytes(QPI_BANK, offs[k], tx_buf, lens[k]);
        ok &= verify_buf(offs[k], lens[k], "UNALIGN");
        if (poll_quit()) return ok;
    }

    return ok;
}

/* Fill a 256B page buffer with a deterministic address + pass hash */
static void fill_page(uint16_t page, uint8_t salt) {
    uint16_t i;
    uint8_t hi = (uint8_t)(page >> 8);
    uint8_t lo = (uint8_t)(page & 0xFFu);
    uint8_t seed = (uint8_t)(lo ^ (hi * 37u) ^ salt);

    for (i = 0; i < CHUNK_LEN; ++i) {
        tx_buf[i] = (uint8_t)((uint8_t)i ^ seed);
        seed = (uint8_t)(seed + 0x1Du);
    }
}

/* 4. Full 512 KB write-then-verify sweep */
static uint8_t test_full_sweep(uint8_t salt) {
    uint16_t page;
    uint32_t addr;
    uint8_t ok = 1u;

    update_header("4/4 Full 512KB sweep: WRITING...");

    for (page = 0; page < 2048u; ++page) {
        addr = (uint32_t)page << 8;
        fill_page(page, salt);
        qpi_write_bytes(QPI_BANK, addr, tx_buf, CHUNK_LEN);

        if ((page & 63u) == 0u) {
            c_gotoxy(0, 10);
            c_puts("  WR @");
            print_hex24(addr);
            if (poll_quit()) return ok;
        }
    }

    update_header("4/4 Full 512KB sweep: VERIFYING...");

    for (page = 0; page < 2048u; ++page) {
        addr = (uint32_t)page << 8;
        fill_page(page, salt);
        if (!verify_buf(addr, CHUNK_LEN, "SWEEP")) {
            ok = 0u;
        }

        if ((page & 63u) == 0u) {
            c_gotoxy(0, 10);
            c_puts("  RD @");
            print_hex24(addr);
            if (poll_quit()) return ok;
        }
    }

    c_gotoxy(0, 10);
    c_puts("                  ");
    return ok;
}

int main(void) {
    uint8_t salt;
    uint8_t ok1, ok2, ok3, ok4;

    c_clear(' ');
    c_gotoxy(0, 0);
    c_puts("TIMMY65 4MBIT QPI SRAM STRESS TEST (BANK 0) - Press 'q' to quit\n");
    c_puts("==================================================================\n");
    c_puts("PASS:        ERRORS:      \n");
    c_puts("PHASE:\n\n");
    c_puts("  1. Patterns & Boundaries  [....]\n");
    c_puts("  2. Walking Addr A0..A18   [....]\n");
    c_puts("  3. Unaligned Transfers    [....]\n");
    c_puts("  4. Full 512KB Sweep       [....]\n");

    qpi_enter_qio(QPI_BANK);

    while (!poll_quit()) {
        ++pass_num;
        salt = (uint8_t)(pass_num * 0x5Au);

        ok1 = test_patterns(salt);
        log_phase_result(5, "  1. Patterns & Boundaries", ok1);
        if (poll_quit()) break;

        ok2 = test_address_lines(salt);
        log_phase_result(6, "  2. Walking Addr A0..A18 ", ok2);
        if (poll_quit()) break;

        ok3 = test_unaligned(salt);
        log_phase_result(7, "  3. Unaligned Transfers  ", ok3);
        if (poll_quit()) break;

        ok4 = test_full_sweep(salt);
        log_phase_result(8, "  4. Full 512KB Sweep     ", ok4);
        if (poll_quit()) break;
    }

    c_gotoxy(0, 15);
    c_puts("Stopped after ");
    print_u16(pass_num);
    c_puts(" pass(es), ");
    print_u16(err_count);
    c_puts(" error(s).\n");

    return 0;
}