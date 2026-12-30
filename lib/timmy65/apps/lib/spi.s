; SPI master for Timmy65: mode 0, MSB first, cc65 fastcall
; SCK = bit 0, MISO = bit 1, MOSI = bit 2, CS = bit 3 of GPIO bank 0..3
; Uses only W1S/W1C, so the other four pins of the bank are untouched.

        .setcpu "65C02"
        .export _spi_init, _spi_cs, _spi_transfer
        .import popa
        .importzp tmp1

GPIO_DATA = $F002               ; + bank
GPIO_W1C  = $F006
GPIO_W1S  = $F00A
DIR_W1C   = $F016
DIR_W1S   = $F01A

SCK  = $01
MISO = $02
MOSI = $04
CS   = $08

        .code

; void spi_init(uint8_t bank)           A = bank
.proc _spi_init
        tax
        lda #CS                 ; set levels before enabling drivers
        sta GPIO_W1S,x
        lda #SCK | MOSI
        sta GPIO_W1C,x
        lda #SCK | MOSI | CS
        sta DIR_W1S,x
        lda #MISO
        sta DIR_W1C,x
        rts
.endproc

; void spi_cs(uint8_t bank, uint8_t level)      A = level, bank on C stack
.proc _spi_cs
        pha
        jsr popa
        tax
        lda #CS
        ply                     ; Z = (level == 0)
        beq low
        sta GPIO_W1S,x
        rts
low:    sta GPIO_W1C,x
        rts
.endproc

; uint8_t spi_transfer(uint8_t bank, uint8_t val)   A = val, bank on C stack
; tmp1 shifts TX bits out of the top while RX bits enter at the bottom.
.proc _spi_transfer
        sta tmp1
        jsr popa
        tax
        rol tmp1                ; C = TX bit 7

.repeat 8
.scope
        lda #MOSI
        bcc zero
        sta GPIO_W1S,x
        bra clock
zero:   sta GPIO_W1C,x
clock:  lda #SCK
        sta GPIO_W1S,x          ; rising edge: slave samples MOSI
        lda GPIO_DATA,x
        lsr a
        lsr a                   ; C = MISO
        lda #SCK
        sta GPIO_W1C,x          ; falling edge (C preserved)
        rol tmp1                ; store RX bit, C = next TX bit
.endscope
.endrepeat

        lda tmp1
        ldx #0
        rts
.endproc