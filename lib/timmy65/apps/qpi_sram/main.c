#include <stdint.h>
#include "timmy65.h"

#define QPI_BANK          0u
#define QPI_DUMMY_NIBBLES 2u     /* Adjust to match your 4Mbit SRAM datasheet */
#define TEST_CHUNK_LEN    128u

static uint8_t tx_buf[TEST_CHUNK_LEN];
static uint8_t rx_buf[TEST_CHUNK_LEN];

static int poll_quit(void) {
    if (UART_STATUS & UART_STATUS_RX_READY) {
        uint8_t ch = UART_DATA;
        if (ch == 'q' || ch == 'Q') {
            return 1;
        }
    }
    return 0;
}

static void print_hex8(uint8_t v) {
    static const char hex[] = "0123456789ABCDEF";
    char s[3];
    s[0] = hex[(v >> 4) & 0x0Fu];
    s[1] = hex[v & 0x0Fu];
    s[2] = '\0';
    c_puts(s);
}

static void print_hex24(uint32_t addr) {
    print_hex8((uint8_t)(addr >> 16));
    print_hex8((uint8_t)(addr >> 8));
    print_hex8((uint8_t)(addr & 0xFFu));
}

static uint8_t verify_region(uint32_t addr, const uint8_t *expected, uint16_t len, const char *tag) {
    uint16_t i;

    qpi_read_bytes(QPI_BANK, addr, rx_buf, len, QPI_DUMMY_NIBBLES);

    for (i = 0; i < len; ++i) {
        if (rx_buf[i] != expected[i]) {
            c_puts("FAIL ");
            c_puts(tag);
            c_puts(" @");
            print_hex24(addr + i);
            c_puts(" exp=");
            print_hex8(expected[i]);
            c_puts(" got=");
            print_hex8(rx_buf[i]);
            c_puts("\n");
            return 0u;
        }
    }

    c_puts("PASS ");
    c_puts(tag);
    c_puts(" @");
    print_hex24(addr);
    c_puts("\n");
    return 1u;
}

static uint8_t run_pattern_test(uint32_t addr, uint8_t (*gen)(uint16_t, uint32_t), const char *tag) {
    uint16_t i;

    for (i = 0; i < TEST_CHUNK_LEN; ++i) {
        tx_buf[i] = gen(i, addr);
    }

    qpi_write_bytes(QPI_BANK, addr, tx_buf, TEST_CHUNK_LEN);
    return verify_region(addr, tx_buf, TEST_CHUNK_LEN, tag);
}

static uint8_t pat_55(uint16_t i, uint32_t addr) {
    (void)i; (void)addr;
    return 0x55u;
}

static uint8_t pat_aa(uint16_t i, uint32_t addr) {
    (void)i; (void)addr;
    return 0xAAu;
}

static uint8_t pat_walk(uint16_t i, uint32_t addr) {
    return (uint8_t)((addr + i) ^ (i * 13u) ^ 0xA5u);
}

int main(void) {
    uint8_t ok = 1u;
    uint32_t probe_addrs[4];
    uint8_t b;

    probe_addrs[0] = 0x000000UL;   /* Start of 4Mbit SRAM */
    probe_addrs[1] = 0x0000F0UL;   /* Crosses 256B page boundary */
    probe_addrs[2] = 0x03FF80UL;   /* Mid-array */
    probe_addrs[3] = 0x07FF80UL;   /* Top 128B of 512KB (0x7FFFF max) */

    c_clear(' ');
    c_gotoxy(0, 0);
    c_puts("TIMMY65 4MBIT QPI SRAM TEST (BANK 0)\n\n");

    /* Enter QPI via SPI-over-QPI bootstrap (reset first if chip was already in QPI) */
    qpi_enter_qio(QPI_BANK);

    /* 1. Pattern & boundary checks across the array */
    for (b = 0; b < 4u; ++b) {
        if (poll_quit()) {
            return 0;
        }
        ok &= run_pattern_test(probe_addrs[b], pat_55, "55");
        ok &= run_pattern_test(probe_addrs[b], pat_aa, "AA");
        ok &= run_pattern_test(probe_addrs[b], pat_walk, "WALK");
    }

    /* 2. Address-uniqueness check on first 128B (catches stuck/aliased A[18:0]) */
    {
        uint16_t i;
        for (i = 0; i < TEST_CHUNK_LEN; ++i) {
            tx_buf[i] = (uint8_t)(i ^ 0x3Cu);
        }
        qpi_write_bytes(QPI_BANK, 0x000000UL, tx_buf, TEST_CHUNK_LEN);

        /* Touch a high address to flush any accidental bus/latch hold */
        tx_buf[0] = 0x00u;
        qpi_write_bytes(QPI_BANK, 0x070000UL, tx_buf, 1u);

        for (i = 0; i < TEST_CHUNK_LEN; ++i) {
            tx_buf[i] = (uint8_t)(i ^ 0x3Cu);
        }
        ok &= verify_region(0x000000UL, tx_buf, TEST_CHUNK_LEN, "ALIAS");
    }

    c_puts("\nRESULT: ");
    c_puts(ok ? "ALL PASSED" : "FAILED");
    c_puts(" (q to exit)\n");

    for (;;) {
        if (poll_quit()) {
            break;
        }
    }

    return 0;
}