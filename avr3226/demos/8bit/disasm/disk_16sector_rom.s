; da65 V2.19 - Git 77b648461
; Created:    2026-12-11 06:38:27
; Input file: roms/apple_disk_ii_16_sector.bin
; Page:       1

; variables
; ($26...$27) indirect pointer where to store sector data.
; ($2B) = (slot number * 16)
; ($3C) = ?
; ($3D) = ?
; ($41) = ?

        .setcpu "6502"

; ----------------------------------------------------------------------------
L0801           := $0801
LFCA8           := $FCA8
LFF58           := $FF58
; ----------------------------------------------------------------------------
        ldx     #$20                            ; C600 A2 20                    . 
        ldy     #$00                            ; C602 A0 00                    ..
        ldx     #$03                            ; X = #$03
LC606:  stx     $3C                             ; ($3C) = X
        txa                                     ; A = X
        asl     a                               ; A = A << 1
        bit     $3C                             ; Z = A&($3C), {N,V} = ($3C)[7:6] 
        beq     LC61E                           ; Jump to Cx1E if Z
        ora     $3C                             ; A = A | ($3C)
        eor     #$FF                            ; A = ~A
        and     #$7E                            ; A = A & #$7E
LC614:  bcs     LC61E                           ; Jump to Cx1E if C
        lsr     a                               ; A = A >> 1
        bne     LC614                           ; Jump to Cx14 if A > 0
        tya                                     ; A = Y
        sta     $0356,x                         ; ($0356 + X) = A
        iny                                     ; Y = Y + 1
LC61E:  inx                                     ; X = X + 1
        bpl     LC606                           ; Jump to Cx06 if bit 7 is clear
        jsr     LFF58                           ; Call $#FF58 which is a RTS this puts PC on the stack
        tsx                                     ; X = S
        lda     $0100,x                         ; A = ($0100 + X) (Load the high byte of the PC)
        asl     a                               ; A = A << 1
        asl     a                               ; A = A << 1
        asl     a                               ; A = A << 1
        asl     a                               ; A = A << 1 (basically A = slot number * 16)
        sta     $2B                             ; ($2B) = A (Store slot number * 16)
        tax                                     ; X = A (Slot Number * 16)
        lda     $C08E,x                         ; Set READ mode on disk
        lda     $C08C,x                         ; Read the data latch
        lda     $C08A,x                         ; Select Drive 1
        lda     $C089,x                         ; Turn Motor On
        ldy     #$50                            ; Y = #$50       (Move head 80 half track, 40 tracks)
LC63D:  lda     $C080,x                         ; Phase (current) off
        tya                                     ; A = Y          (remaining half tracks)
        and     #$03                            ; A = A & #$03   (mod 4)
        asl     a                               ; A = A << 1     (double to select next phase pair)
        ora     $2B                             ; A = A | ($2B)  (OR in slot number * 16)
        tax                                     ; X = A
        lda     $C081,x                         ; Phase (next) on
        lda     #$56                            ; A = #$56
        jsr     LFCA8                           ; Call #$FCA8 (Delay for (A*A+A)/2 loops waiting for head to move, ~3.7msec)
        dey                                     ; Y = Y - 1
        bpl     LC63D                           ; Jump to $Cx3D if bit 7 is clear (Y = -1)
        sta     $26                             ; ($26) = A (A=0 because FCA8)
        sta     $3D                             ; ($3D) = A
        sta     $41                             ; ($41) = A
        lda     #$08                            ; A = #$08
        sta     $27                             ; ($27) = A (#$08) setting indirect pointer at ($26) to $0800
; Start reading a sector
; ($26..$27) == pointer where to store sector data
; track/sector ? 3C/3D/41?
LC65C:  clc                                     ; clear carry
; READ Sector addressing header 
LC65D:  php                                     ; push SR
LC65E:  lda     $C08C,x                         ; read disk data latch
        bpl     LC65E                           ; loop while bit 7 is zero
LC663:  eor     #$D5                            ; compare to #$D5
        bne     LC65E                           ; jump back to start if not matched
LC667:  lda     $C08C,x                         ; read data latch
        bpl     LC667                           ; loop while bit 7 is zero
        cmp     #$AA                            ; compare with #$AA
        bne     LC663                           ; restart with #$D5 if not matched
        nop                                     ; super advanced opcode... :)
LC671:  lda     $C08C,x                         ; read data latch
        bpl     LC671                           ; loop while bit 7 is clear
        cmp     #$96                            ; compare to #$96
        beq     LC683                           ; if matched jump ahead
        plp                                     ; pull SR off stack
        bcc     LC65C                           ; restart reading 3 byte header if data < #$96
        eor     #$AD                            ; compare with #$AD (last byte of data header)
        beq     LC6A6                           ; jump to CxA6 if data header match
        bne     LC65C                           ; doesn't match valid third byte jump back to start
; READ 8 bytes of 1-and-1 encoded volume/track/sector/checksum
LC683:  ldy     #$03                            ; Y = 3
LC685:  sta     $40                             ; ($40) = A (what is A here?)
LC687:  lda     $C08C,x                         ; read data latch
        bpl     LC687                           ; loop while bit 7 is clear
        rol     a                               ; ROL A
        sta     $3C                             ; ($3C) = A (rotated data latch value)
LC68F:  lda     $C08C,x                         ; read data latch
        bpl     LC68F                           ; loop while bit 7 is clear
        and     $3C                             ; A = A & ($3C) (1-and-1 decoding, A is now decoded value)
        dey                                     ; Y = Y - 1
        bne     LC685                           ; Jump to Cx85 4 times
        plp                                     ; pull SR
        cmp     $3D                             ; A - ($3D)
        bne     LC65C                           ; Jump to Cx5C if A != ($3D)
        lda     $40                             ; A = ($40)
        cmp     $41                             ; A - ($41)
        bne     LC65C                           ; Jump to Cx5C if A != ($41)
        bcs     LC65D                           ; Jump if A >= ($41) to Cx5D
LC6A6:  ldy     #$56                            ; Y = #$56 ( aux array stride is 86 ($56) )
; READ in AUX array (86 nibbles) to ($300.$355)
LC6A8:  sty     $3C                             ; ($3C) = Y [#$56]
LC6AA:  ldy     $C08C,x                         ; read from data latch
        bpl     LC6AA                           ; loop until bit 7 is set
        eor     $02D6,y                         ; A = A ^ ($02D6 + y)
        ldy     $3C                             ; Y = ($3C) (rotated data latch value)
        dey                                     ; Y = Y - 1
; STORE AUX array at $0300..$0355
        sta     $0300,y                         ; ($300 + y) = A ($2D6 + y + 1)
        bne     LC6A8                           ; Jump to CxA8 while Y > 0
LC6BA:  sty     $3C                             ; ($3C) = Y (0)
; READ in DATA array (256 nibbles) through pointer at ($26), then + y
LC6BC:  ldy     $C08C,x                         ; read data latch
        bpl     LC6BC                           ; loop while bit set is clear
        eor     $02D6,y                         ; A = A ^ ($02D6+y)
        ldy     $3C                             ; Y = ($3C)
; STORE nibble through pointer at ($26), then + y
        sta     ($26),y                         ; (ptr($26) + y) = A
        iny                                     ; Y = Y + 1
        bne     LC6BA                           ; Jump to 6xBA while Y > 0 (we started at 0 so this loops 256 times)
; READ the checksum
LC6CB:  ldy     $C08C,x                         ; read data latch
        bpl     LC6CB                           ; loop while bit set is clear
        eor     $02D6,y                         ; A = A ^ ($02D6 + y)
LC6D3:  bne     LC65C                           ; Jump to 6x5C while checksum isn't zero
; PROCESS de-nibble data
        ldy     #$00                            ; Y = #$00
LC6D7:  ldx     #$56                            ; X = #$56 (86 nibbles y0)
LC6D9:  dex                                     ; X = X - 1
        bmi     LC6D7                           ; Jump to CxD7 when bit 7 is set
; load DATA array byte
        lda     ($26),y                         ; A = (ptr($26) + y)
; right shift AUX array byte (to extract LSB to carry flag)
        lsr     $0300,x                         ; ($300 + x) >>= 1;
; this inserts the carry into the bottom bit of the DATA array byte
        rol     a                               ; A = (A << 1) | C      (insert bit 7 of the original)
; right shift AUX array byte (to extract LSB to carry flag)
        lsr     $0300,x                         ; ($300 + x) >>= 1;
; this inserts the carry into the bottom bit of the DATA array byte
        rol     a                               ; A = (A << 1) | C      (insert bit 6 of the original)
; store fully denibblized byte to MAIN array
        sta     ($26),y                         ; (ptr($26) + y) = A
        iny                                     ; Y = Y + 1
        bne     LC6D9                           ; Jump to CxD9 256 times
        inc     $27                             ; ($27) += 1
        inc     $3D                             ; ($3D) += 1
        lda     $3D                             ; A = ($3D)
        cmp     $0800                           ; A - ($0800)
        ldx     $2B                             ; X = ($2B) (card slot * 16)
        bcc     LC6D3                           ; Jump to CxD3 if ($3D) <= ($800) 
        jmp     L0801                           ; Jump to $801 (initial boot loader)

; ----------------------------------------------------------------------------
        brk                                     ; C6FB 00                       .
        brk                                     ; C6FC 00                       .
        brk                                     ; C6FD 00                       .
        brk                                     ; C6FE 00                       .
        brk                                     ; C6FF 00                       .
