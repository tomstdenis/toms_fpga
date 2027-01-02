#include "timmy65.h"
#include "shared_mbox.h"

#define SCPU_ENTRY_ADDR 0x0200u

#define DMA_TEST_LEN    256u
#define DMA_INTERVAL    16u   /* Fire a DMA transfer every N main-loop iterations */

/* File-scope BSS buffers live in shared RAM ($0800+), never Core 1 private $0000..$07FF */
static uint8_t          dma_src[DMA_TEST_LEN];
static volatile uint8_t dma_dst[DMA_TEST_LEN];

typedef struct {
    uint8_t  enabled;
    uint8_t  active;
    uint8_t  seed;
    uint8_t  has_err;
    uint16_t tick;
    uint16_t runs;
    uint16_t errors;
    uint16_t last_err_idx;
    uint8_t  last_exp;
    uint8_t  last_got;
} dma_state_t;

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

    /* Keep doorbell & DMA masked for polling and clear any stale pending bits (W1C) */
    INT_ENABLE  &= (uint8_t)~(INT_CORE2_DOORBELL_MASK | INT_DMA_MASK);
    INT_PENDING  = (uint8_t)(INT_CORE2_DOORBELL_MASK | INT_DMA_MASK);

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

static void dma_wait_idle(void)
{
    while (!(DMA_CTRL & DMA_CTRL_RD_IDLE)) {
        /* Wait for any in-flight transfer to finish */
    }
    INT_PENDING = INT_DMA_MASK;
}

static void dma_reset_state(dma_state_t *ds)
{
    dma_wait_idle();
    ds->enabled      = 1;
    ds->active       = 0;
    ds->seed         = 0x11u;
    ds->has_err      = 0;
    ds->tick         = 0;
    ds->runs         = 0;
    ds->errors       = 0;
    ds->last_err_idx = 0;
    ds->last_exp     = 0;
    ds->last_got     = 0;
}

static void dma_kick(dma_state_t *ds)
{
    uint16_t i;
    uint16_t src_addr = (uint16_t)dma_src;
    uint16_t dst_addr = (uint16_t)dma_dst;
    uint8_t  v;

    for (i = 0; i < DMA_TEST_LEN; ++i) {
        v = (uint8_t)(ds->seed + (uint8_t)i);
        dma_src[i] = v;
        dma_dst[i] = (uint8_t)(~v);
    }

    INT_PENDING     = INT_DMA_MASK;
    DMA_SRC_ADDR_HI = (uint8_t)(src_addr >> 8);
    DMA_SRC_ADDR_LO = (uint8_t)(src_addr & 0xFFu);
    DMA_DST_ADDR_HI = (uint8_t)(dst_addr >> 8);
    DMA_DST_ADDR_LO = (uint8_t)(dst_addr & 0xFFu);
    DMA_CMD_LEN_HI  = (uint8_t)(DMA_TEST_LEN >> 8);
    DMA_CMD_LEN_LO  = (uint8_t)(DMA_TEST_LEN & 0xFFu);
    DMA_SRC_STRIDE  = 1u;
    DMA_DST_STRIDE  = 1u;

    /* Writing DMA_CTRL starts the transfer */
    DMA_CTRL = (uint8_t)(DMA_CTRL_WR_SRCINC | DMA_CTRL_WR_DSTINC);
    ds->active = 1;
}

static void dma_verify(dma_state_t *ds)
{
    uint16_t i;
    uint8_t  got;
    uint8_t  exp;

    for (i = 0; i < DMA_TEST_LEN; ++i) {
        got = dma_dst[i];
        exp = dma_src[i];
        if (got != exp) {
            ds->errors++;
            ds->has_err      = 1;
            ds->last_err_idx = i;
            ds->last_exp     = exp;
            ds->last_got     = got;
        }
    }

    ds->runs++;
    ds->seed   = (uint8_t)(ds->seed + 0x1Du);
    ds->active = 0;
}

static void dma_service(dma_state_t *ds)
{
    if (ds->active) {
        if ((INT_PENDING & INT_DMA_MASK) && (DMA_CTRL & DMA_CTRL_RD_IDLE)) {
            INT_PENDING = INT_DMA_MASK;
            dma_verify(ds);
        }
    } else if (ds->enabled) {
        ds->tick++;
        if (ds->tick >= DMA_INTERVAL && (DMA_CTRL & DMA_CTRL_RD_IDLE)) {
            ds->tick = 0;
            dma_kick(ds);
        }
    }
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
    c_puts("Core 2 Entry : $0200 (Host alias $D800/$8200)\n");
    c_puts("Shared Buf   : $"); c_put_hex16(SHARED_BUF_ADDR); c_puts(" (256 bytes)\n");
    c_puts("Mailbox      : $"); c_put_hex16(SHARED_MBOX_ADDR); c_puts("\n");
    c_puts("DMA Src/Dst  : $"); c_put_hex16((uint16_t)dma_src);
    c_puts(" -> $");           c_put_hex16((uint16_t)dma_dst); c_puts(" (256 bytes)\n\n");

    c_puts("Commands (UART):\n");
    c_puts("  [1] CMD_ADD16  (arg0 + arg1)\n");
    c_puts("  [2] CMD_CRC16  (CRC-16/CCITT of $7E00..$7EFF)\n");
    c_puts("  [3] CMD_MEMXOR (XOR $7E00..$7EFF with $A5)\n");
    c_puts("  [d] Toggle auto-DMA\n");
    c_puts("  [r] Restart Core 2 & reset DMA stats\n");
    c_puts("  [q] Stop Core 2 and return to Wozmon\n");
}

static void draw_status(uint8_t online, uint16_t jobs_done, uint16_t doorbells,
                        const dma_state_t *ds)
{
    volatile scpu_mbox_t *mb = SCPU_MBOX;

    c_gotoxy(0, 16);
    c_puts("Core 2 State : ");
    if (!online) {
        c_puts("OFFLINE ");
    } else if (scpu_busy()) {
        c_puts("BUSY    ");
    } else {
        c_puts("IDLE    ");
    }

    c_gotoxy(0, 17);
    c_puts("Heartbeat    : 0x"); c_put_hex8(mb->heartbeat);

    c_gotoxy(0, 18);
    c_puts("Req / Ack    : 0x"); c_put_hex8(mb->req_seq);
    c_puts(" / 0x");              c_put_hex8(mb->ack_seq);

    c_gotoxy(0, 19);
    c_puts("Last Cmd     : 0x"); c_put_hex8(mb->cmd);

    c_gotoxy(0, 20);
    c_puts("Args         : 0x"); c_put_hex16(mb->arg0);
    c_puts(", 0x");              c_put_hex16(mb->arg1);

    c_gotoxy(0, 21);
    c_puts("Result       : 0x"); c_put_hex16(mb->result);

    c_gotoxy(0, 22);
    c_puts("Jobs Done    : 0x"); c_put_hex16(jobs_done);

    c_gotoxy(0, 23);
    c_puts("Doorbells    : 0x"); c_put_hex16(doorbells);

    c_gotoxy(0, 24);
    c_puts("Buf[0..3]    : ");
    c_put_hex8(SHARED_BUF[0]); c_putc(' ');
    c_put_hex8(SHARED_BUF[1]); c_putc(' ');
    c_put_hex8(SHARED_BUF[2]); c_putc(' ');
    c_put_hex8(SHARED_BUF[3]);

    c_gotoxy(0, 26);
    c_puts("DMA State    : ");
    if (ds->active) {
        c_puts("BUSY   ");
    } else if (!ds->enabled) {
        c_puts("PAUSED ");
    } else {
        c_puts("AUTO   ");
    }

    c_gotoxy(0, 27);
    c_puts("DMA Runs/Err : 0x"); c_put_hex16(ds->runs);
    c_puts(" / 0x");             c_put_hex16(ds->errors);

    c_gotoxy(0, 28);
    c_puts("DMA Last Err : ");
    if (!ds->has_err) {
        c_puts("NONE                         ");
    } else {
        c_puts("idx=0x"); c_put_hex16(ds->last_err_idx);
        c_puts(" exp=0x"); c_put_hex8(ds->last_exp);
        c_puts(" got=0x"); c_put_hex8(ds->last_got);
    }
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
    dma_state_t dma;

    if (!detect()) return 0;

    init_shared_buf();
    dma_reset_state(&dma);
    draw_header();

    online = scpu_start();
    draw_status(online, jobs_done, doorbells, &dma);

    for (;;) {
        /* Service periodic DMA test (Core 1 is the only core writing DMA regs) */
        dma_service(&dma);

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
                dma_wait_idle();
                scpu_stop();
                INT_PENDING = (uint8_t)(INT_CORE2_DOORBELL_MASK | INT_DMA_MASK);
                c_gotoxy(0, 30);
                c_puts("Core 2 halted. Returning to monitor...\n");
                return 0;
            } else if (ch == 'r') {
                init_shared_buf();
                dma_reset_state(&dma);
                jobs_done = 0;
                doorbells = 0;
                waiting = 0;
                online = scpu_start();
            } else if (ch == 'd') {
                dma.enabled = !dma.enabled;
                dma.tick = 0;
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

        draw_status(online, jobs_done, doorbells, &dma);
    }
}