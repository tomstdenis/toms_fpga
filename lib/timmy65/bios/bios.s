; bios.s - timmy65 32-bit active-low Cylon scanner + IRQ UART RX echo (+1, W1C)
UART_DATA       = $F000
UART_STATUS     = $F001
GPIO_DATA0      = $F002
GPIO_DATA1      = $F003
GPIO_DATA2      = $F004
GPIO_DATA3      = $F005
GPIO_DIR0       = $F006
GPIO_DIR1       = $F007
GPIO_DIR2       = $F008
GPIO_DIR3       = $F009
INT_ENABLE      = $F00A
INT_PENDING     = $F00B

IRQ_UART_RX     = $01       ; bit 0: INT_UART_RX_READY

; Zero-page state
CYLON_POS       = $10       ; 0..31 active-low LED index
CYLON_DIR       = $11       ; 0 = moving up (0->31), 1 = moving down (31->0)
LED_B0          = $12       ; active-low shadow bytes ($FF = all off)
LED_B1          = $13
LED_B2          = $14
LED_B3          = $15
DLY_LO          = $16
DLY_HI          = $17

.segment "CODE"             ; $F800-$FFF9
reset:
        SEI
        CLD
        LDX     #$FF
        TXS

        ; Enable all 32 GPIO pins as outputs
        LDA     #$FF
        STA     GPIO_DIR0
        STA     GPIO_DIR1
        STA     GPIO_DIR2
        STA     GPIO_DIR3

        ; Initialize Cylon at bit 0 (active-low $FE in bank 0)
        STZ     CYLON_POS
        STZ     CYLON_DIR
        JSR     write_cylon_gpio

        ; Clear stale IRQs (W1C), enable UART RX IRQ, unmask CPU IRQ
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
        JSR     delay_cylon

        ; Advance Cylon position with bounce at 0 and 31
        LDA     CYLON_DIR
        BNE     @move_down

@move_up:
        LDA     CYLON_POS
        CMP     #31
        BCS     @turn_down
        INC     A
        STA     CYLON_POS
        BRA     @update_leds

@turn_down:
        LDA     #$01
        STA     CYLON_DIR
        LDA     #30
        STA     CYLON_POS
        BRA     @update_leds

@move_down:
        LDA     CYLON_POS
        BEQ     @turn_up
        DEC     A
        STA     CYLON_POS
        BRA     @update_leds

@turn_up:
        STZ     CYLON_DIR
        LDA     #$01
        STA     CYLON_POS

@update_leds:
        JSR     write_cylon_gpio
        BRA     @main_loop

; Build active-low 32-bit mask from CYLON_POS (0..31) and push to GPIO_DATA0..3
write_cylon_gpio:
        PHA
        PHX

        LDA     #$FF
        STA     LED_B0
        STA     LED_B1
        STA     LED_B2
        STA     LED_B3

        LDA     CYLON_POS
        AND     #$07            ; bit offset inside bank (0..7)
        TAX
        LDA     bit_clear_lut,X ; active-low mask with single 0

        LDX     CYLON_POS
        CPX     #8
        BCC     @bank0
        CPX     #16
        BCC     @bank1
        CPX     #24
        BCC     @bank2

@bank3:
        STA     LED_B3
        BRA     @flush

@bank2:
        STA     LED_B2
        BRA     @flush

@bank1:
        STA     LED_B1
        BRA     @flush

@bank0:
        STA     LED_B0

@flush:
        LDA     LED_B0
        STA     GPIO_DATA0
        LDA     LED_B1
        STA     GPIO_DATA1
        LDA     LED_B2
        STA     GPIO_DATA2
        LDA     LED_B3
        STA     GPIO_DATA3

        PLX
        PLA
        RTS

; IRQ handler: echo (UART_DATA + 1) and W1C INT_UART_RX_READY
irq_handler:
        PHA
        PHX
        PHY

        LDA     INT_PENDING
        AND     #IRQ_UART_RX
        BEQ     @done_irq

        LDA     UART_DATA
        CLC
        ADC     #$01
        JSR     uart_putc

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

; Shorter per-step delay (~25-35ms nominal at 10MHz; tune DLY_HI to taste)
delay_cylon:
        PHX
        PHY
        LDY     #$02
@outer:
        STZ     DLY_LO
        LDA     #$18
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

bit_clear_lut:
        .byte   $FE, $FD, $FB, $F7, $EF, $DF, $BF, $7F

msg:
        .byte   $0D, $0A, "Hello, world!", $0D, $0A, $00

.segment "VECTORS"          ; $FFFA-$FFFF
        .word   reset           ; NMI
        .word   reset           ; RESET
        .word   irq_handler     ; IRQ/BRK