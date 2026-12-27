#ifndef SHARED_MBOX_H
#define SHARED_MBOX_H

#include <stdint.h>

/* Fixed shared RAM layout (must stay >= $0800 and below $7FF6) */
#define SHARED_BUF_ADDR   0x7E00u   /* 256-byte shared scratch buffer */
#define SHARED_BUF_SIZE   256u
#define SHARED_MBOX_ADDR  0x7F00u   /* Mailbox struct */

#define MBOX_READY_MAGIC  0x5Au

/* Commands dispatched to Core 2 */
#define CMD_NOP           0x00u
#define CMD_ADD16         0x01u     /* result = arg0 + arg1 */
#define CMD_CRC16         0x02u     /* result = CRC-16/CCITT of (uint8_t*)arg0, len=arg1 */
#define CMD_MEMXOR        0x03u     /* XOR (uint8_t*)arg0[0..arg1-1] with arg2, result = arg1 */

typedef struct {
    uint8_t  ready;       /* Core 2 writes MBOX_READY_MAGIC after boot */
    uint8_t  heartbeat;   /* Free-running idle counter from Core 2 */
    uint8_t  req_seq;     /* Incremented by Core 1 to submit a job */
    uint8_t  ack_seq;     /* Set to req_seq by Core 2 when job completes */
    uint8_t  cmd;         /* Command ID */
    uint8_t  arg2;        /* Optional 8-bit argument */
    uint16_t arg0;        /* Primary 16-bit arg / shared pointer */
    uint16_t arg1;        /* Secondary 16-bit arg / length */
    uint16_t result;      /* 16-bit return value */
} scpu_mbox_t;

#define SCPU_MBOX ((volatile scpu_mbox_t *)SHARED_MBOX_ADDR)
#define SHARED_BUF ((volatile uint8_t *)SHARED_BUF_ADDR)

#endif /* SHARED_MBOX_H */