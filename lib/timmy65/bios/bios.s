; bios.s - timmy65 active-low LED walk + IRQ-driven UART RX echo (+1, W1C)
UART_DATA       = $F000
UART_STATUS     = $F001
GPIO_DATA       = $F002
GPIO_DIR        = $F003
INT_ENABLE      = $F004
INT_PENDING     = $F005

IRQ_UART_RX     = $01       ; bit 0: INT_UART_RX_READY

LED_SHADOW      = $10       ; active-low walking-0 shadow ($FE..$7F)
DLY_LO          = $11       ; ~100ms delay counter (16-bit)
DLY_HI          = $12

.segment "CODE"             ; $F800-$FFF9
reset:
        SEI                 ; keep IRQs masked until init finishes
        CLD
        LDX     #$FF
        TXS

        ; Enable all 8 GPIO pins as outputs and seed active-low LED 0
        LDA     #$FF
        STA     GPIO_DIR
        LDA     #$FE
        STA     LED_SHADOW
        STA     GPIO_DATA

        ; Clear any stale pending IRQs (W1C), enable UART RX IRQ, unmask CPU IRQ
        LDA     #$FF
        STA     INT_PENDING
        LDA     #IRQ_UART_RX
        STA     INT_ENABLE
        CLI

        ; Print startup banner
        LDX     #$00
@banner:
        LDA     msg,X
        BEQ     @main_loop
        JSR     uart_putc
        INX
        BNE     @banner

@main_loop:
        ; Rotate active-low walking-0 LEDs ($FE -> $FD -> ... -> $7F -> $FE)
        LDA     LED_SHADOW
        ASL     A
        ORA     #$01
        CMP     #$FF
        BNE     @led_store
        LDA     #$FE
@led_store:
        STA     LED_SHADOW
        STA     GPIO_DATA

        JSR     delay_short
        BRA     @main_loop

; IRQ handler: echo (UART_DATA + 1) and W1C INT_UART_RX_READY
irq_handler:
        PHA
        PHX
        PHY

        LDA     INT_PENDING
        AND     #IRQ_UART_RX
        BEQ     @done_irq

        ; Pop latched RX byte, compute byte + 1, transmit
        LDA     UART_DATA
        CLC
        ADC     #$01
        JSR     uart_putc

        ; W1C clear pending RX interrupt bit
        LDA     #IRQ_UART_RX
        STA     INT_PENDING

@done_irq:
        PLY
        PLX
        PLA
        RTI

; Wait for TX FIFO not full (bit 6 / V flag = uart_tx_fifo_full)
uart_putc:
        PHA
@wait_tx:
        BIT     UART_STATUS
        BVS     @wait_tx
        PLA
        STA     UART_DATA
        RTS

; Shorter LED cadence (~100ms nominal at 10MHz; tune DLY_HI if needed)
delay_short:
        PHX
        PHY
        LDY     #$04            ; ~4 * ~25ms outer ticks
@outer:
        LDA     #$00
        STA     DLY_LO
        LDA     #$28            ; ~10,240 inner ticks * ~12 cycles ~= 120k cycles
        STA     DLY_HI
@loop:
        LDA     DLY_LO
        BNE     @dec_lo
        DEC     DLY_HI
@dec_lo:
        DEC     DLY_LO
        LDX     DLY_HI
        BNE     @loop
        LDA     DLY_LO
        BNE     @loop
        DEY
        BNE     @outer
        PLY
        PLX
        RTS

msg:
        .byte   "Hello, world!", $0D, $0A, $00

.segment "VECTORS"          ; $FFFA-$FFFF
        .word   reset           ; NMI
        .word   reset           ; RESET
        .word   irq_handler     ; IRQ/BRK