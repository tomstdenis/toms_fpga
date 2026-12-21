#include "timmy65.h"

/* Adjust MMIO addresses to match your timmy65 register header */
#define GPIO_DATA_BASE  ((volatile uint8_t *)0xF002u)
#define GPIO_DIR_BASE   ((volatile uint8_t *)0xF006u)

/* Common QPI SRAM commands (verify against your datasheet) */
#define QPI_CMD_WRITE   0x02u
#define QPI_CMD_READ    0x0Bu
#define QPI_CMD_EQIO    0x38u

static volatile uint8_t *qpi_data_reg(uint8_t bank) {
    return &GPIO_DATA_BASE[bank & 3u];
}

static volatile uint8_t *qpi_dir_reg(uint8_t bank) {
    return &GPIO_DIR_BASE[bank & 3u];
}

void qpi_set_tx(uint8_t bank) {
    volatile uint8_t *dir = qpi_dir_reg(bank);
    *dir |= QPI_SIO_MASK;
}

void qpi_set_rx(uint8_t bank) {
    volatile uint8_t *dir = qpi_dir_reg(bank);
    *dir = (uint8_t)((*dir & (uint8_t)~QPI_SIO_MASK) | QPI_CTRL_MASK);
}

void qpi_init(uint8_t bank) {
    volatile uint8_t *dir  = qpi_dir_reg(bank);
    volatile uint8_t *data = qpi_data_reg(bank);

    /* Set SCK, CS_n, and SIO[3:0] as outputs */
    *dir |= (uint8_t)(QPI_CTRL_MASK | QPI_SIO_MASK);

    /* Idle state: SCK low, CS_n high */
    *data = (uint8_t)((*data & (uint8_t)~QPI_SCK_BIT) | QPI_CS_BIT);
}

void qpi_cs_low(uint8_t bank) {
    volatile uint8_t *data = qpi_data_reg(bank);
    *data = (uint8_t)(*data & (uint8_t)~(QPI_CS_BIT | QPI_SCK_BIT));
}

void qpi_cs_high(uint8_t bank) {
    volatile uint8_t *data = qpi_data_reg(bank);
    *data = (uint8_t)((*data & (uint8_t)~QPI_SCK_BIT) | QPI_CS_BIT);
}

void qpi_tx_nibble(uint8_t bank, uint8_t nibble) {
    volatile uint8_t *data = qpi_data_reg(bank);
    uint8_t pins = (uint8_t)((nibble << 4) & QPI_SIO_MASK);
    uint8_t base = (uint8_t)((*data & (uint8_t)~(QPI_SIO_MASK | QPI_SCK_BIT)) | pins);

    /* Mode 0: setup data with SCK low, sample rising edge, return SCK low */
    *data = base;
    *data = (uint8_t)(base | QPI_SCK_BIT);
    *data = base;
}

uint8_t qpi_rx_nibble(uint8_t bank) {
    volatile uint8_t *data = qpi_data_reg(bank);
    uint8_t base = (uint8_t)(*data & (uint8_t)~QPI_SCK_BIT);
    uint8_t sample;

    *data = base;
    *data = (uint8_t)(base | QPI_SCK_BIT);
    sample = *data;
    *data = base;

    return (uint8_t)((sample & QPI_SIO_MASK) >> 4);
}

void qpi_tx_byte(uint8_t bank, uint8_t val) {
    qpi_tx_nibble(bank, (uint8_t)(val >> 4));
    qpi_tx_nibble(bank, (uint8_t)(val & 0x0Fu));
}

uint8_t qpi_rx_byte(uint8_t bank) {
    uint8_t hi = qpi_rx_nibble(bank);
    uint8_t lo = qpi_rx_nibble(bank);
    return (uint8_t)((hi << 4) | lo);
}

void qpi_spi_tx_byte(uint8_t bank, uint8_t val) {
    volatile uint8_t *data = qpi_data_reg(bank);
    uint8_t i;

    qpi_set_tx(bank);
    for (i = 0; i < 8u; ++i) {
        uint8_t sio0 = (val & 0x80u) ? 0x10u : 0x00u;
        uint8_t pins = (uint8_t)(0xE0u | sio0); /* SIO3:SIO1 = 111 */
        uint8_t base = (uint8_t)((*data & (uint8_t)~(QPI_SIO_MASK | QPI_SCK_BIT)) | pins);

        *data = base;
        *data = (uint8_t)(base | QPI_SCK_BIT);
        *data = base;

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

    for (i = 0; i < len; ++i) {
        qpi_tx_byte(bank, src[i]);
    }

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

    for (i = 0; i < len; ++i) {
        dst[i] = qpi_rx_byte(bank);
    }

    qpi_cs_high(bank);
}