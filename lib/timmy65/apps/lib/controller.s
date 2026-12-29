; controller_asm.s - 65C02 replacement for controller.c (ca65, cc65 fastcall)
; void controller_init(uint8_t bank);
; void controller_poll_update(uint8_t bank);
;
; LATCH = bit 4, CLK = bit 5, DATA1 = bit 6, DATA2 = bit 7.
; The read loop depends on DATA1/DATA2 being bits 6/7.

        .setcpu "65C02"
        .importzp ptr1, ptr2
        .export _controller_init, _controller_poll_update
        .export _pad1_state, _pad2_state, _pad1_prev, _pad2_prev

GPIO_DATA     = $F002           ; bank 0; banks 1..3 follow (indexed by X)
GPIO_DATA_W1C = $F006
GPIO_DATA_W1S = $F00A
GPIO_DIR_W1C  = $F016
GPIO_DIR_W1S  = $F01A

LATCH   = $10
CLK     = $20
DATAIN  = $C0

        .bss
_pad1_state:  .res 2
_pad2_state:  .res 2
_pad1_prev:   .res 2
_pad2_prev:   .res 2

        .code

; A = bank.  Returns with X = bank & 3.
.proc _controller_init
        and     #$03
        tax
        lda     #LATCH | CLK
        sta     GPIO_DATA_W1C,x ; idle low
        sta     GPIO_DIR_W1S,x  ; outputs
        lda     #DATAIN
        sta     GPIO_DIR_W1C,x  ; inputs
        rts
.endproc

.proc _controller_poll_update
	and     #$03
	tax
        lda     #LATCH
        sta     GPIO_DATA_W1S,x
        nop
        nop
        sta     GPIO_DATA_W1C,x

        ldy     #16
bit_loop:
        lda     GPIO_DATA,x
        eor     #$FF            ; buttons are active low
        asl     a               ; C = DATA2
        ror     ptr2+1          ; bits arrive LSB first
        ror     ptr2
        asl     a               ; C = DATA1
        ror     ptr1+1
        ror     ptr1
        lda     #CLK
        sta     GPIO_DATA_W1S,x
        sta     GPIO_DATA_W1C,x
        dey
        bne     bit_loop

        ldx     #3              ; prev = state (pad1 and pad2 are adjacent)
save:
        lda     _pad1_state,x
        sta     _pad1_prev,x
        dex
        bpl     save

        lda     ptr1
        sta     _pad1_state
        lda     ptr1+1
        sta     _pad1_state+1
        lda     ptr2
        sta     _pad2_state
        lda     ptr2+1
        sta     _pad2_state+1
        rts
.endproc
