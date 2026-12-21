.setcpu "65C02"

.export _irq_ticks
.export _irq_stub

INT_PENDING = $F00B
INT_TIMER_M = $02

.segment "BSS"
_irq_ticks: .res 2

.segment "CODE"
_irq_stub:
        pha
        txa
        pha
        tya
        pha

        ; Ack timer interrupt (write-1-to-clear)
        lda #INT_TIMER_M
        sta INT_PENDING

        ; Increment 16-bit tick counter
        inc _irq_ticks
        bne @done
        inc _irq_ticks+1

@done:
        pla
        tay
        pla
        tax
        pla
        rti