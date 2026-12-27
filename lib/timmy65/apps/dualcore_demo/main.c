#include "timmy65.h"

int main(void)
{
    volatile uint8_t *msg = ((uint8_t *)0x7F00);

    c_clear(' ');

    // setup reset vector
    SCPU_SET_RESET_VECTOR(0x200); // STARTUP
    SCPU_CTRL = ~(SCPU_CTRL_NMI_N | SCPU_CTRL_IRQ_N); // release reset;

    for (;;) {
        if (UART_STATUS & UART_STATUS_RX_READY) {
            if (UART_DATA == 'q') {
                // put SCPU in reset
                SCPU_CTRL = SCPU_CTRL_NMI_N | SCPU_CTRL_IRQ_N;
                c_puts("Returning to monitor...\n");
                return 0;
            }
        }
        c_puts("msg == 0x"); c_put_hex8(*msg); c_puts("\n");
    }

}