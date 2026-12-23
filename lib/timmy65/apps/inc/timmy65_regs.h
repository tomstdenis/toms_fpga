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
#define MMIO_REG(offset)    (*(volatile uint8_t *)(MMIO_BASE + (offset)))

/* ============================================================================
 * UART ($F000 - $F001)
 *   UART_DATA   (R/W): Read pops/clears latched RX byte; write pushes TX FIFO
 *   UART_STATUS (R):   [7] TX empty, [6] TX full, [0] RX latched ready
 * ============================================================================ */
#define UART_DATA_ADDR      (MMIO_BASE + 0x000u)
#define UART_STATUS_ADDR    (MMIO_BASE + 0x001u)

#define UART_DATA           MMIO_REG(0x000u)
#define UART_STATUS         MMIO_REG(0x001u)

#define UART_STATUS_RX_READY 0x01u  /* bit 0: Byte available to read from UART_DATA  */
#define UART_STATUS_TX_FULL  0x40u  /* bit 6: uart_tx_fifo_full */
#define UART_STATUS_TX_EMPTY 0x80u  /* bit 7: uart_tx_fifo_empty */

/* ============================================================================
 * GPIO ($F002 - $F009)
 *   GPIO_DATA0..3 (R/W): Reads sample gpio_in[31:0]; writes drive gpio_out[31:0]
 *   GPIO_DIR0..3  (R/W): Reads/writes gpio_oe[31:0] (1 = output, 0 = input)
 * ============================================================================ */
#define GPIO_DATA0_ADDR     (MMIO_BASE + 0x002u)
#define GPIO_DATA1_ADDR     (MMIO_BASE + 0x003u)
#define GPIO_DATA2_ADDR     (MMIO_BASE + 0x004u)
#define GPIO_DATA3_ADDR     (MMIO_BASE + 0x005u)

#define GPIO_DIR0_ADDR      (MMIO_BASE + 0x006u)
#define GPIO_DIR1_ADDR      (MMIO_BASE + 0x007u)
#define GPIO_DIR2_ADDR      (MMIO_BASE + 0x008u)
#define GPIO_DIR3_ADDR      (MMIO_BASE + 0x009u)

#define GPIO_DATA0          MMIO_REG(0x002u)
#define GPIO_DATA1          MMIO_REG(0x003u)
#define GPIO_DATA2          MMIO_REG(0x004u)
#define GPIO_DATA3          MMIO_REG(0x005u)

#define GPIO_DIR0           MMIO_REG(0x006u)
#define GPIO_DIR1           MMIO_REG(0x007u)
#define GPIO_DIR2           MMIO_REG(0x008u)
#define GPIO_DIR3           MMIO_REG(0x009u)

/* ============================================================================
 * Interrupt Controller ($F00A - $F00B)
 *   INT_ENABLE  (R/W): Interrupt enable mask
 *   INT_PENDING (R/W1C): Write 1 to clear pending bit
 * ============================================================================ */
#define INT_ENABLE_ADDR     (MMIO_BASE + 0x00Au)     /* Enable IRQ for a given source */
#define INT_PENDING_ADDR    (MMIO_BASE + 0x00Bu)     /* Pending interrupts, write 1 to clear */

#define INT_ENABLE          MMIO_REG(0x00Au)
#define INT_PENDING         MMIO_REG(0x00Bu)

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
#define TIMER_LO_ADDR       (MMIO_BASE + 0x00Cu)
#define TIMER_HI_ADDR       (MMIO_BASE + 0x00Du)

#define TIMER_LO            MMIO_REG(0x00Cu)
#define TIMER_HI            MMIO_REG(0x00Du)

#define CPU_FREQ_KHZ        10000UL
#define CPU_FREQ_HZ         (CPU_FREQ_KHZ * 1000UL)

/* Helper: write LO first, then HI (HI write reloads timer_counter and clears IRQ) */
#define TIMER_SET_RELOAD(val) do {              \
    TIMER_LO = (uint8_t)((val) & 0xFFu);        \
    TIMER_HI = (uint8_t)(((val) >> 8) & 0xFFu); \
} while (0)

#endif /* TIMMY65_REGS_H */