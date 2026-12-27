#include <stdint.h>
#include "timmy65_regs.h"
#include "shared_mbox.h"

static uint16_t calc_crc16(const volatile uint8_t *buf, uint16_t len)
{
    uint16_t crc = 0xFFFFu;
    uint16_t i;
    uint8_t bit;

    for (i = 0; i < len; ++i) {
        crc ^= ((uint16_t)buf[i]) << 8;
        for (bit = 0; bit < 8; ++bit) {
            if (crc & 0x8000u) {
                crc = (crc << 1) ^ 0x1021u;
            } else {
                crc <<= 1;
            }
        }
    }
    return crc;
}

static uint16_t do_memxor(volatile uint8_t *buf, uint16_t len, uint8_t mask)
{
    uint16_t i;

    for (i = 0; i < len; ++i) {
        buf[i] ^= mask;
    }
    return len;
}

int main(void)
{
    volatile scpu_mbox_t *mb = SCPU_MBOX;
    uint8_t seq;
    uint16_t res;

    mb->ack_seq = mb->req_seq;
    mb->heartbeat = 0;
    mb->ready = MBOX_READY_MAGIC;

    for (;;) {
        mb->heartbeat++;

        seq = mb->req_seq;
        if (seq != mb->ack_seq) {
            switch (mb->cmd) {
                case CMD_ADD16:
                    res = mb->arg0 + mb->arg1;
                    break;

                case CMD_CRC16:
                    res = calc_crc16((const volatile uint8_t *)mb->arg0, mb->arg1);
                    break;

                case CMD_MEMXOR:
                    res = do_memxor((volatile uint8_t *)mb->arg0, mb->arg1, mb->arg2);
                    break;

                default:
                    res = 0xFFFFu;
                    break;
            }

            mb->result = res;
            mb->ack_seq = seq;

            /* Ring Core 1's doorbell after result & ack_seq are committed */
            CORE2_DOORBELL = 1u;
        }
    }
}