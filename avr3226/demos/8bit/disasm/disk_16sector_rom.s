; da65 V2.19 - Git 77b648461
; Created:    2026-12-11 06:38:27
; Input file: roms/apple_disk_ii_16_sector.bin
; Page:       1

; variables
; ($26...$27) indirect pointer where to store sector data.
; ($2B) = (slot number * 16)
; ($3C),($40) = (I think these are temps)
; ($3D) = target checksum
; ($41) = target sector
; ($356..$3D5) = lookup table used to decode (offset by $2D6 + data where data is guaranteed to be >= $80)
; ($800) = sector to read upto
        .setcpu "6502"

; ----------------------------------------------------------------------------
L0801           := $0801
LFCA8           := $FCA8
LFF58           := $FF58
; ----------------------------------------------------------------------------

; COMPUTE lookup table for denibblebibbleling
; essentially ($2D6 + 8-bit data) == 6-bit decoded nibble
        ldx     #$20                            ; header?  Otherwise why load X just to overwrite it)
        ldy     #$00                            ; Y = 0 decoded 8-to-6 nibble
        ldx     #$03                            ; X = #$03, start at $83 in the table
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
; store next decoded nibble (Y) to ($356 + X)
        tya                                     ; A = Y
        sta     $0356,x                         ; ($0356 + X) = A (($300) is the start of the AUX array, it's $56 bytes long)
        iny                                     ; Y = Y + 1 (move to next decoded nibble value)
LC61E:  inx                                     ; X = X + 1 (move to next spot in lookup table)
        bpl     LC606                           ; Jump to Cx06, loop 128-3 times

; COMPUTE Determine which slot we're in
        jsr     LFF58                           ; Call $#FF58 which is a RTS this puts PC on the stack
        tsx                                     ; X = S
        lda     $0100,x                         ; A = ($0100 + X) (Load the high byte of the PC)
        asl     a                               ; A = A << 1
        asl     a                               ; A = A << 1
        asl     a                               ; A = A << 1
        asl     a                               ; A = A << 1 (basically A = slot number * 16)
        sta     $2B                             ; ($2B) = A (Store slot number * 16)
        tax                                     ; X = A (Slot Number * 16)

; INIT X = slot * 16 (as does ($2B)) init the drive now
        lda     $C08E,x                         ; Set READ mode on disk
        lda     $C08C,x                         ; Read the data latch
        lda     $C08A,x                         ; Select Drive 1
        lda     $C089,x                         ; Turn Motor On

; MOVE the head to the track 0 position by moving it 80 half tracks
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

; We want to read track ($41) == 0, expect checksum ($3D) == 0, store at ptr_lo == #$00
        sta     $26                             ; ($26) = A (A=0 because FCA8)
        sta     $3D                             ; ($3D) = A
        sta     $41                             ; ($41) = A
; Set ptr_lo of MAIN data array to #$08 (so we're storing to ($0800))
        lda     #$08                            ; A = #$08
        sta     $27                             ; ($27) = A (#$08) setting indirect pointer at ($26) to $0800

; *** READ SECTOR (Cx5C) ***
        ; Start reading a sector
        ; ($26..$27) == pointer where to store sector data
        ; ($3D)      == target checksum
        ; ($41)      == target sector to read 
LC65C:  clc                                     ; clear carry
; READ Sector addressing 3-byte (D5 AA 96) header 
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
LC683:  ldy     #$03                            ; Y = 3 (4 post dec loops for the 4 bytes)
LC685:  sta     $40                             ; ($40) = A (A starts as 0)
LC687:  lda     $C08C,x                         ; read data latch
        bpl     LC687                           ; loop while bit 7 is clear
        rol     a                               ; ROL A
        sta     $3C                             ; ($3C) = A (rotated data latch value)
LC68F:  lda     $C08C,x                         ; read data latch
        bpl     LC68F                           ; loop while bit 7 is clear
        and     $3C                             ; A = A & ($3C) (1-and-1 decoding, A is now decoded value)
        dey                                     ; Y = Y - 1
; we jump back 3 times (loop executes 4 times)
; this means we exit the loop with ($40) being the sector number read in
; and A being the checksum read in
        bne     LC685                           ; Jump to Cx85 4 times
        plp                                     ; pull SR
        cmp     $3D                             ; A - ($3D) (compare checksum to ($3D)
        bne     LC65C                           ; Jump to Cx5C if A != ($3D)
        lda     $40                             ; A = ($40)
        cmp     $41                             ; A - ($41) (compare sector # we read in to ($41)
        bne     LC65C                           ; Jump to Cx5C if A != ($41)
        bcs     LC65D                           ; Jump if A >= ($41) to Cx5D

; READ in AUX array (86 nibbles) to ($300.$355)
LC6A6:  ldy     #$56                            ; Y = #$56 ( aux array stride is 86 ($56) )
LC6A8:  sty     $3C                             ; ($3C) = Y [#$56]
LC6AA:  ldy     $C08C,x                         ; read from data latch
        bpl     LC6AA                           ; loop until bit 7 is set
        eor     $02D6,y                         ; A = A ^ ($02D6 + y)
        ldy     $3C                             ; Y = ($3C) (rotated data latch value)
        dey                                     ; Y = Y - 1
; STORE AUX array at $0300..$0355
        sta     $0300,y                         ; ($300 + y) = A ($2D6 + y + 1)
        bne     LC6A8                           ; Jump to CxA8 while Y > 0

; READ in DATA array (256 nibbles) through pointer at ($26), then + y
LC6BA:  sty     $3C                             ; ($3C) = Y  (save counter out of 256 to $3C)
LC6BC:  ldy     $C08C,x                         ; read data latch
        bpl     LC6BC                           ; loop while bit set is clear
        eor     $02D6,y                         ; A = A ^ ($02D6+y)
                                                ; all valid bytes have bit 7 set
                                                ; $80 + $02D6 = $356 which is the start of the lookup table made above
        ldy     $3C                             ; Y = ($3C) (load counter out of 256)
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
        inc     $27                             ; ($27) += 1 (move to next page for MAIN storage)
        inc     $3D                             ; ($3D) += 1 (move to next sector)
        lda     $3D                             ; A = ($3D)    (load next sector #)
        cmp     $0800                           ; A - ($0800)  (compare to value stored at $0800)
        ldx     $2B                             ; X = ($2B) (reload card slot * 16 into X)
        bcc     LC6D3                           ; Jump to CxD3 if ($3D) <= ($800) (this is borrowed jump to stay within -128..127 range)
        jmp     L0801                           ; Jump to $801 (initial boot loader)

; ----------------------------------------------------------------------------
        brk                                     ; C6FB 00                       .
        brk                                     ; C6FC 00                       .
        brk                                     ; C6FD 00                       .
        brk                                     ; C6FE 00                       .
        brk                                     ; C6FF 00                       .
