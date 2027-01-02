#ifndef TIMMY65_REGS_H
#define TIMMY65_REGS_H

#include <stdint.h>

/* ============================================================================
 * Memory Map
 * ============================================================================ */
#define MAIN_MEM_BASE       0x0000u
#define MAIN_MEM_END        0xBFFFu
#define MAIN_MEM_SIZE       0xC000u  /* 48 KB */

#define VGA_MEM_BASE        0xE000u  // 4KB memory for textmode, in tilemode this is free for use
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
#define NMI_VECTOR          (*(volatile uint16_t *)0xBFFCu)
#define IRQ_VECTOR          (*(volatile uint16_t *)0xBFFEu)

/* ============================================================================
 * Register Helper
 * ============================================================================ */
#define MMIO_REG(offset)    (*(volatile uint8_t *)((offset)))

/* ============================================================================
 * Core1 Register Address List
 * ============================================================================ */
#define UART_DATA_ADDR           (MMIO_BASE + 0x000u)     // UART data
#define UART_STATUS_ADDR         (MMIO_BASE + 0x001u)     // UART status

// GPIO Data (Reading the W1x returns the GPIO data)
#define GPIO_DATA0_ADDR          (MMIO_BASE + 0x002u)     // GPIO bank0 data (literal write)
#define GPIO_DATA1_ADDR          (MMIO_BASE + 0x003u)     // GPIO bank1 data (literal write)
#define GPIO_DATA2_ADDR          (MMIO_BASE + 0x004u)     // GPIO bank2 data (literal write)
#define GPIO_DATA3_ADDR          (MMIO_BASE + 0x005u)     // GPIO bank3 data (literal write)
#define GPIO_DATA0_W1C_ADDR      (MMIO_BASE + 0x006u)     // GPIO bank0 data (Write 1 to Clear)
#define GPIO_DATA1_W1C_ADDR      (MMIO_BASE + 0x007u)     // GPIO bank1 data (Write 1 to Clear)
#define GPIO_DATA2_W1C_ADDR      (MMIO_BASE + 0x008u)     // GPIO bank2 data (Write 1 to Clear)
#define GPIO_DATA3_W1C_ADDR      (MMIO_BASE + 0x009u)     // GPIO bank3 data (Write 1 to Clear)
#define GPIO_DATA0_W1S_ADDR      (MMIO_BASE + 0x00Au)     // GPIO bank0 data (Write 1 to Set)
#define GPIO_DATA1_W1S_ADDR      (MMIO_BASE + 0x00Bu)     // GPIO bank1 data (Write 1 to Set)
#define GPIO_DATA2_W1S_ADDR      (MMIO_BASE + 0x00Cu)     // GPIO bank2 data (Write 1 to Set)
#define GPIO_DATA3_W1S_ADDR      (MMIO_BASE + 0x00Du)     // GPIO bank3 data (Write 1 to Set)
#define GPIO_DATA0_W1T_ADDR      (MMIO_BASE + 0x00Eu)     // GPIO bank0 data (Write 1 to Toggle)
#define GPIO_DATA1_W1T_ADDR      (MMIO_BASE + 0x00Fu)     // GPIO bank1 data (Write 1 to Toggle)
#define GPIO_DATA2_W1T_ADDR      (MMIO_BASE + 0x010u)     // GPIO bank2 data (Write 1 to Toggle)
#define GPIO_DATA3_W1T_ADDR      (MMIO_BASE + 0x011u)     // GPIO bank3 data (Write 1 to Toggle)

// GPIO pin directions (1 == output, 0 == input), (Reading W1X returns the GPIO dir)
#define GPIO_DIR0_ADDR           (MMIO_BASE + 0x012u)     // GPIO bank0 direction (Write Literal)
#define GPIO_DIR1_ADDR           (MMIO_BASE + 0x013u)     // GPIO bank1 direction (Write Literal)
#define GPIO_DIR2_ADDR           (MMIO_BASE + 0x014u)     // GPIO bank2 direction (Write Literal)
#define GPIO_DIR3_ADDR           (MMIO_BASE + 0x015u)     // GPIO bank3 direction (Write Literal)
#define GPIO_DIR0_W1C_ADDR       (MMIO_BASE + 0x016u)     // GPIO bank0 direction (Write 1 to Clear)
#define GPIO_DIR1_W1C_ADDR       (MMIO_BASE + 0x017u)     // GPIO bank1 direction (Write 1 to Clear)
#define GPIO_DIR2_W1C_ADDR       (MMIO_BASE + 0x018u)     // GPIO bank2 direction (Write 1 to Clear)
#define GPIO_DIR3_W1C_ADDR       (MMIO_BASE + 0x019u)     // GPIO bank3 direction (Write 1 to Clear)
#define GPIO_DIR0_W1S_ADDR       (MMIO_BASE + 0x01Au)     // GPIO bank0 direction (Write 1 to Set)
#define GPIO_DIR1_W1S_ADDR       (MMIO_BASE + 0x01Bu)     // GPIO bank1 direction (Write 1 to Set)
#define GPIO_DIR2_W1S_ADDR       (MMIO_BASE + 0x01Cu)     // GPIO bank2 direction (Write 1 to Set)
#define GPIO_DIR3_W1S_ADDR       (MMIO_BASE + 0x01Du)     // GPIO bank3 direction (Write 1 to Set)
#define GPIO_DIR0_W1T_ADDR       (MMIO_BASE + 0x01Eu)     // GPIO bank0 direction (Write 1 to Toggle)
#define GPIO_DIR1_W1T_ADDR       (MMIO_BASE + 0x01Fu)     // GPIO bank1 direction (Write 1 to Toggle)
#define GPIO_DIR2_W1T_ADDR       (MMIO_BASE + 0x020u)     // GPIO bank2 direction (Write 1 to Toggle)
#define GPIO_DIR3_W1T_ADDR       (MMIO_BASE + 0x021u)     // GPIO bank3 direction (Write 1 to Toggle)

// INTERRUPTS
#define INT_ENABLE_ADDR          (MMIO_BASE + 0x022u)     /* Enable IRQ for a given source */
#define INT_PENDING_ADDR         (MMIO_BASE + 0x023u)     /* Pending interrupts, write 1 to clear */

// TIMER
#define TIMER_LO_ADDR            (MMIO_BASE + 0x024u)     // 16-bit timer LO
#define TIMER_HI_ADDR            (MMIO_BASE + 0x025u)     // 16-bit timer HI (write this last)

// VIDEO
#define VIDEO_CTRL_ADDR          (MMIO_BASE + 0x026u)     // [0] == 1 (tilemode) / 0 (textmode)
#define TILE_ADDR_LO_ADDR        (MMIO_BASE + 0x027u)     // tile mode indirect address lo byte
#define TILE_ADDR_HI_ADDR        (MMIO_BASE + 0x028u)     // tile mode indirect address hi byte
#define TILE_ADDR_STRIDE_ADDR    (MMIO_BASE + 0x029u)     // tile mode stride
#define TILE_DATA_ADDR           (MMIO_BASE + 0x02Au)     // tile mode data register

// SMP support
#define SCPU_CTRL_ADDR           (MMIO_BASE + 0x02Bu)

// DMA (note this starts after DOORBELL)
#define DMA_SRC_ADDR_HI_ADDR          (MMIO_BASE + 0x02Du)
#define DMA_SRC_ADDR_LO_ADDR          (MMIO_BASE + 0x02Eu)
#define DMA_DST_ADDR_HI_ADDR          (MMIO_BASE + 0x02Fu)
#define DMA_DST_ADDR_LO_ADDR          (MMIO_BASE + 0x030u)
#define DMA_CMD_LEN_HI_ADDR           (MMIO_BASE + 0x031u)
#define DMA_CMD_LEN_LO_ADDR           (MMIO_BASE + 0x032u)
#define DMA_SRC_STRIDE_ADDR           (MMIO_BASE + 0x033u)
#define DMA_DST_STRIDE_ADDR           (MMIO_BASE + 0x034u)
#define DMA_CTRL_ADDR                 (MMIO_BASE + 0x035u)

/* ============================================================================
 * Core2 Register Address List
 * ============================================================================ */
#define CORE2_DOORBELL_ADDR      (MMIO_BASE + 0x02Cu)     // Write anything to trigger doorbell

/* ============================================================================
 * UART
 *   UART_DATA   (R/W): Read pops/clears latched RX byte; write pushes TX FIFO
 *   UART_STATUS (R):   [7] TX empty, [6] TX full, [0] RX latched ready
 * ============================================================================ */

#define UART_DATA           MMIO_REG(UART_DATA_ADDR)
#define UART_STATUS         MMIO_REG(UART_STATUS_ADDR)

#define UART_STATUS_RX_READY 0x01u  /* bit 0: Byte available to read from UART_DATA  */
#define UART_STATUS_TX_FULL  0x40u  /* bit 6: uart_tx_fifo_full */
#define UART_STATUS_TX_EMPTY 0x80u  /* bit 7: uart_tx_fifo_empty */

/* ============================================================================
 * GPIO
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
 * Interrupt Controller
 *   INT_ENABLE  (R/W): Interrupt enable mask (controls whether a pending interrupt signals an IRQ)
 *   INT_PENDING (R/W1C): Write 1 to clear pending bit
 * 
 * Pending bits are filled in whether or not the corresponding ENABLE is set.  They
 * stay 
 * ============================================================================ */
#define INT_ENABLE          MMIO_REG(INT_ENABLE_ADDR)
#define INT_PENDING         MMIO_REG(INT_PENDING_ADDR)

#define INT_UART_RX_BIT     0                        /* Byte available to read */
#define INT_TIMER_BIT       1                        /* Timer has countede down to zero */
#define INT_VGA_VSYNC       2                        /* Vertical blank started */
#define INT_VGA_HSYNC       3                        /* Horizontal blank started */
#define INT_CORE2_DOORBELL  4                        /* Core2 wrote to the doorbell IRQ */
#define INT_DMA             5                        /* DMA Done signalled */

#define INT_UART_RX_MASK        (1u << INT_UART_RX_BIT)        /* 0x01 */
#define INT_TIMER_MASK          (1u << INT_TIMER_BIT)          /* 0x02 */
#define INT_VGA_VSYNC_MASK      (1u << INT_VGA_VSYNC)          /* 0x04 */
#define INT_VGA_HSYNC_MASK      (1u << INT_VGA_HSYNC)          /* 0x08 */
#define INT_CORE2_DOORBELL_MASK (1u << INT_CORE2_DOORBELL )    /* 0x10 */
#define INT_DMA_MASK            (1u << INT_DMA )               /* 0x20 */

/* ============================================================================
 * Timer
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

/* ============================================================================
 * Video Controller
 * When VIDEO_CTRL[0] is 0 the SoC is in text mode and renders out of the CPU addressable
 * region VGA_MEM_BASE..VGA_MEM_END
 * 
 * When VIDEO_CTRL[0] is 1 the SoC is in tile mode, the VGA_MEM region is free for spare
 * memory and access to the tile mode VRAM is through the TILE_ADDR_LO/HI and TILE_DATA
 * registers.  The TILE_ADDR_STRIDE register allows a post-increment of variable size
 * to TILE_ADDR after each read or write.  
 * 
 * TILE_ADDR_STRIDE can be used to fill VRAM efficiently.  For instance, set to 1
 * and it uses adjacent bytes useful for loading tile/sprite art.  Set to 4 would
 * allow efficient writing of specific OAM bytes across all sprites.  Set to 33 would
 * allow efficient writing of a new column of tilemap data.
 * ============================================================================ */
#define VIDEO_CTRL       MMIO_REG(VIDEO_CTRL_ADDR)
#define VIDEO_CTRL_TILEMODE        0  // 0==text, 1==tilemode
#define VIDEO_CTRL_DISPLAYOFF      1  // set high to turn off display
#define VIDEO_CTRL_TILEMODE_MASK   (1u << VIDEO_CTRL_TILEMODE)
#define VIDEO_CTRL_DISPLAYOFF_MASK (1u << VIDEO_CTRL_DISPLAYOFF)

#define TILE_ADDR_LO     MMIO_REG(TILE_ADDR_LO_ADDR)
#define TILE_ADDR_HI     MMIO_REG(TILE_ADDR_HI_ADDR)
#define TILE_ADDR_STRIDE MMIO_REG(TILE_ADDR_STRIDE_ADDR)
#define TILE_DATA        MMIO_REG(TILE_DATA_ADDR)

/* ============================================================================
 * SMP Controller
 * A 2nd 65C02 that PORs into reset via SCPU_CTRL.  This core has its own
 * private space $0000...$07FF and then $0800..$7FFF is shared between the two
 * processors.  Core1 (the boot CPU) can see the core2 private region at $8000.$87FF.
 * 
 * Both CPUs have their own ZP, 65C02 stack ($100.$1FF), and C calling stack.  So functions
 * you call from the main CPU need to setup a mailbox or something at a known location.
 * Nothing you intend it to work on can be in the either core's $0000.$07FF range because it cannot
 * see it.
 * 
 * The 2nd CPU also does not have access to the BIOS ROM nor VGA memory.  It can access MMIO but only
 * in cycles where core1 isn't.  If core2 tries to use mmio (other than the doorbell) while core1 is
 * the action will be silently dropped.
 *
 * Use timmy65_core1.cfg/timmy65_core2.cfg for the main and 2nd CPU respectively.  These memory
 * maps force the first CPU's task to fit in $0800..$77FF and the 2nd cpu must fit in $200.$7FF.
 * This leaves $7800.7FF5 free for both CPUs to use for message passing/etc.
 * 
 * Note in dual-core builds we map core1 to start at $0800 so any C helpers are accessible to
 * core2.  Which means in theory you should be able to have Core2 run C code compiled for Core1's
 * map.  (Again provided you're not using data from $0000.07FF).
 * 
 * ------------------------------------------------------------------------------------------------------
 * | Memory Region | Core1 (main core) | Core2 (scpu) | Notes                                           |
 * | $0000 - $07FF | Private           | Private      | Each core sees their own version                |
 * | $0800 - $BFFF | Shared            | Shared       | Both cores can read/write this memory           |
 * | $D800 - $DFFF | Private           | N/C          | Core1's map into Core2's private memory         |
 * | $E000 - $EFFF | Private           | N/C          | Only Core1 can see the VGA                      |
 * | $F000 - $F7FF | Primary           | Secondary    | (Optional) Core1 has priority over Core2                   |
 * | $F800 - $FFFF | Private           | N/C          | Only Core1 can see the ROM                      |
 * ------------------------------------------------------------------------------------------------------
 * 
 * Dual Core MMIO is a bit LUT expensive so it's disabled by default meaning only Core1 can access MMIO
 * (except for the doorbell).
 */

#define SCPU_CTRL               MMIO_REG(SCPU_CTRL_ADDR)
#define SCPU_CTRL_RST_N         0x01                       // active low reset
#define SCPU_CTRL_IRQ_N         0x02                       // active low IRQ
#define SCPU_CTRL_NMI_N         0x04                       // active low NMI
#define SCPU_CTRL_DUALCORE_EN   0x08                       // (1) when Core2 is available
#define SCPU_CTRL_DUALMMIO_EN   0x10                       // (1) when Core2 has access to MMIO

#define SCPU_NMI_VECTOR         0xBFF6                    // 2nd core's NMI   vector location
#define SCPU_RESET_VECTOR       0xBFF8                    // 2nd core's RESET vector location
#define SCPU_IRQ_VECTOR         0xBFFA                    // 2nd core's IRQ   vector location

// program the reset vector typically to jump to the start of the STARTUP section
// at $0200
#define SCPU_SET_RESET_VECTOR(val) do { uint16_t tmp = val; ((uint8_t*)SCPU_RESET_VECTOR)[0] = tmp&0xFF; ((uint8_t*)SCPU_RESET_VECTOR)[1] = tmp>>8;} while (0);

/* ===========================================================================
 * DMA
 * Simple DMA, set the source and dest address, then length.  Any write to DMA_CTRL
 * triggers the DMA.
 * 
 * DMA_CTRL reads and writes as different bits.  When you read it:
 *    [0] = IDLE
 *    [1] = DONE (same bit from INT_PENDING)
 * When you write to it (which also starts a DMA job):
 *    [0] = Increment source address on read
 *    [1] = Increment destination address on write
 * 
 * The DMA operates out of the 2nd bus port so it doesn't have access to the primary
 * core's $0000.$07FF, VGA memory, nor BIOS.  It does have access to the MMIO space but only
 * if the first core isn't using it.
 * 
 * If the 2nd CPU is out of reset the DMA waits for the CPU to be in phase==1 and then it 
 * sets it's RDY to 0 and moves the bus over to the DMA.
 */

#define DMA_SRC_ADDR_HI   MMIO_REG(DMA_SRC_ADDR_HI_ADDR)
#define DMA_SRC_ADDR_LO   MMIO_REG(DMA_SRC_ADDR_LO_ADDR)
#define DMA_DST_ADDR_HI   MMIO_REG(DMA_DST_ADDR_HI_ADDR)
#define DMA_DST_ADDR_LO   MMIO_REG(DMA_DST_ADDR_LO_ADDR)
#define DMA_CMD_LEN_HI    MMIO_REG(DMA_CMD_LEN_HI_ADDR)
#define DMA_CMD_LEN_LO    MMIO_REG(DMA_CMD_LEN_LO_ADDR)
#define DMA_SRC_STRIDE    MMIO_REG(DMA_SRC_STRIDE_ADDR)
#define DMA_DST_STRIDE    MMIO_REG(DMA_DST_STRIDE_ADDR)
#define DMA_CTRL          MMIO_REG(DMA_CTRL_ADDR)

// reg reads these bits
#define DMA_CTRL_RD_IDLE  0x01
#define DMA_CTRL_RD_DONE  0x02

// when you write these are the bits
#define DMA_CTRL_WR_SRCINC 0x01         // increment src addr on read
#define DMA_CTRL_WR_DSTINC 0x02         // increment dst addr on write

/* ============================================================================
 * Core2 Doorbell
 *
 * Write anything to this to trigger the INT_CORE2_DOORBELL IRQ
 */
#define CORE2_DOORBELL   MMIO_REG(CORE2_DOORBELL_ADDR)

#endif /* TIMMY65_REGS_H */
