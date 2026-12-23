#ifndef TIMMY65_CONTROLLER_H
#define TIMMY65_CONTROLLER_H

#include <stdint.h>
#include "timmy65_regs.h"

/* Default bit positions inside a GPIO bank (upper nibble / SIO[3:0]) */
#define PAD_LATCH_BIT   4u  /* SIO[0] - black */
#define PAD_CLK_BIT     5u  /* SIO[1] - blue  */
#define PAD_DATA1_BIT   6u  /* SIO[2] - green */
#define PAD_DATA2_BIT   7u  /* SIO[3] - 2nd pad */

#define PAD_LATCH_MASK  (1u << PAD_LATCH_BIT)
#define PAD_CLK_MASK    (1u << PAD_CLK_BIT)
#define PAD_DATA1_MASK  (1u << PAD_DATA1_BIT)
#define PAD_DATA2_MASK  (1u << PAD_DATA2_BIT)

/* Standard NES/SNES 16-bit shift order (1 = pressed after active-low invert) */
#define PAD_B           (1u << 0)
#define PAD_Y           (1u << 1)
#define PAD_SELECT      (1u << 2)
#define PAD_START       (1u << 3)
#define PAD_UP          (1u << 4)
#define PAD_DOWN        (1u << 5)
#define PAD_LEFT        (1u << 6)
#define PAD_RIGHT       (1u << 7)
#define PAD_A           (1u << 8)
#define PAD_X           (1u << 9)
#define PAD_L           (1u << 10)
#define PAD_R           (1u << 11)

/* Latest polled state (bits 0..7 for NES, bits 0..11 for SNES) */
extern uint16_t pad1_state;
extern uint16_t pad2_state;

/* Edge-detection helpers (optional, updated by controller_poll_update) */
extern uint16_t pad1_prev;
extern uint16_t pad2_prev;

/* Configure LATCH/CLK as outputs and DATA1/DATA2 as inputs on bank 0..3 */
void controller_init(uint8_t bank);

/* Latch and clock 16 bits for both controllers on bank 0..3 */
void controller_poll_update(uint8_t bank);

#endif