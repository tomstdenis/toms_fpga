; bios.s - minimal timmy65 UART bring-up ROM at $F800-$FFFF
UART_DATA = $F000

.segment "CODE"         ; origin $F800 (2 KB ROM)
reset:
        SEI
        CLD
        LDX     #$FF
        TXS

        LDX     #$00
@loop:
        LDA     msg,X
        BEQ     @done
        STA     UART_DATA
        INX
        BNE     @loop

@done:
        BRA     @done           ; 65C02 branch-always spin

msg:
        .byte   "Hello, world!", $0D, $0A, $00

.segment "VECTORS"      ; $FFFA-$FFFF
        .word   reset           ; NMI
        .word   reset           ; RESET
        .word   reset           ; IRQ/BRK