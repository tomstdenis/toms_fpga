#include "timmy65.h"
#include "shared_mbox.h"

#define SCPU_ENTRY_ADDR 0x0200u

static void scpu_stop(void)
{
    /* Hold RST_N low (0), keep IRQ_N and NMI_N deasserted (1) */
    SCPU_CTRL = SCPU_CTRL_NMI_N | SCPU_CTRL_IRQ_N;
}

static uint8_t scpu_start(void)
{
    volatile scpu_mbox_t *mb = SCPU_MBOX;
    uint16_t timeout = 0xFFFFu;

    scpu_stop();

    /* Keep doorbell masked for polling and clear any stale pending bit (W1C) */
    INT_ENABLE  &= (uint8_t)~INT_CORE2_DOORBELL_MASK;
    INT_PENDING  = INT_CORE2_DOORBELL_MASK;

    mb->ready     = 0;
    mb->heartbeat = 0;
    mb->req_seq   = 0;
    mb->ack_seq   = 0;
    mb->cmd       = CMD_NOP;
    mb->arg0      = 0;
    mb->arg1      = 0;
    mb->arg2      = 0;
    mb->result    = 0;

    SCPU_SET_RESET_VECTOR(SCPU_ENTRY_ADDR);
    SCPU_CTRL = SCPU_CTRL_NMI_N | SCPU_CTRL_IRQ_N | SCPU_CTRL_RST_N;

    while (mb->ready != MBOX_READY_MAGIC) {
        if (--timeout == 0) {
            return 0;
        }
    }
    return 1;
}

static uint8_t scpu_busy(void)
{
    return (SCPU_MBOX->req_seq != SCPU_MBOX->ack_seq);
}

static void scpu_submit(uint8_t cmd, uint16_t arg0, uint16_t arg1, uint8_t arg2)
{
    volatile scpu_mbox_t *mb = SCPU_MBOX;

    mb->cmd  = cmd;
    mb->arg0 = arg0;
    mb->arg1 = arg1;
    mb->arg2 = arg2;
    mb->req_seq++;
}

static void init_shared_buf(void)
{
    uint16_t i;

    for (i = 0; i < SHARED_BUF_SIZE; ++i) {
        SHARED_BUF[i] = (uint8_t)i;
    }
}

static void draw_header(void)
{
    c_clear(' ');
    c_gotoxy(0, 0);
    c_puts("Timmy65 Dual-Core 65C02 Template\n");
    c_puts("================================\n");
    c_puts("Core 2 Entry : $0200 (Host alias $8200)\n");
    c_puts("Shared Buf   : $"); c_put_hex16(SHARED_BUF_ADDR); c_puts(" (256 bytes)\n");
    c_puts("Mailbox      : $"); c_put_hex16(SHARED_MBOX_ADDR); c_puts("\n\n");

    c_puts("Commands (UART):\n");
    c_puts("  [1] CMD_ADD16  (arg0 + arg1)\n");
    c_puts("  [2] CMD_CRC16  (CRC-16/CCITT of $7E00..$7EFF)\n");
    c_puts("  [3] CMD_MEMXOR (XOR $7E00..$7EFF with $A5)\n");
    c_puts("  [r] Restart Core 2\n");
    c_puts("  [q] Stop Core 2 and return to Wozmon\n");
}

static void draw_status(uint8_t online, uint16_t jobs_done, uint16_t doorbells)
{
    volatile scpu_mbox_t *mb = SCPU_MBOX;

    c_gotoxy(0, 14);
    c_puts("Core 2 State : ");
    if (!online) {
        c_puts("OFFLINE ");
    } else if (scpu_busy()) {
        c_puts("BUSY    ");
    } else {
        c_puts("IDLE    ");
    }

    c_gotoxy(0, 15);
    c_puts("Heartbeat    : 0x"); c_put_hex8(mb->heartbeat);

    c_gotoxy(0, 16);
    c_puts("Req / Ack    : 0x"); c_put_hex8(mb->req_seq);
    c_puts(" / 0x");              c_put_hex8(mb->ack_seq);

    c_gotoxy(0, 17);
    c_puts("Last Cmd     : 0x"); c_put_hex8(mb->cmd);

    c_gotoxy(0, 18);
    c_puts("Args         : 0x"); c_put_hex16(mb->arg0);
    c_puts(", 0x");              c_put_hex16(mb->arg1);

    c_gotoxy(0, 19);
    c_puts("Result       : 0x"); c_put_hex16(mb->result);

    c_gotoxy(0, 20);
    c_puts("Jobs Done    : 0x"); c_put_hex16(jobs_done);

    c_gotoxy(0, 21);
    c_puts("Doorbells    : 0x"); c_put_hex16(doorbells);

    c_gotoxy(0, 22);
    c_puts("Buf[0..3]    : ");
    c_put_hex8(SHARED_BUF[0]); c_putc(' ');
    c_put_hex8(SHARED_BUF[1]); c_putc(' ');
    c_put_hex8(SHARED_BUF[2]); c_putc(' ');
    c_put_hex8(SHARED_BUF[3]);
}

static uint8_t detect(void)
{
    uint8_t scpu = SCPU_CTRL;

    c_clear(' ');
    c_puts("SCPU_CTRL: 0x");
    c_put_hex8(scpu);
    c_puts("\r\n");

    if (!(scpu & SCPU_CTRL_DUALCORE_EN)) {
        c_puts("ERROR: Single-core bitstream (Core2 not present)\r\n");
        return 0;
    }

    c_puts("Core2: PRESENT, Dual-MMIO: ");
    c_puts((scpu & SCPU_CTRL_DUALMMIO_EN) ? "ENABLED\r\n" : "DISABLED\r\n");    

    return 1;
}

int main(void)
{
    uint8_t online;
    uint8_t waiting = 0;
    uint8_t ch;
    uint16_t jobs_done = 0;
    uint16_t doorbells = 0;
    uint16_t add_seed = 0x1000u;

    if (!detect()) return 0;

    init_shared_buf();
    draw_header();

    online = scpu_start();
    draw_status(online, jobs_done, doorbells);

    for (;;) {
        /* Poll Core 2 doorbell pending bit and clear it via W1C */
        if (INT_PENDING & INT_CORE2_DOORBELL_MASK) {
            INT_PENDING = INT_CORE2_DOORBELL_MASK;
            doorbells++;

            if (waiting && !scpu_busy()) {
                waiting = 0;
                jobs_done++;
            }
        }

        if (UART_STATUS & UART_STATUS_RX_READY) {
            ch = UART_DATA;

            if (ch == 'q') {
                scpu_stop();
                INT_PENDING = INT_CORE2_DOORBELL_MASK;
                c_gotoxy(0, 24);
                c_puts("Core 2 halted. Returning to monitor...\n");
                return 0;
            } else if (ch == 'r') {
                init_shared_buf();
                jobs_done = 0;
                doorbells = 0;
                waiting = 0;
                online = scpu_start();
            } else if (online && !scpu_busy()) {
                if (ch == '1') {
                    scpu_submit(CMD_ADD16, add_seed, 0x0042u, 0);
                    add_seed += 0x0101u;
                    waiting = 1;
                } else if (ch == '2') {
                    scpu_submit(CMD_CRC16, SHARED_BUF_ADDR, SHARED_BUF_SIZE, 0);
                    waiting = 1;
                } else if (ch == '3') {
                    scpu_submit(CMD_MEMXOR, SHARED_BUF_ADDR, SHARED_BUF_SIZE, 0xA5u);
                    waiting = 1;
                }
            }
        }

        draw_status(online, jobs_done, doorbells);
    }
}