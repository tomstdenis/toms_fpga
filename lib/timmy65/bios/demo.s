; bios.s - timmy65 32-bit Cylon on 16-bit timer IRQ (/20 ticks) + UART RX IRQ echo (+1)
;          + CP437 80x50 VGA text buffer clear, line-0 banner, & line0->line1 read test
; Target: ca65 (65C02), ROM at $F800-$FFFF, MMIO at $F000-$F00D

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
TIMER_LO        = $F00C
TIMER_HI        = $F00D

VGA_BASE        = $E000     ; CP437 80x50 buffer ($E000-$EFFF, 4000 bytes used)
VGA_COLS        = 80
VGA_CLEAR_PAGES = 16        ; 16 * 256 = 4096 bytes ($E000-$EFFF)
CP437_SPACE     = $20

IRQ_UART_RX     = $01       ; bit 0: INT_UART_RX_READY
IRQ_TIMER       = $02       ; bit 1: INT_TIMER

CYLON_TICKS     = 20        ; advance Cylon every 20th timer IRQ (~131ms @ 6.55ms/tick)

; Zero-page state
CYLON_POS       = $10       ; 0..31 active-low LED index
CYLON_DIR       = $11       ; 0 = up (0->31), 1 = down (31->0)
LED_B0          = $12       ; active-low shadow bytes ($FF = all off)
LED_B1          = $13
LED_B2          = $14
LED_B3          = $15
TIMER_DIV_CNT   = $16       ; software prescaler: counts down from CYLON_TICKS
CYLON_STEP_DUE  = $17       ; flag set by ISR, consumed by main loop
PTR_LO          = $18       ; indirect pointer for VGA clear
PTR_HI          = $19
IRQ_SNAP        = $1F       ; scratch snapshot of INT_PENDING inside ISR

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

        ; Seed Cylon at bit 0 (active-low $FE in bank 0)
        STZ     CYLON_POS
        STZ     CYLON_DIR
        STZ     CYLON_STEP_DUE
        LDA     #CYLON_TICKS
        STA     TIMER_DIV_CNT
        JSR     write_cylon_gpio

        ; Clear CP437 80x50 text buffer ($E000-$EFFF) to spaces
        JSR     vga_clear

        ; Write startup string to first line of VGA memory ($E000..$E04F)
        LDX     #$00
@vga_banner:
        LDA     vga_msg,X
        BEQ     @copy_line0
        STA     VGA_BASE,X
        INX
        CPX     #VGA_COLS
        BCC     @vga_banner

        ; Test CPU-side reads from VGA RAM: copy line 0 -> line 1 before UART banner
@copy_line0:
        JSR     vga_copy_line0_to_line1

        ; Program 16-bit timer reload (~6.55ms wrap at 10 MHz)
        LDA     #$FF        ; 65536 ticks per IRQ
        STA     TIMER_LO
        STA     TIMER_HI

        ; Clear stale IRQs (W1C), enable UART RX + Timer IRQs, unmask CPU IRQ
        LDA     #$FF
        STA     INT_PENDING
        LDA     #(IRQ_UART_RX | IRQ_TIMER)
        STA     INT_ENABLE
        CLI

        ; Print startup banner to UART
        LDX     #$00
@banner:
        LDA     msg,X
        BEQ     @main_loop
        JSR     uart_putc
        INX
        BNE     @banner

@main_loop:
        LDA     CYLON_STEP_DUE
        BEQ     @main_loop

        STZ     CYLON_STEP_DUE
        JSR     cylon_step
        JSR     write_cylon_gpio
        BRA     @main_loop

; Fill $E000-$EFFF with CP437 space ($20)
vga_clear:
        PHA
        PHX
        PHY

        STZ     PTR_LO
        LDA     #>VGA_BASE
        STA     PTR_HI
        LDX     #VGA_CLEAR_PAGES
        LDA     #CP437_SPACE
        LDY     #$00

@page_loop:
        STA     (PTR_LO),Y
        INY
        BNE     @page_loop

        INC     PTR_HI
        DEX
        BNE     @page_loop

        PLY
        PLX
        PLA
        RTS

; Copy line 0 ($E000..$E04F) to line 1 ($E050..$E09F) via CPU-side VGA reads
vga_copy_line0_to_line1:
        PHA
        PHX
        LDX     #$00
@loop:
        LDA     VGA_BASE,X
        STA     VGA_BASE + VGA_COLS,X
        INX
        CPX     #VGA_COLS
        BCC     @loop
        PLX
        PLA
        RTS

; Advance Cylon position with bounce at 0 and 31
cylon_step:
        LDA     CYLON_DIR
        BNE     @move_down

@move_up:
        LDA     CYLON_POS
        CMP     #31
        BCS     @turn_down
        INC     A
        STA     CYLON_POS
        RTS

@turn_down:
        LDA     #$01
        STA     CYLON_DIR
        LDA     #30
        STA     CYLON_POS
        RTS

@move_down:
        LDA     CYLON_POS
        BEQ     @turn_up
        DEC     A
        STA     CYLON_POS
        RTS

@turn_up:
        STZ     CYLON_DIR
        LDA     #$01
        STA     CYLON_POS
        RTS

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
        AND     #$07
        TAX
        LDA     bit_clear_lut,X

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

; IRQ handler: service UART RX and/or Timer independently, W1C only handled bits
irq_handler:
        PHA
        PHX
        PHY

        LDA     INT_PENDING
        STA     IRQ_SNAP

        ; 1) UART RX IRQ: pop byte, echo (byte + 1), W1C bit 0
        LDA     IRQ_SNAP
        AND     #IRQ_UART_RX
        BEQ     @check_timer

        LDA     UART_DATA
        CLC
        ADC     #$01
        JSR     uart_putc

        LDA     #IRQ_UART_RX
        STA     INT_PENDING

@check_timer:
        ; 2) Timer IRQ: W1C bit 1, divide by CYLON_TICKS, flag main loop
        LDA     IRQ_SNAP
        AND     #IRQ_TIMER
        BEQ     @done_irq

        LDA     #IRQ_TIMER
        STA     INT_PENDING

        DEC     TIMER_DIV_CNT
        BNE     @done_irq
        LDA     #CYLON_TICKS
        STA     TIMER_DIV_CNT
        LDA     #$01
        STA     CYLON_STEP_DUE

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

bit_clear_lut:
        .byte   $FE, $FD, $FB, $F7, $EF, $DF, $BF, $7F

vga_msg:
        .byte   "Hello, world!", $00

msg:
        .byte   "Hello, world!", $0D, $0A, $00

.segment "VECTORS"          ; $FFFA-$FFFF
        .word   reset           ; NMI
        .word   reset           ; RESET
        .word   irq_handler     ; IRQ/BRK