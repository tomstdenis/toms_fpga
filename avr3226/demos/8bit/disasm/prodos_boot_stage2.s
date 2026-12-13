; da65 V2.19 - Git 77b648461
; ProDOS 2.4.2 boot sector - Stage 2 ($0900-$0AFF)
; Re-annotated with Disk II 16-sector ROM & Stage 1 context

        .setcpu "6502"

; ----------------------------------------------------------------------------
L0048           := $0048        ; Indirect vector used by `jmp ($0048)` at $091A
L2020           := $2020        ; Target/stub address in ProDOS header ($0909-$0911)
LF479           := $F479        ; Apple II monitor routine
LFC58           := $FC58        ; Apple II monitor HOME (clear screen & home cursor)
; ----------------------------------------------------------------------------

; $0900-$0911: Boot sector / ProDOS signature header
; Note: $08FF is $4C (`JMP`), so $08FF + $0900..$0901 (`3F 09`) == `JMP $093F`
        .byte   $3F                             ; 0900: low byte of error handler ($093F)
        ora     #$26                            ; 0901: high byte ($09) + payload byte ($26)
        bvc     L0957                           ; 0903: signature/header bytes checked by stage 1
        .byte   $4F                             ; 0905: 'O'
        .byte   $44                             ; 0906: 'D'
        .byte   $4F                             ; 0907: 'O'
        .byte   $53                             ; 0908: 'S'
        jsr     L2020                           ; 0909: header/loader vector slots
        jsr     L2020                           ; 090C
        jsr     L2020                           ; 090F

; ----------------------------------------------------------------------------
; Stage 2 block-read entry point (called via `jsr L0912` from Stage 1)
; Copies destination buffer ptr ($60.$61) -> ($44.$45) and jumps to ($0048)
L0912:  lda     $60                             ; 0912: dest buffer ptr lo
        sta     $44                             ; 0914: read routine buffer ptr lo
        lda     $61                             ; 0916: dest buffer ptr hi
        sta     $45                             ; 0918: read routine buffer ptr hi -> copied to $27
        jmp     (L0048)                         ; 091A: indirect jump via $48.$49 (e.g. $0986)

; ----------------------------------------------------------------------------
; $091D-$092E: Patch tables copied by Stage 1 (`L0843`) into relocated Disk II code:
;   $091D..$0923 (7 bytes) -> offsets Y into $09F2+Y
;   $0924..$092A (7 bytes) -> patch bytes written to $09F2+Y
;   $092B..$0931 (7 bytes) -> patch bytes written to $0A7F+X (overlaps $092F+)
; (Disassembled below as bogus instructions because they are data tables)
        php                                     ; 091D: patch offset table start
        asl     $3F24,x                         ; 091E
        eor     $47                             ; 0921
        ror     $F4,x                           ; 0923: patch byte table start
        .byte   $D7                             ; 0925
        cmp     ($B6),y                         ; 0926
        .byte   $4B                             ; 0928
        ldy     $AC,x                           ; 0929
        ldx     $2B                             ; 092B: $0A7F patch bytes start
        clc                                     ; 092D
        rts                                     ; 092E

; ----------------------------------------------------------------------------
; Alternate/unused helper routines in Stage 2
        jmp     L09BC                           ; 092F: jump to track seek & read core

        lda     #$9F                            ; 0932: push return address $FF9F
        pha                                     ; 0934
        lda     #$FF                            ; 0935
        pha                                     ; 0937
        lda     #$01                            ; 0938
        ldx     #$00                            ; 093A
        jmp     LF479                           ; 093C

; ----------------------------------------------------------------------------
; Fatal boot error handler (entered via `JMP $093F` from `L08FF` at $08FF)
L093F:  jsr     LFC58                           ; 093F: HOME (clear screen)
        ldy     #$1C                            ; 0942: copy 29 bytes ($1C..$00)
L0944:  lda     L0950,y                         ; 0944: read high-ASCII error message
        sta     $05AE,y                         ; 0947: write to Apple II screen line ($05AE+)
        dey                                     ; 094A
        bpl     L0944                           ; 094B
L094D:  jmp     L094D                           ; 094D: halt in infinite loop

; ----------------------------------------------------------------------------
; $0950-$096C: High-ASCII message "***UNABLE TO LOAD PRODOS**"
; (Disassembled as instructions/data by da65)
L0950:  tax                                     ; 0950: '*' ($AA)
        tax                                     ; 0951: '*' ($AA)
        tax                                     ; 0952: '*' ($AA)
        ldy     #$D5                            ; 0953: 'U' ($D5)
        .byte   $CE                             ; 0955: 'N' ($CE)
        .byte   $C1                             ; 0956: 'A' ($C1)
L0957:  .byte   $C2                             ; 0957: 'B' ($C2)
        cpy     $A0C5                           ; 0958: 'L' ($CC), 'E' ($C5), ' ' ($A0)
        .byte   $D4                             ; 095B: 'T' ($D4)
        .byte   $CF                             ; 095C: 'O' ($CF)
        ldy     #$CC                            ; 095D: ' ' ($A0), 'L' ($CC)
        .byte   $CF                             ; 095F: 'O' ($CF)
        cmp     ($C4,x)                         ; 0960: 'A' ($C1), 'D' ($C4)
        ldy     #$D0                            ; 0962: ' ' ($A0), 'P' ($D0)
        .byte   $D2                             ; 0964: 'R' ($D2)
        .byte   $CF                             ; 0965: 'O' ($CF)
        cpy     $CF                             ; 0966: 'D' ($C4), 'O' ($CF)
        .byte   $D3                             ; 0968: 'S' ($D3)
        ldy     #$AA                            ; 0969: '*' ($AA)
        tax                                     ; 096B: '*' ($AA)
        tax                                     ; 096C: '*' ($AA)

; Step stepper motor phase ($53) with direction in Carry (C=1 -> +1, C=0 -> -1)
L096D:  lda     $53                             ; 096D: current stepper phase (half-track)
L096F:  and     #$03                            ; 096F: mod 4 phases (0..3)
        rol     a                               ; 0971: shift phase into bit 1
        ora     $2B                             ; 0972: combine with slot * $10 ($C080 + slot*$10 + phase*2)
        tax                                     ; 0974
        lda     $C080,x                         ; 0975: step motor phase off/on softswitch
        lda     #$2C                            ; 0978: outer delay count ($2C = 44)
L097A:  ldx     #$11                            ; 097A: inner loop count ($11 = 17)
L097C:  dex                                     ; 097C
        bne     L097C                           ; 097D
        sbc     #$01                            ; 097F: decrement outer delay counter
        bne     L097A                           ; 0981
        ldx     $2B                             ; 0983: restore X = slot * $10
        rts                                     ; 0985

; ----------------------------------------------------------------------------
; ProDOS block-read routine (pointed to by $48.$49 = $0986 when called via L0912)
; Converts ProDOS block number in $46.$47 into track/sector and reads 2 sectors (512B)
        lda     $46                             ; 0986: block number low byte
        and     #$07                            ; 0988: bits [2:0] -> sector-within-track base
        cmp     #$04                            ; 098A
        and     #$03                            ; 098C
        php                                     ; 098E
        asl     a                               ; 098F
        plp                                     ; 0990
        rol     a                               ; 0991: compute starting physical/logical sector
        sta     $3D                             ; 0992: store target sector in $3D
        lda     $47                             ; 0994: block number high byte
        lsr     a                               ; 0996: shift bit 0 of $47 into Carry
        lda     $46                             ; 0997: block number low byte
        ror     a                               ; 0999: rotate Carry into bit 7 -> block / 2
        lsr     a                               ; 099A
        lsr     a                               ; 099B: block / 8 == track number (0..34)
        sta     $41                             ; 099C: store target track in $41
        asl     a                               ; 099E: track * 2 == target half-track phase
        sta     $51                             ; 099F: store target half-track in $51
        lda     $45                             ; 09A1: destination buffer start page (from $61 via L0912)
        sta     $27                             ; 09A3: set high byte of data buffer ptr ($26.$27)
        ldx     $2B                             ; 09A5: X = slot * $10
        lda     $C089,x                         ; 09A7: turn drive motor on / select
        jsr     L09BC                           ; 09AA: seek track and read first sector of block
        inc     $27                             ; 09AD: advance destination buffer by +$0100 (second sector)
        inc     $3D                             ; 09AF: next sector number
        inc     $3D                             ; 09B1: +2 sector interleave step
        bcs     L09B8                           ; 09B3: skip second sector read if carry set
        jsr     L09BC                           ; 09B5: read second sector of the 512-byte ProDOS block
L09B8:  ldy     $C088,x                         ; 09B8: motor off / drive softswitch access
L09BB:  rts                                     ; 09BB

; ----------------------------------------------------------------------------
; Seek to target half-track ($51) and read one 256-byte sector
L09BC:  lda     $40                             ; 09BC: current half-track position
        asl     a                               ; 09BE
        sta     $53                             ; 09BF: current stepper phase
        lda     #$00                            ; 09C1
        sta     $54                             ; 09C3: clear step counter/temp $54
L09C5:  lda     $53                             ; 09C5: current half-track
        sta     $50                             ; 09C7: save previous half-track
        sec                                     ; 09C9
        sbc     $51                             ; 09CA: compare current half-track vs target ($51)
        beq     L09E2                           ; 09CC: arrived at target track -> read sector
        bcs     L09D4                           ; 09CE: current > target -> step inward/outward (-1)
        inc     $53                             ; 09D0: current < target -> increment half-track (+1)
        bcc     L09D6                           ; 09D2: always branches (C=0)
L09D4:  dec     $53                             ; 09D4: decrement half-track (-1)
L09D6:  sec                                     ; 09D6: C=1 (step direction +1)
        jsr     L096D                           ; 09D7: step motor phase
        lda     $50                             ; 09DA: old half-track
        clc                                     ; 09DC: C=0 (step direction -1)
        jsr     L096F                           ; 09DD: step opposite phase
        bne     L09C5                           ; 09E0: continue stepping until equal
L09E2:  ldy     #$7F                            ; 09E2: retry/scan counter ($7F)
        sty     $52                             ; 09E4: save outer retry count in $52
        php                                     ; 09E6: push processor status
L09E7:  plp                                     ; 09E7
L09E8:  sec                                     ; 09E8: set carry (expecting address field $96)
        dec     $52                             ; 09E9: decrement outer retry counter
        beq     L09BB                           ; 09EB: retries exhausted -> return (C=1 error)
        clc                                     ; 09ED: clear carry (expecting data field $AD)
L09EE:  php                                     ; 09EE: save address/data mode flag on stack
L09EF:  dey                                     ; 09EF: decrement inner nibble search count
        beq     L09E7                           ; 09F0: inner loop expired -> outer retry
L09F2:  lda     $C08C,x                         ; 09F2: poll Disk II data latch ($C08C + slot*$10)
        bpl     L09F2                           ; 09F5: wait until bit 7 set (valid nibble)
L09F7:  eor     #$D5                            ; 09F7: check first prologue byte $D5
        bne     L09EF                           ; 09F9: not $D5 -> keep scanning
L09FB:  lda     $C08C,x                         ; 09FB: read second prologue byte
        bpl     L09FB                           ; 09FE
        cmp     #$AA                            ; 0A00: must be $AA
        bne     L09F7                           ; 0A02: mismatch -> re-check as $D5
        nop                                     ; 0A04: timing padding
L0A05:  lda     $C08C,x                         ; 0A05: read third prologue byte
        bpl     L0A05                           ; 0A08
        cmp     #$96                            ; 0A0A: address prologue ($D5 AA 96)?
        beq     L0A17                           ; 0A0C: yes -> decode 4x2 address/sector bytes
        plp                                     ; 0A0E: restore mode flag
        bcc     L09E8                           ; 0A0F: if looking for address field, retry
        eor     #$AD                            ; 0A11: check data prologue ($D5 AA AD)?
        beq     L0A3A                           ; 0A13: yes -> read 6-and-2 encoded sector data
L0A15:  bne     L09E8                           ; 0A15: unexpected prologue byte -> retry

; Decode 4 pairs of 4-and-4 encoded bytes (volume, track, sector, checksum)
L0A17:  ldy     #$03                            ; 0A17: 4 fields (3 down to 0)
L0A19:  sta     $40                             ; 0A19: save previously decoded field in $40
L0A1B:  lda     $C08C,x                         ; 0A1B: read odd bits byte
        bpl     L0A1B                           ; 0A1E
        rol     a                               ; 0A20: shift bit 0 into bit 1 (align 4-and-4 bits)
        sta     $3C                             ; 0A21: temp odd-bits mask
L0A23:  lda     $C08C,x                         ; 0A23: read even bits byte
        bpl     L0A23                           ; 0A26
        and     $3C                             ; 0A28: combine odd & even 4-and-4 bits
        dey                                     ; 0A2A
        bne     L0A19                           ; 0A2B: loop for all 4 bytes (last is checksum)
        plp                                     ; 0A2D: restore mode flag
        cmp     $3D                             ; 0A2E: compare decoded checksum against expected $3D
        bne     L09E8                           ; 0A30: checksum mismatch -> retry
        lda     $40                             ; 0A32: decoded sector/header byte in $40
        cmp     $41                             ; 0A34: compare against target track/sector $41
        bne     L0A83                           ; 0A36: mismatch -> jump to L09BC
        bcs     L09EE                           ; 0A38: valid address field -> look for data field ($AD)

; Read & decode 6-and-2 encoded sector payload:
; 1) 86 ($56) aux nibbles -> $0300..$0355
L0A3A:  ldy     #$56                            ; 0A3A: 86 aux nibbles
L0A3C:  sty     $3C                             ; 0A3C: save remaining count in $3C
L0A3E:  ldy     $C08C,x                         ; 0A3E: read encoded disk byte
        bpl     L0A3E                           ; 0A41
        eor     $02D6,y                         ; 0A43: decode via 6-and-2 table ($02D6+Y -> $0356..$03D5)
        ldy     $3C                             ; 0A46
        dey                                     ; 0A48
        sta     $0300,y                         ; 0A49: store aux nibble in $0300..$0355
        bne     L0A3C                           ; 0A4C: loop 86 times

; 2) 256 ($00 -> $FF..$00) data nibbles -> ($26),Y
L0A4E:  sty     $3C                             ; 0A4E: save index Y in $3C
L0A50:  ldy     $C08C,x                         ; 0A50: read encoded disk byte
        bpl     L0A50                           ; 0A53
        eor     $02D6,y                         ; 0A55: decode via 6-and-2 lookup table
        ldy     $3C                             ; 0A58
        sta     ($26),y                         ; 0A5A: store 6-bit nibble at buffer ($26)+Y
        iny                                     ; 0A5C
        bne     L0A4E                           ; 0A5D: loop 256 times

; 3) Read & verify trailing data checksum nibble
L0A5F:  ldy     $C08C,x                         ; 0A5F: read checksum nibble
        bpl     L0A5F                           ; 0A62
        eor     $02D6,y                         ; 0A64: XOR with decoded running checksum
        bne     L0A15                           ; 0A67: non-zero -> checksum error, retry

; 4) Post-process 256 bytes: merge 2 bottom bits from $0300..$0355 into ($26),Y
        ldy     #$00                            ; 0A69: byte index 0..255
L0A6B:  ldx     #$56                            ; 0A6B: aux table index (86 down to 0)
L0A6D:  dex                                     ; 0A6D
        bmi     L0A6B                           ; 0A6E: wrap X from $FF back to $55
        lda     ($26),y                         ; 0A70: load 6-bit data byte
        lsr     $0300,x                         ; 0A72: shift bit 0 of aux byte into Carry
        rol     a                               ; 0A75: rotate bit into A
        lsr     $0300,x                         ; 0A76: shift next bit of aux byte into Carry
        rol     a                               ; 0A79: rotate bit into A (now full 8-bit byte)
        sta     ($26),y                         ; 0A7A: store decoded byte back to buffer
        iny                                     ; 0A7C
        bne     L0A6D                           ; 0A7D: loop for all 256 bytes in sector

; Patched exit (`L0843` writes 7 bytes from `$092B` into `$0A7F`): restores X & returns C=0
        ldx     $2B                             ; 0A7F: restore X = slot * $10 (patched at L0843)
        clc                                     ; 0A81: clear carry to indicate read success
        rts                                     ; 0A82

; ----------------------------------------------------------------------------
L0A83:  jmp     L09BC                           ; 0A83: re-seek / re-read on header mismatch

; ----------------------------------------------------------------------------
; Unused padding ($0A86-$0AFF)
        brk                                     ; 0A86
        ; ... ($00 padding through $0AFF)