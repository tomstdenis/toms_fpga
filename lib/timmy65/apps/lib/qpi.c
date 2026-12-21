#include "timmy65.h"

/* Adjust MMIO addresses to match your timmy65 register header */
#define GPIO_DATA_BASE  ((volatile uint8_t *)0xF002u)
#define GPIO_DIR_BASE   ((volatile uint8_t *)0xF006u)

/* Shadow of gpio_out per bank so RX/RMW never latches live gpio_in bits */
uint8_t qpi_shadow_out[4] = {
    QPI_CS_BIT, QPI_CS_BIT, QPI_CS_BIT, QPI_CS_BIT
};

static uint8_t qpi_bank_idx(uint8_t bank) {
    return (uint8_t)(bank & 3u);
}

static volatile uint8_t *qpi_data_reg(uint8_t bank) {
    return &GPIO_DATA_BASE[qpi_bank_idx(bank)];
}

static volatile uint8_t *qpi_dir_reg(uint8_t bank) {
    return &GPIO_DIR_BASE[qpi_bank_idx(bank)];
}

static void qpi_write_out(uint8_t bank, uint8_t val) {
    uint8_t b = qpi_bank_idx(bank);
    qpi_shadow_out[b] = val;
    GPIO_DATA_BASE[b] = val;
}

void qpi_set_tx(uint8_t bank) {
    volatile uint8_t *dir = qpi_dir_reg(bank);
    *dir = (uint8_t)((*dir | QPI_SIO_MASK) | QPI_CTRL_MASK);
}

void qpi_set_rx(uint8_t bank) {
    volatile uint8_t *dir = qpi_dir_reg(bank);
    *dir = (uint8_t)((*dir & (uint8_t)~QPI_SIO_MASK) | QPI_CTRL_MASK);
}

void qpi_init(uint8_t bank) {
    uint8_t b = qpi_bank_idx(bank);
    volatile uint8_t *dir = qpi_dir_reg(bank);

    /* Drive SCK, CS_n, and SIO[3:0] as outputs; idle SCK=0, CS_n=1 */
    *dir = (uint8_t)(QPI_CTRL_MASK | QPI_SIO_MASK);
    qpi_write_out(bank, (uint8_t)((qpi_shadow_out[b] & (uint8_t)~QPI_SCK_BIT) | QPI_CS_BIT));
}

void qpi_cs_low(uint8_t bank) {
    uint8_t b = qpi_bank_idx(bank);
    uint8_t next = (uint8_t)(qpi_shadow_out[b] & (uint8_t)~(QPI_CS_BIT | QPI_SCK_BIT));
    qpi_write_out(bank, next);
}

void qpi_cs_high(uint8_t bank) {
    uint8_t b = qpi_bank_idx(bank);
    uint8_t next = (uint8_t)((qpi_shadow_out[b] & (uint8_t)~QPI_SCK_BIT) | QPI_CS_BIT);
    qpi_write_out(bank, next);
}

void qpi_tx_nibble(uint8_t bank, uint8_t nibble) {
    uint8_t b = qpi_bank_idx(bank);
    uint8_t pins = (uint8_t)((nibble << 4) & QPI_SIO_MASK);
    uint8_t base = (uint8_t)((qpi_shadow_out[b] & (uint8_t)~(QPI_SIO_MASK | QPI_SCK_BIT)) | pins);

    /* Mode 0: setup data with SCK low, sample rising edge, return SCK low */
    qpi_write_out(bank, base);
    qpi_write_out(bank, (uint8_t)(base | QPI_SCK_BIT));
    qpi_write_out(bank, base);
}

uint8_t qpi_rx_nibble(uint8_t bank) {
    uint8_t b = qpi_bank_idx(bank);
    volatile uint8_t *data = qpi_data_reg(bank);
    uint8_t base = (uint8_t)(qpi_shadow_out[b] & (uint8_t)~QPI_SCK_BIT);
    uint8_t sample;

    qpi_write_out(bank, base);
    qpi_write_out(bank, (uint8_t)(base | QPI_SCK_BIT));
    sample = *data;
    qpi_write_out(bank, base);

    return (uint8_t)((sample & QPI_SIO_MASK) >> 4);
}

void qpi_tx_byte_c(uint8_t bank, uint8_t val) {
    qpi_tx_nibble(bank, (uint8_t)(val >> 4));
    qpi_tx_nibble(bank, (uint8_t)(val & 0x0Fu));
}

uint8_t qpi_rx_byte_c(uint8_t bank) {
    uint8_t hi = qpi_rx_nibble(bank);
    uint8_t lo = qpi_rx_nibble(bank);
    return (uint8_t)((hi << 4) | lo);
}

void qpi_spi_tx_byte(uint8_t bank, uint8_t val) {
    uint8_t b = qpi_bank_idx(bank);
    uint8_t sio_upper = (uint8_t)(QPI_SIO_MASK & ~0x10u); /* SIO3:SIO1 high */
    uint8_t i;

    qpi_set_tx(bank);
    for (i = 0; i < 8u; ++i) {
        uint8_t sio0 = (val & 0x80u) ? 0x10u : 0x00u;
        uint8_t pins = (uint8_t)(sio_upper | sio0);
        uint8_t base = (uint8_t)((qpi_shadow_out[b] & (uint8_t)~(QPI_SIO_MASK | QPI_SCK_BIT)) | pins);

        qpi_write_out(bank, base);
        qpi_write_out(bank, (uint8_t)(base | QPI_SCK_BIT));
        qpi_write_out(bank, base);

        val <<= 1;
    }
}

static void qpi_send_addr24(uint8_t bank, uint32_t addr) {
    qpi_tx_byte(bank, (uint8_t)(addr >> 16));
    qpi_tx_byte(bank, (uint8_t)(addr >> 8));
    qpi_tx_byte(bank, (uint8_t)(addr & 0xFFu));
}

void qpi_write_bytes(uint8_t bank, uint32_t addr, const uint8_t *src, uint16_t len) {
    uint16_t i;

    qpi_set_tx(bank);
    qpi_cs_low(bank);
    qpi_tx_byte(bank, QPI_CMD_WRITE);
    qpi_send_addr24(bank, addr);

    qpi_write_bytes_asm(bank, src, len);
//    for (i = 0; i < len; ++i) {
//        qpi_tx_byte(bank, src[i]);
//    }

    qpi_cs_high(bank);
}

void qpi_read_bytes(uint8_t bank, uint32_t addr, uint8_t *dst, uint16_t len, uint8_t dummy_nibbles) {
    uint16_t i;
    uint8_t d;

    qpi_set_tx(bank);
    qpi_cs_low(bank);
    qpi_tx_byte(bank, QPI_CMD_READ);
    qpi_send_addr24(bank, addr);

    qpi_set_rx(bank);
    for (d = 0; d < dummy_nibbles; ++d) {
        (void)qpi_rx_nibble(bank);
    }

    qpi_read_bytes_asm(bank, dst, len);
//    for (i = 0; i < len; ++i) {
//        dst[i] = qpi_rx_byte(bank);
//    }

    qpi_cs_high(bank);
    qpi_set_tx(bank);
}

void qpi_enter_qio(uint8_t bank) {
    qpi_init(bank);

    /* Warm-retry guard: if a prior run left 23AA04M in SQI mode, 0xFF resets to SPI */
    qpi_cs_low(bank);
    qpi_tx_byte(bank, 0xFFu);
    qpi_cs_high(bank);

    /* Enter Quad I/O (EQIO) from SPI mode */
    qpi_cs_low(bank);
    qpi_spi_tx_byte(bank, QPI_CMD_EQIO);
    qpi_cs_high(bank);
}