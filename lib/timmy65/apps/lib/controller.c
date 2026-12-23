#include "timmy65.h"

uint16_t pad1_state = 0u;
uint16_t pad2_state = 0u;
uint16_t pad1_prev  = 0u;
uint16_t pad2_prev  = 0u;

static volatile uint8_t *gpio_data_reg(uint8_t bank) {
    switch (bank & 3u) {
        case 0u: return &GPIO_DATA0;
        case 1u: return &GPIO_DATA1;
        case 2u: return &GPIO_DATA2;
        default: return &GPIO_DATA3;
    }
}

static volatile uint8_t *gpio_dir_reg(uint8_t bank) {
    switch (bank & 3u) {
        case 0u: return &GPIO_DIR0;
        case 1u: return &GPIO_DIR1;
        case 2u: return &GPIO_DIR2;
        default: return &GPIO_DIR3;
    }
}

static void pad_delay_short(void) {
    /* ~few cycles on 65C02; adjust if your clock/bus needs wider pulses */
    __asm__("nop");
    __asm__("nop");
}

void controller_init(uint8_t bank) {
    volatile uint8_t *dir_reg = gpio_dir_reg(bank);
    volatile uint8_t *data_reg = gpio_data_reg(bank);
    uint8_t dir;

    dir = *dir_reg;
    dir |= (uint8_t)(PAD_LATCH_MASK | PAD_CLK_MASK);
    dir &= (uint8_t)~(PAD_DATA1_MASK | PAD_DATA2_MASK);
    *dir_reg = dir;

    /* Idle LATCH and CLK low */
    *data_reg = (uint8_t)(*data_reg & (uint8_t)~(PAD_LATCH_MASK | PAD_CLK_MASK));
}

void controller_poll_update(uint8_t bank) {
    uint8_t i;
    uint8_t out_base;
    uint8_t in_val;
    uint16_t p1 = 0u;
    uint16_t p2 = 0u;
    volatile uint8_t *data_reg = gpio_data_reg(bank);

    /* Ensure directions are set in case another driver touched the bank */
    controller_init(bank);

    out_base = (uint8_t)(*data_reg & (uint8_t)~(PAD_LATCH_MASK | PAD_CLK_MASK));

    /* 1. Pulse LATCH high to capture parallel button states into 4021s */
    *data_reg = (uint8_t)(out_base | PAD_LATCH_MASK);
    pad_delay_short();
    pad_delay_short();
    *data_reg = out_base;
    pad_delay_short();

    /* 2. Read 16 bits (NES uses bits 0..7; SNES fills 0..11) */
    for (i = 0u; i < 16u; ++i) {
        in_val = *data_reg;

        /* Active-low shift register outputs: 0 = pressed */
        if ((in_val & PAD_DATA1_MASK) == 0u) {
            p1 |= (uint16_t)(1u << i);
        }
        if ((in_val & PAD_DATA2_MASK) == 0u) {
            p2 |= (uint16_t)(1u << i);
        }

        /* Shift next bit out */
        *data_reg = (uint8_t)(out_base | PAD_CLK_MASK);
        pad_delay_short();
        *data_reg = out_base;
        pad_delay_short();
    }

    pad1_prev  = pad1_state;
    pad2_prev  = pad2_state;
    pad1_state = p1;
    pad2_state = p2;
}