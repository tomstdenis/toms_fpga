; (_md * _mf) >> 8 using MUL zp ($03) and MAC zp ($13):
;   $03 zp  ->  {X,A}  = A * [zp]
;   $13 zp  ->  {X,Y} += A * [zp]   (5 cycles, sets C, N, Z)
; C side: set mf and md, then call mul_scale().  Result returns in A/X.
        .setcpu "65C02"
        .export   _mul_scale
        .exportzp _mf, _md

        .segment "ZEROPAGE" : zeropage
_mf:    .res 1
_md:    .res 2

        .segment "CODE"

.macro  mulz addr
.if .defined(SIM_EMULATE)
        jsr mulemu              ; software stand-in, for testing
.elseif .defined(SIM_TIMING)
        nop                     ; 4-cycle stand-in, for timing
        nop
.else
        .byte $03, addr
.endif
.endmacro

.macro  macz addr
.if .defined(SIM_EMULATE)
        jsr macemu              ; software stand-in, for testing
.elseif .defined(SIM_TIMING)
        nop                     ; 5-cycle stand-in (2 + 3), for timing
        bit addr
.else
        .byte $13, addr
.endif
.endmacro

_mul_scale:
        lda _md                 ; low byte of d
        mulz _mf                ; {X,A} = md_lo * mf
        txa                     ; move high byte (md_lo * mf) >> 8 into Y
        tay
        ldx #0                  ; {X,Y} = 0x00 : ((md_lo * mf) >> 8)
        lda _md+1               ; high byte of d
        macz _mf                ; {X,Y} += md_hi * mf
        tya                     ; return low byte in A, high byte already in X
        rts

.ifdef SIM_EMULATE
        .segment "ZEROPAGE" : zeropage
ea:     .res 1
eb:     .res 1
ml:     .res 1
mh:     .res 1
        .segment "CODE"
mulemu: sta ea                  ; {X,A} = A * _mf
        lda _mf
        sta eb
        lda #0
        ldx #8
        lsr eb
@l:     bcc @s
        clc
        adc ea
@s:     ror a
        ror eb
        dex
        bne @l
        tax
        lda eb
        rts

macemu: stx mh                  ; {X,Y} += A * _mf
        sty ml
        jsr mulemu              ; {X,A} = A * _mf
        clc
        adc ml
        tay
        txa
        adc mh
        tax
        rts
.endif
