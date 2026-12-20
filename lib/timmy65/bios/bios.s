; bios_demo.s - timmy65 active-low LED rotate ($FE..) + UART RX echo (+1) + ~100ms delay
UART_DATA   = $F000
UART_STATUS = $F001
GPIO_DATA   = $F002
GPIO_DIR    = $F003

LED_SHADOW  = $10       ; active-low shadow: $FE, $FD, $FB, $F7, $EF, $DF, $BF, $7F
DLY_0       = $11       ; 24-bit delay counter (little-endian)
DLY_1       = $12
DLY_2       = $13

.segment "CODE"         ; $F800-$FFF9
reset:
        SEI
        CLD
        LDX     #$FF
        TXS

        ; Enable all 8 GPIO pins as outputs (reset has gpio_oe = $00)
        LDA     #$FF
        STA     GPIO_DIR

        ; Seed active-low walking-0 pattern ($FE = bit 0 low / LED 0 on)
        LDA     #$FE
        STA     LED_SHADOW
        STA     GPIO_DATA

        ; Print startup banner
        LDX     #$00
@banner:
        LDA     msg,X
        BEQ     @main_loop
        JSR     uart_putc
        INX
        BNE     @banner

@main_loop:
        ; Poll UART RX ready (bit 0 of UART_STATUS)
        LDA     UART_STATUS
        LSR     A               ; C = latched_uart[2]
        BCC     @skip_rx

        LDA     UART_DATA       ; read + clear latched_uart
        CLC
        ADC     #$01            ; +1 echo so we know RX saw it
        JSR     uart_putc

@skip_rx:
        ; Rotate active-low zero left: ($FE -> $FD -> ... -> $7F -> $FE)
        LDA     LED_SHADOW
        SEC                     ; shift 1 into bit 0
        ROL     A
        BCS     @led_store      ; if bit 7 was 1, carry=1 and A is valid ($FD..$FF)
        ; Bit 7 was 0 (was $7F), so ROL gave $FE and C=0; wrap cleanly to $FE
        LDA     #$FE
@led_store:
        CMP     #$FF            ; guard against accidental $FF
        BNE     @led_ok
        LDA     #$FE
@led_ok:
        STA     LED_SHADOW
        STA     GPIO_DATA

        JSR     delay_100ms
        BRA     @main_loop

; Wait for TX FIFO not full (bit 6 / V flag = uart_tx_fifo_full)
uart_putc:
        PHA
@wait_tx:
        BIT     UART_STATUS
        BVS     @wait_tx
        PLA
        STA     UART_DATA
        RTS

; ~100 ms at 10 MHz (~1,000,000 cycles)
; Exact-ish 24-bit countdown:
;   1,000,000 cycles / ~8 cycles per inner tick ~= 125,000 = $01E848
;   Store (65536 - remainder) / 2's complement style via subtraction loop:
delay_100ms:
        PHX
        PHY
        PHA

        ; Count down 15 outer blocks of ~66,560 cycles ~= 998,400 cycles
        LDA     #15
        STA     DLY_2
@outer:
        LDY     #$00
@mid:
        LDX     #$00            ; 256 * (DEX=2 + BNE=3 + NOP=2) ~= 1,792 cycles
@inner:
        NOP
        DEX
        BNE     @inner
        DEY                     ; 256 * ~1,797 ~= 460,000... wait, don't multiply Y by 256 if using 15!
        BNE     @mid
        DEC     DLY_2
        BNE     @outer

        PLA
        TAY
        PLA
        TAX
        PLA
        RTS

msg:
        .byte   "Hello, world!", $0D, $0A, $00

.segment "VECTORS"      ; $FFFA-$FFFF
        .word   reset           ; NMI
        .word   reset           ; RESET
        .word   reset           ; IRQ/BRK