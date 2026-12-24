#ifndef TIMMY65_REGS_H
#define TIMMY65_REGS_H

#include <stdint.h>

/* ============================================================================
 * Memory Map
 * ============================================================================ */
#define MAIN_MEM_BASE       0x0000u
#define MAIN_MEM_END        0x7FFFu
#define MAIN_MEM_SIZE       0x8000u  /* 32 KB */

#define VGA_MEM_BASE        0xE000u
#define VGA_MEM_END         0xEFFFu
#define VGA_MEM_SIZE        0x1000u  /* 4 KB (80x50 text = 4000 bytes) */
#define VGA_COLS            80
#define VGA_ROWS            50
#define VGA_MEM             ((volatile uint8_t *)VGA_MEM_BASE)

#define MMIO_BASE           0xF000u
#define MMIO_END            0xF7FFu

#define ROM_BASE            0xF800u
#define ROM_END             0xFFFFu

/* User RAM indirect interrupt vectors (installed by BIOS) */
#define NMI_VECTOR          (*(volatile uint16_t *)0x7FFCu)
#define IRQ_VECTOR          (*(volatile uint16_t *)0x7FFEu)

/* ============================================================================
 * Register Helper
 * ============================================================================ */
#define MMIO_REG(offset)    (*(volatile uint8_t *)((offset)))

// Register Address List
#define UART_DATA_ADDR       (MMIO_BASE + 0x000u)     // UART data
#define UART_STATUS_ADDR     (MMIO_BASE + 0x001u)     // UART status

// GPIO Data (Reading the W1x returns the GPIO data)
#define GPIO_DATA0_ADDR      (MMIO_BASE + 0x002u)     // GPIO bank0 data (literal write)
#define GPIO_DATA1_ADDR      (MMIO_BASE + 0x003u)     // GPIO bank1 data (literal write)
#define GPIO_DATA2_ADDR      (MMIO_BASE + 0x004u)     // GPIO bank2 data (literal write)
#define GPIO_DATA3_ADDR      (MMIO_BASE + 0x005u)     // GPIO bank3 data (literal write)
#define GPIO_DATA0_W1C_ADDR  (MMIO_BASE + 0x006u)     // GPIO bank0 data (Write 1 to Clear)
#define GPIO_DATA1_W1C_ADDR  (MMIO_BASE + 0x007u)     // GPIO bank1 data (Write 1 to Clear)
#define GPIO_DATA2_W1C_ADDR  (MMIO_BASE + 0x008u)     // GPIO bank2 data (Write 1 to Clear)
#define GPIO_DATA3_W1C_ADDR  (MMIO_BASE + 0x009u)     // GPIO bank3 data (Write 1 to Clear)
#define GPIO_DATA0_W1S_ADDR  (MMIO_BASE + 0x00Au)     // GPIO bank0 data (Write 1 to Set)
#define GPIO_DATA1_W1S_ADDR  (MMIO_BASE + 0x00Bu)     // GPIO bank1 data (Write 1 to Set)
#define GPIO_DATA2_W1S_ADDR  (MMIO_BASE + 0x00Cu)     // GPIO bank2 data (Write 1 to Set)
#define GPIO_DATA3_W1S_ADDR  (MMIO_BASE + 0x00Du)     // GPIO bank3 data (Write 1 to Set)
#define GPIO_DATA0_W1T_ADDR  (MMIO_BASE + 0x00Eu)     // GPIO bank0 data (Write 1 to Toggle)
#define GPIO_DATA1_W1T_ADDR  (MMIO_BASE + 0x00Fu)     // GPIO bank1 data (Write 1 to Toggle)
#define GPIO_DATA2_W1T_ADDR  (MMIO_BASE + 0x010u)     // GPIO bank2 data (Write 1 to Toggle)
#define GPIO_DATA3_W1T_ADDR  (MMIO_BASE + 0x011u)     // GPIO bank3 data (Write 1 to Toggle)

// GPIO pin directions (1 == output, 0 == input), (Reading W1X returns the GPIO dir)
#define GPIO_DIR0_ADDR       (MMIO_BASE + 0x012u)     // GPIO bank0 direction (Write Literal)
#define GPIO_DIR1_ADDR       (MMIO_BASE + 0x013u)     // GPIO bank1 direction (Write Literal)
#define GPIO_DIR2_ADDR       (MMIO_BASE + 0x014u)     // GPIO bank2 direction (Write Literal)
#define GPIO_DIR3_ADDR       (MMIO_BASE + 0x015u)     // GPIO bank3 direction (Write Literal)
#define GPIO_DIR0_W1C_ADDR   (MMIO_BASE + 0x016u)     // GPIO bank0 direction (Write 1 to Clear)
#define GPIO_DIR1_W1C_ADDR   (MMIO_BASE + 0x017u)     // GPIO bank1 direction (Write 1 to Clear)
#define GPIO_DIR2_W1C_ADDR   (MMIO_BASE + 0x018u)     // GPIO bank2 direction (Write 1 to Clear)
#define GPIO_DIR3_W1C_ADDR   (MMIO_BASE + 0x019u)     // GPIO bank3 direction (Write 1 to Clear)
#define GPIO_DIR0_W1S_ADDR   (MMIO_BASE + 0x01Au)     // GPIO bank0 direction (Write 1 to Set)
#define GPIO_DIR1_W1S_ADDR   (MMIO_BASE + 0x01Bu)     // GPIO bank1 direction (Write 1 to Set)
#define GPIO_DIR2_W1S_ADDR   (MMIO_BASE + 0x01Cu)     // GPIO bank2 direction (Write 1 to Set)
#define GPIO_DIR3_W1S_ADDR   (MMIO_BASE + 0x01Du)     // GPIO bank3 direction (Write 1 to Set)
#define GPIO_DIR0_W1T_ADDR   (MMIO_BASE + 0x01Eu)     // GPIO bank0 direction (Write 1 to Toggle)
#define GPIO_DIR1_W1T_ADDR   (MMIO_BASE + 0x01Fu)     // GPIO bank1 direction (Write 1 to Toggle)
#define GPIO_DIR2_W1T_ADDR   (MMIO_BASE + 0x020u)     // GPIO bank2 direction (Write 1 to Toggle)
#define GPIO_DIR3_W1T_ADDR   (MMIO_BASE + 0x021u)     // GPIO bank3 direction (Write 1 to Toggle)

#define INT_ENABLE_ADDR      (MMIO_BASE + 0x022u)     /* Enable IRQ for a given source */
#define INT_PENDING_ADDR     (MMIO_BASE + 0x023u)     /* Pending interrupts, write 1 to clear */

#define TIMER_LO_ADDR        (MMIO_BASE + 0x024u)     // 16-bit timer LO
#define TIMER_HI_ADDR        (MMIO_BASE + 0x025u)     // 16-bit timer HI (write this last)

/* ============================================================================
 * UART ($F000 - $F001)
 *   UART_DATA   (R/W): Read pops/clears latched RX byte; write pushes TX FIFO
 *   UART_STATUS (R):   [7] TX empty, [6] TX full, [0] RX latched ready
 * ============================================================================ */

#define UART_DATA           MMIO_REG(UART_DATA_ADDR)
#define UART_STATUS         MMIO_REG(UART_STATUS_ADDR)

#define UART_STATUS_RX_READY 0x01u  /* bit 0: Byte available to read from UART_DATA  */
#define UART_STATUS_TX_FULL  0x40u  /* bit 6: uart_tx_fifo_full */
#define UART_STATUS_TX_EMPTY 0x80u  /* bit 7: uart_tx_fifo_empty */

/* ============================================================================
 * GPIO ($F002 - $F009)
 *   GPIO_DATA0..3 (R/W): Reads sample gpio_in[31:0]; writes drive gpio_out[31:0]
 *   GPIO_DIR0..3  (R/W): Reads/writes gpio_oe[31:0] (1 = output, 0 = input)
 * ============================================================================ */
#define GPIO_DATA0          MMIO_REG(GPIO_DATA0_ADDR)
#define GPIO_DATA1          MMIO_REG(GPIO_DATA1_ADDR)
#define GPIO_DATA2          MMIO_REG(GPIO_DATA2_ADDR)
#define GPIO_DATA3          MMIO_REG(GPIO_DATA3_ADDR)
#define GPIO_DATA0_W1C      MMIO_REG(GPIO_DATA0_W1C_ADDR)
#define GPIO_DATA1_W1C      MMIO_REG(GPIO_DATA1_W1C_ADDR)
#define GPIO_DATA2_W1C      MMIO_REG(GPIO_DATA2_W1C_ADDR)
#define GPIO_DATA3_W1C      MMIO_REG(GPIO_DATA3_W1C_ADDR)
#define GPIO_DATA0_W1S      MMIO_REG(GPIO_DATA0_W1S_ADDR)
#define GPIO_DATA1_W1S      MMIO_REG(GPIO_DATA1_W1S_ADDR)
#define GPIO_DATA2_W1S      MMIO_REG(GPIO_DATA2_W1S_ADDR)
#define GPIO_DATA3_W1S      MMIO_REG(GPIO_DATA3_W1S_ADDR)
#define GPIO_DATA0_W1T      MMIO_REG(GPIO_DATA0_W1T_ADDR)
#define GPIO_DATA1_W1T      MMIO_REG(GPIO_DATA1_W1T_ADDR)
#define GPIO_DATA2_W1T      MMIO_REG(GPIO_DATA2_W1T_ADDR)
#define GPIO_DATA3_W1T      MMIO_REG(GPIO_DATA3_W1T_ADDR)

#define GPIO_DIR0           MMIO_REG(GPIO_DIR0_ADDR)
#define GPIO_DIR1           MMIO_REG(GPIO_DIR1_ADDR)
#define GPIO_DIR2           MMIO_REG(GPIO_DIR2_ADDR)
#define GPIO_DIR3           MMIO_REG(GPIO_DIR3_ADDR)
#define GPIO_DIR0_W1C       MMIO_REG(GPIO_DIR0_W1C_ADDR)
#define GPIO_DIR1_W1C       MMIO_REG(GPIO_DIR1_W1C_ADDR)
#define GPIO_DIR2_W1C       MMIO_REG(GPIO_DIR2_W1C_ADDR)
#define GPIO_DIR3_W1C       MMIO_REG(GPIO_DIR3_W1C_ADDR)
#define GPIO_DIR0_W1S       MMIO_REG(GPIO_DIR0_W1S_ADDR)
#define GPIO_DIR1_W1S       MMIO_REG(GPIO_DIR1_W1S_ADDR)
#define GPIO_DIR2_W1S       MMIO_REG(GPIO_DIR2_W1S_ADDR)
#define GPIO_DIR3_W1S       MMIO_REG(GPIO_DIR3_W1S_ADDR)
#define GPIO_DIR0_W1T       MMIO_REG(GPIO_DIR0_W1T_ADDR)
#define GPIO_DIR1_W1T       MMIO_REG(GPIO_DIR1_W1T_ADDR)
#define GPIO_DIR2_W1T       MMIO_REG(GPIO_DIR2_W1T_ADDR)
#define GPIO_DIR3_W1T       MMIO_REG(GPIO_DIR3_W1T_ADDR)

/* ============================================================================
 * Interrupt Controller ($F00A - $F00B)
 *   INT_ENABLE  (R/W): Interrupt enable mask
 *   INT_PENDING (R/W1C): Write 1 to clear pending bit
 * ============================================================================ */
#define INT_ENABLE          MMIO_REG(INT_ENABLE_ADDR)
#define INT_PENDING         MMIO_REG(INT_PENDING_ADDR)

#define INT_UART_RX_BIT     0                        /* Byte available to read */
#define INT_TIMER_BIT       1                        /* Timer has countede down to zero */
#define INT_VGA_VSYNC       2                        /* Vertical blank started */
#define INT_VGA_HSYNC       3                        /* Horizontal blank started */

#define INT_UART_RX_MASK    (1u << INT_UART_RX_BIT)  /* 0x01 */
#define INT_TIMER_MASK      (1u << INT_TIMER_BIT)    /* 0x02 */
#define INT_VGA_VSYNC_MASK  (1u << INT_VGA_VSYNC)    /* 0x04 */
#define INT_VGA_HSYNC_MASK  (1u << INT_VGA_HSYNC)    /* 0x08 */

/* ============================================================================
 * Timer ($F00C - $F00D)
 *   TIMER_LO (R/W): Reload value low byte
 *   TIMER_HI (R/W): Reload value high byte; writing loads counter & clears INT_TIMER
 * INT_TIMER_BIT fires when the timer counts down to zero.  It autoreloads when
 * it hits zero OR when you write to TIMER_HI.
 * ============================================================================ */
#define TIMER_LO            MMIO_REG(TIMER_LO_ADDR)
#define TIMER_HI            MMIO_REG(TIMER_HI_ADDR)
#define CPU_FREQ_KHZ        10000UL
#define CPU_FREQ_HZ         (CPU_FREQ_KHZ * 1000UL)

/* Helper: write LO first, then HI (HI write reloads timer_counter and clears IRQ) */
#define TIMER_SET_RELOAD(val) do {              \
    TIMER_LO = (uint8_t)((val) & 0xFFu);        \
    TIMER_HI = (uint8_t)(((val) >> 8) & 0xFFu); \
} while (0)

#endif /* TIMMY65_REGS_H */