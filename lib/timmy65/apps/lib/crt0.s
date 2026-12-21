.setcpu "65C02"

.export _exit
.export __STARTUP__ : absolute = 1

.import _main, zerobss
.import __MAIN_START__, __MAIN_SIZE__, __STACKSIZE__
.importzp c_sp

.segment "BSS"
saved_sp: .res 1

.segment "STARTUP"
start:
        ; Zero BSS before saving SP so saved_sp isn't overwritten
        jsr zerobss

        ; Save hardware SP so _exit() can RTS cleanly back to Wozmon
        tsx
        stx saved_sp

        ; Point cc65 software stack to $7FFC (grows down from $7FFB)
        lda #<(__MAIN_START__ + __MAIN_SIZE__ + __STACKSIZE__)
        sta c_sp
        lda #>(__MAIN_START__ + __MAIN_SIZE__ + __STACKSIZE__)
        sta c_sp+1

        jsr _main

_exit:
        ldx saved_sp
        txs
        rts
