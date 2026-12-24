.setcpu "65C02"
.export _qpi_read_bytes_asm
.export _qpi_write_bytes_asm
.export _qpi_tx_byte
.export _qpi_rx_byte
.import _qpi_shadow_out
.importzp c_sp, ptr1, tmp1, tmp2, tmp3

GPIO_DATA_BASE = $F002
GPIO_W1C_BASE  = $F006
GPIO_W1S_BASE  = $F00A
QPI_SCK_BIT    = $01
QPI_SIO_MASK   = $F0

; void qpi_tx_byte(uint8_t bank, uint8_t val);
; cc65 cdecl: bank on stack at (c_sp), val in A
_qpi_tx_byte:
        sta     tmp1            ; val
        ldy     #$00
        lda     (c_sp),y        ; bank
        and     #$03
        tax                     ; X = bank index

        ; high nibble
        lda     _qpi_shadow_out,x
        and     #<(~(QPI_SIO_MASK | QPI_SCK_BIT))
        sta     tmp2
        lda     tmp1
        and     #$F0
        ora     tmp2
        sta     _qpi_shadow_out,x
        sta     GPIO_DATA_BASE,x
        ora     #QPI_SCK_BIT
        sta     GPIO_DATA_BASE,x
        and     #<(~QPI_SCK_BIT)
        sta     GPIO_DATA_BASE,x

        ; low nibble
        lda     tmp1
        asl     a
        asl     a
        asl     a
        asl     a
        ora     tmp2
        sta     _qpi_shadow_out,x
        sta     GPIO_DATA_BASE,x
        ora     #QPI_SCK_BIT
        sta     GPIO_DATA_BASE,x
        and     #<(~QPI_SCK_BIT)
        sta     GPIO_DATA_BASE,x

        ; pop 1-byte bank arg
        inc     c_sp
        bne     @done
        inc     c_sp+1
@done:
        rts

; uint8_t qpi_rx_byte(uint8_t bank);
; cc65 fastcall: bank in A, return byte in A
_qpi_rx_byte:
        and     #$03
        tax                     ; X = bank index

        lda     _qpi_shadow_out,x
        and     #<(~QPI_SCK_BIT)
        sta     _qpi_shadow_out,x
        sta     tmp2            ; SCK-low shadow

        ; high nibble -> bits 7..4
        ora     #QPI_SCK_BIT
        sta     GPIO_DATA_BASE,x
        lda     GPIO_DATA_BASE,x
        and     #$F0
        sta     tmp1
        lda     tmp2
        sta     GPIO_DATA_BASE,x

        ; low nibble -> bits 3..0
        lda     tmp2
        ora     #QPI_SCK_BIT
        sta     GPIO_DATA_BASE,x
        lda     GPIO_DATA_BASE,x
        lsr     a
        lsr     a
        lsr     a
        lsr     a
        ora     tmp1
        pha
        lda     tmp2
        sta     GPIO_DATA_BASE,x
        pla
        rts

; ---------------------------------------------------------------------------
; Burst transfers. Each loop is assembled once per bank (0..3), so the port
; is addressed absolutely (GPIO_DATA_BASE + bank) and X stays free.
; Reads only touch SCK (through W1S/W1C), so other pins in the bank are left
; alone. Writes store the whole port and update the shadow once at the end, so
; nothing (e.g. an IRQ handler) may change that GPIO byte during a write burst.
; ---------------------------------------------------------------------------

.rodata
shl4:                           ; shl4[v] = (v << 4) & $FF
.repeat 256, i
        .byte   (i << 4) & $FF
.endrepeat
shr4:                           ; shr4[v] = v >> 4
.repeat 256, i
        .byte   i >> 4
.endrepeat

.code
; Shared setup. In: A/X = len, stack = ptr(2), bank(1).
; Out: Z set if len = 0; else Y = start index, ptr1 = ptr - Y, tmp3 = pages,
;      X = bank * 2 (jump table offset).
burst_setup:
        stx     tmp3            ; whole pages
        sta     tmp1            ; leftover bytes
        ldy     #$00
        lda     (c_sp),y
        sta     ptr1
        iny
        lda     (c_sp),y
        sta     ptr1+1
        iny
        lda     (c_sp),y        ; bank
        and     #$03
        asl     a
        tax
        ldy     #$00
        lda     tmp1
        beq     @aligned
        ; partial page: start Y at 256-leftover so INY wraps exactly at the end
        eor     #$FF
        inc     a
        tay
        sty     tmp1
        lda     ptr1
        sec
        sbc     tmp1
        sta     ptr1
        bcs     @nb
        dec     ptr1+1
@nb:    inc     tmp3
@aligned:
        lda     tmp3            ; sets Z when there is nothing to do
        rts

; drop the 3 bytes of stack arguments
burst_exit:
        lda     c_sp
        clc
        adc     #$03
        sta     c_sp
        bcc     @rts
        inc     c_sp+1
@rts:   rts

.macro  read_loop bank
.local  loop
        lda     _qpi_shadow_out+bank
        and     #<(~QPI_SCK_BIT)
        sta     _qpi_shadow_out+bank
        ldx     #QPI_SCK_BIT
        stx     GPIO_W1C_BASE+bank      ; start with SCK low
loop:
        ; high nibble
        stx     GPIO_W1S_BASE+bank      ; 4  SCK high
        lda     GPIO_DATA_BASE+bank     ; 4
        stx     GPIO_W1C_BASE+bank      ; 4  SCK low
        and     #$F0                    ; 2
        ; low nibble
        stx     GPIO_W1S_BASE+bank      ; 4  SCK high
        ldx     GPIO_DATA_BASE+bank     ; 4
        ora     shr4,x                  ; 4  (+1 if page crossed)
        sta     (ptr1),y                ; 6
        ldx     #QPI_SCK_BIT            ; 2
        stx     GPIO_W1C_BASE+bank      ; 4  SCK low
        iny                             ; 2
        bne     loop                    ; 3
        inc     ptr1+1
        dec     tmp3
        bne     loop
        jmp     burst_exit
.endmacro

; void qpi_read_bytes_asm(uint8_t bank, uint8_t *dst, uint16_t len);
_qpi_read_bytes_asm:
        jsr     burst_setup
        bne     @go
        jmp     burst_exit      ; len = 0
@go:    jmp     (read_table,x)

read_bank0:
        read_loop 0
read_bank1:
        read_loop 1
read_bank2:
        read_loop 2
read_bank3:
        read_loop 3

read_table:
        .addr   read_bank0, read_bank1, read_bank2, read_bank3

.macro  write_loop bank
.local  loop
        lda     _qpi_shadow_out+bank
        and     #<(~(QPI_SIO_MASK | QPI_SCK_BIT))
        sta     tmp2            ; SCK-low, SIO-cleared base
loop:
        lda     (ptr1),y        ; 5
        tax                     ; 2
        and     #$F0            ; 2
        ora     tmp2            ; 3
        sta     GPIO_DATA_BASE+bank        ; 4  data + SCK low
        ora     #QPI_SCK_BIT    ; 2
        sta     GPIO_DATA_BASE+bank        ; 4  SCK high
        lda     shl4,x          ; 4
        ora     tmp2            ; 3
        sta     GPIO_DATA_BASE+bank        ; 4  data + SCK low
        ora     #QPI_SCK_BIT    ; 2
        sta     GPIO_DATA_BASE+bank        ; 4  SCK high
        iny                     ; 2
        bne     loop           ; 3
        inc     ptr1+1
        dec     tmp3
        bne     loop
        and     #<(~QPI_SCK_BIT)
        sta     GPIO_DATA_BASE+bank        ; leave SCK low
        sta     _qpi_shadow_out+bank
        jmp     burst_exit
.endmacro

; void qpi_write_bytes_asm(uint8_t bank, const uint8_t *src, uint16_t len);
; Each nibble's data write also drops SCK (SPI mode 0: data changes on the
; falling edge), so only two port writes are needed per nibble.
_qpi_write_bytes_asm:
        jsr     burst_setup
        bne     @go
        jmp     burst_exit      ; len = 0
@go:    jmp     (write_table,x)

write_bank0:
        write_loop 0
write_bank1:
        write_loop 1
write_bank2:
        write_loop 2
write_bank3:
        write_loop 3

write_table:
        .addr   write_bank0, write_bank1, write_bank2, write_bank3