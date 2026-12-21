.export _qpi_read_bytes_asm
.export _qpi_write_bytes_asm
.export _qpi_tx_byte
.export _qpi_rx_byte
.import _qpi_shadow_out
.importzp c_sp, ptr1, tmp1, tmp2, tmp3

GPIO_DATA_BASE = $F002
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

.bss
qpi_len:        .res 2

.code
; void qpi_read_bytes_asm(uint8_t bank, uint8_t *dst, uint16_t len);
; cc65 cdecl: len in A/X, (c_sp)+0..1 = dst, (c_sp)+2 = bank
_qpi_read_bytes_asm:
        sta     qpi_len
        stx     qpi_len+1

        ldy     #$00
        lda     (c_sp),y
        sta     ptr1
        iny
        lda     (c_sp),y
        sta     ptr1+1

        iny
        lda     (c_sp),y
        and     #$03
        tax                     ; X = bank (pinned for entire burst)

        lda     _qpi_shadow_out,x
        and     #<(~QPI_SCK_BIT)
        sta     _qpi_shadow_out,x
        sta     tmp2            ; SCK-low shadow

        ldy     #$00
@byte_loop:
        lda     qpi_len
        ora     qpi_len+1
        beq     @done

        ; high nibble -> bits 7..4
        lda     tmp2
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
        sta     (ptr1),y
        lda     tmp2
        sta     GPIO_DATA_BASE,x

        ; ++dst
        inc     ptr1
        bne     @dec_len
        inc     ptr1+1
@dec_len:
        lda     qpi_len
        bne     @dec_lo
        dec     qpi_len+1
@dec_lo:
        dec     qpi_len
        jmp     @byte_loop

@done:
        ; pop 3 bytes of stack arguments (dst[2] + bank[1])
        lda     c_sp
        clc
        adc     #$03
        sta     c_sp
        bcc     @rts
        inc     c_sp+1
@rts:
        rts

; void qpi_write_bytes_asm(uint8_t bank, const uint8_t *src, uint16_t len);
; cc65 cdecl: len in A/X, (c_sp)+0..1 = src, (c_sp)+2 = bank
_qpi_write_bytes_asm:
        sta     qpi_len
        stx     qpi_len+1

        ldy     #$00
        lda     (c_sp),y
        sta     ptr1
        iny
        lda     (c_sp),y
        sta     ptr1+1

        iny
        lda     (c_sp),y
        and     #$03
        tax                     ; X = bank (pinned for entire burst)

        lda     _qpi_shadow_out,x
        and     #<(~(QPI_SIO_MASK | QPI_SCK_BIT))
        sta     tmp2            ; SCK-low, SIO-cleared base

        ldy     #$00
@byte_loop:
        lda     qpi_len
        ora     qpi_len+1
        beq     @done

        lda     (ptr1),y
        sta     tmp1

        ; high nibble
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

        ; ++src
        inc     ptr1
        bne     @dec_len
        inc     ptr1+1
@dec_len:
        lda     qpi_len
        bne     @dec_lo
        dec     qpi_len+1
@dec_lo:
        dec     qpi_len
        jmp     @byte_loop

@done:
        ; pop 3 bytes of stack arguments (src[2] + bank[1])
        lda     c_sp
        clc
        adc     #$03
        sta     c_sp
        bcc     @rts
        inc     c_sp+1
@rts:
        rts