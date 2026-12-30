; ============================================================================
; Timmy65 SD "DISK" boot ROM (ca65, $F800-$FFFF)
;
; A disk is 96 sectors (48 KB) on a raw SDHC/SDXC card:
;   sector 0       not loaded (your metadata)
;   sectors 1..95  loaded to $0200..$BFFF, then JMP ENTRY
; Disk N starts at LBA DISK_BASE_LBA + N*96.
;
; Runtime entry:  JMP/JSR $F800 with A = disk number.  It never returns.
;   cc65:  ((void (*)(uint8_t))0xF800)(4);
; On entry to the disk: A = DISK_ID ($FF) = disk number, SP reset, IRQs off,
; core 2 held in reset.  RTS from the disk's entry point reboots to disk 0.
; The ROM clobbers ZP $F0-$F9 and $FF.
; ============================================================================
.setcpu "65C02"

; --- Configuration ----------------------------------------------------------
SD_BANK       = 2               ; GPIO bank of the SD PMOD (0..3)
DISK_BASE_LBA = 0               ; first sector of disk 0 (e.g. a partition start)

; --- MMIO -------------------------------------------------------------------
UART_DATA   = $F000
UART_STATUS = $F001
GPIO_DATA   = $F002
GPIO_DIR    = $F012
INT_ENABLE  = $F022
INT_PENDING = $F023
VIDEO_CTRL  = $F026
SCPU_CTRL   = $F02B

SD_IN   = GPIO_DATA + SD_BANK
SD_CLR  = $F006 + SD_BANK       ; W1C
SD_SET  = $F00A + SD_BANK       ; W1S
SD_DCLR = $F016 + SD_BANK
SD_DSET = $F01A + SD_BANK

SCK  = $01
MISO = $02
MOSI = $04
CS   = $08

; --- RAM --------------------------------------------------------------------
ARG     = $F0                   ; 4 bytes, command argument, MSB first
PTR     = $F4                   ; 2 bytes
SHIFT   = $F6
CNT     = $F7                   ; 2 bytes
TRIES   = $F9
DISK_ID = $FF

NMI_VEC = $BFFC
IRQ_VEC = $BFFE
ENTRY   = $0800
LOAD_ADDR = $0200
SECTORS = 95

; Load-loop state lives on the stack page, which disks never overwrite
LD_PAGE = $0100
LD_SECT = $0101

.segment "CODE"

        jmp load_disk           ; $F800: public entry, keep first

stub_rti:
        rti

reset:
        sei
        cld
        ldx #$FF
        txs
        stz INT_ENABLE
        stz SCPU_CTRL
        stz VIDEO_CTRL          ; text mode, display on
        ldx #3
@gpio:  stz GPIO_DIR,x          ; inputs first so clearing data can't glitch
        stz GPIO_DATA,x
        dex
        bpl @gpio
        jsr set_vectors
        lda #$FF
        sta INT_PENDING
        lda #0                  ; boot disk 0, fall through

; ----------------------------------------------------------------------------
load_disk:
        sei
        cld
        ldx #$FF
        txs
        stz INT_ENABLE
        stz SCPU_CTRL           ; core 2 may be running from RAM we overwrite
        sta DISK_ID

restart:
        ldx #$FF
        txs
        lda #8
        sta TRIES
@init:  jsr sd_init
        php
        jsr release
        plp
        bcc @ready
        dec TRIES
        bne @init
        jmp fail

@ready:
        ; ARG = DISK_ID * 96 + 1 + DISK_BASE_LBA
        stz CNT+1
        lda DISK_ID
        ldx #5                  ; *32
@x32:   asl a
        rol CNT+1
        dex
        bne @x32
        sta CNT                 ; CNT = N*32
        ldy CNT+1
        asl a
        rol CNT+1               ; A:CNT+1 = N*64
        clc
        adc CNT
        sta CNT
        tya
        adc CNT+1
        sta CNT+1               ; CNT = N*96
        sec                     ; carry supplies the +1 (skip metadata sector)
        lda CNT
        adc #<DISK_BASE_LBA
        sta ARG+3
        lda CNT+1
        adc #>DISK_BASE_LBA
        sta ARG+2
        lda #^DISK_BASE_LBA
        adc #0
        sta ARG+1
        lda #(DISK_BASE_LBA >> 24) & $FF
        adc #0
        sta ARG

        lda #>LOAD_ADDR
        sta LD_PAGE
        lda #SECTORS
        sta LD_SECT

@sector:
        lda #8
        sta TRIES
@try:   stz PTR
        lda LD_PAGE
        sta PTR+1
        jsr read_sector
        php
        jsr release
        plp
        bcc @ok
        dec TRIES
        bne @try
        bra fail

@ok:    inc ARG+3               ; next LBA
        bne @next
        inc ARG+2
        bne @next
        inc ARG+1
        bne @next
        inc ARG
@next:  inc LD_PAGE
        inc LD_PAGE
        dec LD_SECT
        bne @sector

        jsr set_vectors         ; the image just overwrote $BFFC-$BFFF
        lda #>(reset - 1)       ; RTS from the disk reboots
        pha
        lda #<(reset - 1)
        pha
        lda DISK_ID
        jmp ENTRY

fail:
        ldx #msg_err - msgs
        jsr puts
        lda DISK_ID
        jsr print_hex
        jsr prompt
        jmp restart

set_vectors:
        lda #<stub_rti
        sta NMI_VEC
        sta IRQ_VEC
        lda #>stub_rti
        sta NMI_VEC+1
        sta IRQ_VEC+1
        rts

; ----------------------------------------------------------------------------
; SPI, mode 0, MSB first
; ----------------------------------------------------------------------------
; Slow full-duplex byte, SCK <= 400 kHz at 10 MHz.  A in/out, keeps Y.
spi_rx:
        lda #$FF
spi_xfer:
        sta SHIFT
        rol SHIFT               ; C = bit 7
        ldx #8
@bit:   lda #MOSI
        bcc @zero
        sta SD_SET
        bra @clk
@zero:  sta SD_CLR
@clk:   lda #SCK
        sta SD_SET
        nop
        nop
        lda SD_IN
        lsr a
        lsr a                   ; C = MISO
        lda #SCK
        sta SD_CLR
        rol SHIFT
        dex                     ; leaves C alone
        bne @bit
        lda SHIFT
        rts

; Fast receive for sector data.  MOSI already high, X = SCK.  Keeps X, Y.
spi_rx_fast:
.repeat 8
        stx SD_SET
        lda SD_IN
        stx SD_CLR
        lsr a
        lsr a
        rol SHIFT
.endrepeat
        lda SHIFT
        rts

; ----------------------------------------------------------------------------
; SD card
; ----------------------------------------------------------------------------
release:
        lda #CS
        sta SD_SET
        jmp spi_rx

clear_arg:
        stz ARG
        stz ARG+1
        stz ARG+2
        stz ARG+3
        rts

; A = $40|cmd, argument in ARG.  Returns R1 in A (Z set if 0; $FF = timeout)
sd_cmd:
        pha
        jsr release
        lda #CS
        sta SD_CLR
        jsr spi_rx
        pla
        pha
        jsr spi_xfer
        ldy #0
@arg:   lda ARG,y
        jsr spi_xfer
        iny
        cpy #4
        bne @arg
        pla
        cmp #$40
        beq @crc0
        lda #$87                ; CMD8's CRC, ignored by the rest
        bra @crc
@crc0:  lda #$95
@crc:   jsr spi_xfer
        ldy #0
@r1:    jsr spi_rx
        bpl @done
        dey
        bne @r1
@done:  cmp #0
        rts

; C clear on success
sd_init:
        lda #CS
        sta SD_SET
        lda #SCK | MOSI
        sta SD_CLR
        lda #SCK | MOSI | CS
        sta SD_DSET
        lda #MISO
        sta SD_DCLR
        ldy #10                 ; 80 clocks with CS high
@warm:  jsr spi_rx
        dey
        bne @warm

        jsr clear_arg
        lda #$40 | 0
        jsr sd_cmd
        cmp #$01
        bne @fail

        lda #$01
        sta ARG+2
        lda #$AA
        sta ARG+3
        lda #$40 | 8
        jsr sd_cmd
        cmp #$01
        bne @fail
        jsr spi_rx
        jsr spi_rx
        jsr spi_rx
        cmp #$01
        bne @fail
        jsr spi_rx
        cmp #$AA
        bne @fail

        stz CNT                 ; up to 4096 ACMD41 polls (about 2 s)
        lda #16
        sta CNT+1
@acmd:  jsr clear_arg
        lda #$40 | 55
        jsr sd_cmd
        cmp #$01
        bne @fail
        lda #$40
        sta ARG
        lda #$40 | 41
        jsr sd_cmd
        beq @hc
        dec CNT
        bne @acmd
        dec CNT+1
        bne @acmd
        bra @fail

@hc:    jsr clear_arg
        lda #$40 | 58
        jsr sd_cmd
        bne @fail
        jsr spi_rx              ; OCR bit 30 = block addressing
        pha
        jsr spi_rx
        jsr spi_rx
        jsr spi_rx
        pla
        and #$40
        beq @fail
        clc
        rts
@fail:  sec
        rts

; Read sector ARG to (PTR), 512 bytes.  C clear on success
read_sector:
        lda #$40 | 17
        jsr sd_cmd
        bne @fail
        stz CNT
        stz CNT+1
@token: jsr spi_rx
        cmp #$FE
        beq @data
        dec CNT
        bne @token
        dec CNT+1
        bne @token
@fail:  sec
        rts
@data:  lda #MOSI
        sta SD_SET
        ldx #SCK
        ldy #0
@lo:    jsr spi_rx_fast
        sta (PTR),y
        iny
        bne @lo
        inc PTR+1
@hi:    jsr spi_rx_fast
        sta (PTR),y
        iny
        bne @hi
        jsr spi_rx              ; CRC
        jsr spi_rx
        clc
        rts

; ----------------------------------------------------------------------------
; UART
; ----------------------------------------------------------------------------
uart_putc:
        bit UART_STATUS
        bvs uart_putc
        sta UART_DATA
        rts

puts:   lda msgs,x              ; X = offset into msgs
        beq @done
        jsr uart_putc
        inx
        bra puts
@done:  rts

; "press a key", then wait for a fresh one
prompt:
        ldx #msg_key - msgs
        jsr puts
        lda UART_DATA           ; discard stale byte
@wait:  lda UART_STATUS
        and #$01
        beq @wait
        lda UART_DATA
        rts

print_hex:
        pha
        lsr a
        lsr a
        lsr a
        lsr a
        jsr @nibble
        pla
        and #$0F
@nibble:
        ora #'0'
        cmp #'9'+1
        bcc uart_putc
        adc #$06
        bra uart_putc

msgs:
msg_err: .byte 13, 10, "SD error, disk $", 0
msg_key: .byte 13, 10, "Press a key to retry", 13, 10, 0
msg_brk: .byte 13, 10, "BRK AXYP PC: ", 0

; ----------------------------------------------------------------------------
; Interrupts
; ----------------------------------------------------------------------------
irq_handler:
        phy
        phx
        pha
        tsx
        lda $0104,x             ; stacked P
        and #$10
        bne @brk
        pla
        plx
        ply
        jmp (IRQ_VEC)

@brk:   phx
        ldx #msg_brk - msgs
        jsr puts
        plx
        ldy #4
@reg:   lda $0101,x             ; A, X, Y, P
        jsr print_hex
        lda #' '
        jsr uart_putc
        inx
        dey
        bne @reg
        lda $0102,x             ; PCH
        jsr print_hex
        lda $0101,x             ; PCL
        jsr print_hex
        jsr prompt              ; any key reloads the current disk
        lda DISK_ID
        jmp load_disk

nmi_handler:
        jmp (NMI_VEC)

.segment "VECTORS"
        .word nmi_handler
        .word reset
        .word irq_handler