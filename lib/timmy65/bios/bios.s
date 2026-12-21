; ============================================================================
; Timmy65 Wozmon Clone (65C02 / ca65)
; Commands:
;   F800            Examine single byte at $F800
;   F800.F83F       Hex dump range $F800..$F83F (8 bytes/line)
;   0300: A9 42 60  Deposit bytes starting at $0300
;   0300R           Run (JMP) at $0300 (use RTS to return to monitor)
;   ESC             Cancel current line ('\')
; ============================================================================
.setcpu "65C02"

; --- Hardware MMIO ($F000-$F7FF) ---
UART_DATA   = $F000
UART_STATUS = $F001         ; bit 7: TX empty, bit 6: TX full, bit 0: RX ready

; --- Zero-page workspace ---
XAML        = $24           ; Last opened examine address (lo/hi)
XAMH        = $25
STL         = $26           ; Store address (lo/hi)
STH         = $27
L           = $28           ; Hex parser value (lo/hi)
H           = $29
YSAV        = $2A           ; Saved Y index for hex parser
MODE        = $2B           ; $00 = XAM, $01 = STOR, $80 = BLOCK XAM

; --- Input line buffer ---
IN          = $0200         ; 128-byte line buffer

.segment "CODE"             ; Assemble at $F800

reset:
        SEI
        CLD
        LDX #$FF
        TXS

        ; Print startup banner
        LDX #$00
@banner:
        LDA banner_msg,X
        BEQ escape
        JSR uart_putc
        INX
        BRA @banner

; --- Cancel line & start fresh ---
escape:
        LDA #'\'
        JSR uart_putc

getline:
        JSR print_crlf
        LDY #$00

nextchar:
        JSR uart_getc
        CMP #$0D            ; CR
        BEQ @got_cr
        CMP #$0A            ; LF
        BEQ @got_cr
        CMP #$1B            ; ESC
        BEQ escape
        CMP #$08            ; Backspace
        BEQ @backspace
        CMP #$7F            ; DEL
        BEQ @backspace

        ; Uppercase 'a'..'z'
        CMP #'a'
        BCC @store_ch
        CMP #'z'+1
        BCS @store_ch
        AND #$DF

@store_ch:
        CPY #$7E            ; Buffer full?
        BCS escape
        STA IN,Y
        JSR uart_putc
        INY
        BRA nextchar

@backspace:
        CPY #$00
        BEQ nextchar
        DEY
        LDA #$08
        JSR uart_putc
        LDA #' '
        JSR uart_putc
        LDA #$08
        JSR uart_putc
        BRA nextchar

@got_cr:
        LDA #$0D
        STA IN,Y
        JSR print_crlf

; --- Parse input line ---
parse_line:
        LDY #$FF
        STZ MODE            ; Default to XAM mode

nextitem:
        INY
        LDA IN,Y
        CMP #$0D            ; End of line?
        BEQ getline
        CMP #' '            ; Skip whitespace
        BEQ nextitem
        CMP #'.'            ; Block examine mode
        BEQ @set_block
        CMP #':'            ; Store mode
        BEQ @set_stor
        CMP #'R'            ; Run at XAM
        BEQ @run_cmd
        BRA parse_hex

@set_block:
        LDA #$80
        STA MODE
        BRA nextitem

@set_stor:
        LDA #$01
        STA MODE
        BRA nextitem

@run_cmd:
        ; Push return address (getline - 1) so user code can RTS back
        LDA #>(getline - 1)
        PHA
        LDA #<(getline - 1)
        PHA
        JMP (XAML)

; --- Parse 16-bit hex value into H:L ---
parse_hex:
        STZ L
        STZ H
        STY YSAV

@nexthex:
        LDA IN,Y
        SEC
        SBC #'0'
        BCC @nothex
        CMP #10
        BCC @gotdigit
        SBC #$07            ; 'A'-'0'-10 = 7
        CMP #10
        BCC @nothex
        CMP #16
        BCS @nothex

@gotdigit:
        ASL
        ASL
        ASL
        ASL
        LDX #$04
@hexshift:
        ASL
        ROL L
        ROL H
        DEX
        BNE @hexshift
        INY
        BRA @nexthex

@nothex:
        CPY YSAV            ; No hex digits parsed -> syntax error
        BNE @has_digits
        JMP escape
@has_digits:
        DEY                 ; Re-read delimiter on nextitem

        BIT MODE
        BMI block_xam       ; Bit 7 set: '.' range dump
        LDA MODE
        BNE do_store        ; Bit 0 set: ':' store byte

; --- Single-byte examine (XAM) ---
        LDA L
        STA STL
        STA XAML
        LDA H
        STA STH
        STA XAMH

        JSR print_addr
        LDA #' '
        JSR uart_putc
        LDA (XAML)
        JSR print_hex
        JMP nextitem

; --- Store byte (STOR) ---
do_store:
        LDA L
        STA (STL)
        INC STL
        BNE @no_carry
        INC STH
@no_carry:
        JMP nextitem

; --- Block examine (XAM+1 .. H:L) ---
block_xam:
        ; Stop when XAM >= H:L (unsigned 16-bit)
        LDA XAMH
        CMP H
        BCC @step           ; XAMH < H
        BNE @done           ; XAMH > H
        LDA XAML
        CMP L
        BCS @done           ; XAML >= L

@step:
        INC XAML
        BNE @no_wrap
        INC XAMH
@no_wrap:
        LDA XAML
        AND #$07            ; New line every 8 bytes
        BNE @same_line
        JSR print_crlf
        JSR print_addr
@same_line:
        LDA #' '
        JSR uart_putc
        LDA (XAML)
        JSR print_hex
        BRA block_xam

@done:
        STZ MODE
        JMP nextitem

; ============================================================================
; I/O & Formatting Routines
; ============================================================================
print_addr:
        LDA XAMH
        JSR print_hex
        LDA XAML
        JSR print_hex
        LDA #':'
        JMP uart_putc

print_crlf:
        LDA #$0D
        JSR uart_putc
        LDA #$0A
        JMP uart_putc

print_hex:
        PHA
        LSR
        LSR
        LSR
        LSR
        JSR @nibble
        PLA
        AND #$0F
@nibble:
        CLC
        ADC #'0'
        CMP #'9'+1
        BCC @emit
        ADC #$06
@emit:
        JMP uart_putc

; Blocking UART TX (bit 6 = TX FIFO full)
uart_putc:
        BIT UART_STATUS
        BVS uart_putc
        STA UART_DATA
        RTS

; Blocking UART RX (bit 0 = RX ready)
uart_getc:
        LDA UART_STATUS
        AND #$01
        BEQ uart_getc
        LDA UART_DATA
        RTS

; Minimal IRQ/NMI stub
irq_handler:
nmi_handler:
        RTI

banner_msg:
        .byte $0D, $0A, "TIMMY65 WOZMON", $0D, $0A, $00

; ============================================================================
; 65C02 Hardware Vectors ($FFFA-$FFFF)
; ============================================================================
.segment "VECTORS"
        .word nmi_handler   ; $FFFA NMI
        .word reset         ; $FFFC RESET
        .word irq_handler   ; $FFFE IRQ/BRK