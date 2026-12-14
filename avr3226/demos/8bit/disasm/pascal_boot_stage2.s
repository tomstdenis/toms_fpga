; da65 V2.19 - Git 77b648461
; Created:    2026-12-13 21:04:12
; Input file: tmp.bin ($0900-$0AFF: Apple Pascal / Disk II RWTS & block/sector driver)
; Page:       1

        .setcpu "6502"

; ----------------------------------------------------------------------------
; Internal / Language Card ($D000+) & Pascal/RWTS routines
L0B61           := $0B61        ; Continuation target later in $0B00 page
LD000           := $D000        ; Language Card RAM entry / stepper or low-level helper
LD187           := $D187        ; RWTS / error or retry handler in LC RAM
LD259           := $D259        ; RWTS exit / status return routine in LC RAM
LD26B           := $D26B        ; Head seek / stepper pulse routine in LC RAM
LD28C           := $D28C        ; Pre-write / address check helper in LC RAM
LD31A           := $D31A        ; Write 6-and-2 / sync nibble to disk ($C08D,x)
LD31B           := $D31B        ; Write timing / gap nibble helper in LC RAM
LD31D           := $D31D        ; Write trailer / checksum flush in LC RAM
LD324           := $D324        ; Read / match address or data field in LC RAM
LD382           := $D382        ; Timing / delay / motor or status check in LC RAM
LD502           := $D502        ; Block / sector setup helper in LC RAM
LD5DA           := $D5DA        ; Post-operation / status update in LC RAM
LD658           := $D658        ; Sector/block buffer helper in LC RAM
LD6A2           := $D6A2        ; Single step / track step helper in LC RAM
; ----------------------------------------------------------------------------

        bne     L0902           ; 0900 D0 00      ; Branch +0 (no-op branch to next byte)
L0902:  beq     L0907           ; 0902 F0 03      ; Always branches to $0907 (Z=1 from prior compare/branch)
        jmp     LD187           ; 0904 4C 87 D1   ; Fallback jump into LC RAM routine at $D187

; ----------------------------------------------------------------------------
; Convert / map sector or block index and check bounds against RWTS table ($03A8-$03A9)
L0907:  tya                     ; 0907 98         ; Move Y (sector/index) into A
        lsr     a               ; 0908 4A         ; Divide by 2 (carry gets old bit 0)
        bcc     L090D           ; 0909 90 02      ; If bit 0 was 0, skip setting bit 3
        ora     #$08            ; 090B 09 08      ; Set bit 3 ($08) for odd index mapping
L090D:  sec                     ; 090D 38         ; Prepare subtraction
        sbc     $BD             ; 090E E5 BD      ; Subtract base/offset in ZP $BD
        bcc     L0940           ; 0910 90 2E      ; Out of range -> jump to LD187
        tay                     ; 0912 A8         ; Save adjusted index in Y
        clc                     ; 0913 18         ; Clear carry for addition
        adc     $03A9           ; 0914 6D A9 03   ; Add RWTS parameter/offset at $03A9
        iny                     ; 0917 C8         ; Increment Y
        cpy     $BF             ; 0918 C4 BF      ; Compare Y against limit in ZP $BF
        bcc     L092A           ; 091A 90 0E      ; If Y < ($BF), use table value at $03A8
        bne     L0940           ; 091C D0 22      ; If Y > ($BF), fail -> LD187
        ldy     $BE             ; 091E A4 BE      ; If Y == ($BF), load ZP $BE
        beq     L092A           ; 0920 F0 08      ; If ($BE) == 0, use $03A8
        sta     $C5             ; 0922 85 C5      ; Store computed value in ZP $C5
        ldy     #$00            ; 0924 A0 00      ; Y = 0
        lda     #$02            ; 0926 A9 02      ; A = 2
        bcs     L092D           ; 0928 B0 03      ; Branch to store $3E and $3F
L092A:  ldy     $03A8           ; 092A AC A8 03   ; Load count/param from RWTS table at $03A8
L092D:  sty     $3E             ; 092D 84 3E      ; Store ZP $3E
        sta     $3F             ; 092F 85 3F      ; Store ZP $3F
        plp                     ; 0931 28         ; Restore processor flags
        php                     ; 0932 08         ; Re-save flags on stack
        bcs     L0943           ; 0933 B0 0E      ; If carry set, proceed to sector/block handler at $0943
        jsr     LD658           ; 0935 20 58 D6   ; Call LC helper $D658
        ldx     $03A1           ; 0938 AE A1 03   ; Load slot*16 (RWTS IOB slot offset) from $03A1
        lda     $CB             ; 093B A5 CB      ; Load current sector/index from ZP $CB
        sta     $03A5           ; 093D 8D A5 03   ; Save in RWTS table at $03A5
L0940:  jmp     LD187           ; 0940 4C 87 D1   ; Jump to LC handler $D187

; ----------------------------------------------------------------------------
; Sector/block transfer setup & completion
L0943:  jsr     LD502           ; 0943 20 02 D5   ; Call LC setup routine $D502
        bcs     L0940           ; 0946 B0 F8      ; On error (C=1), jump to LD187
L0948:  ldy     $CB             ; 0948 A4 CB      ; Load index from ZP $CB
        lda     #$FF            ; 094A A9 FF      ; Marker/status value $FF
        sta     $D0,y           ; 094C 99 D0 00   ; Mark entry in ZP table at $D0+Y as $FF
        sta     $03A5           ; 094F 8D A5 03   ; Mark $03A5 as $FF
        dec     $C3             ; 0952 C6 C3      ; Decrement remaining count in ZP $C3
        bne     L0940           ; 0954 D0 EA      ; If still non-zero, jump to LD187
        plp                     ; 0956 28         ; Pull saved flags
        clc                     ; 0957 18         ; Clear carry (success indicator)
        .byte   $24             ; 0958 24         ; BIT zero-page trick: skips `sec` at $0959 when entered at $0957
L0959:  sec                     ; 0959 38         ; Set carry (error/alt path)
        sta     $03AD           ; 095A 8D AD 03   ; Store status/result in $03AD
        lda     $C088,x         ; 095D BD 88 C0   ; Touch Disk II / LC softswitch at $C088+X
        rts                     ; 0960 60         ; Return to caller

; ----------------------------------------------------------------------------
; Drive/slot status & screen/status buffer update ($0961-$098B)
        jsr     LD28C           ; 0961 20 8C D2   ; Call LC helper $D28C
        bcc     L0948           ; 0964 90 E2      ; If C=0, finish via $0948
        pla                     ; 0966 68         ; Pop byte from stack
        lda     #$10            ; 0967 A9 10      ; A = $10
        bcs     L0959           ; 0969 B0 EE      ; If C=1, jump to $0959 (set C, store $03AD, touch $C088+X, RTS)
        asl     a               ; 096B 0A         ; Shift left
        pha                     ; 096C 48         ; Push value
        lda     $C080,x         ; 096D BD 80 C0   ; Stepper phase 0 off for slot X
        lda     $C082,x         ; 0970 BD 82 C0   ; Stepper phase 1 off for slot X
        lda     $C084,x         ; 0973 BD 84 C0   ; Stepper phase 2 off for slot X
        lda     $C086,x         ; 0976 BD 86 C0   ; Stepper phase 3 off for slot X
        ldy     $C7             ; 0979 A4 C7      ; Load drive/index from ZP $C7
        lda     $0478,y         ; 097B B9 78 04   ; Read screen hole / status byte at $0478+Y
        sta     $DF62           ; 097E 8D 62 DF   ; Save in LC/high RAM work byte $DF62
        pla                     ; 0981 68         ; Restore pushed value
        sta     $0478,y         ; 0982 99 78 04   ; Update status byte at $0478+Y
        jsr     LD5DA           ; 0985 20 DA D5   ; Call LC helper $D5DA
        lsr     $DF62           ; 0988 4E 62 DF   ; Shift $DF62 right
        rts                     ; 098B 60         ; Return

; ----------------------------------------------------------------------------
; Disk II write / format sector routine (6-and-2 encoding to $C08D,x) ($098C-$0A15)
        sec                     ; 098C 38         ; Set carry
        stx     $CE             ; 098D 86 CE      ; Save slot*16 (X) in ZP $CE
        stx     $DF61           ; 098F 8E 61 DF   ; Save slot*16 in $DF61
        lda     $C08D,x         ; 0992 BD 8D C0   ; Set Disk II write mode / read status ($C08D+X)
        lda     $C08E,x         ; 0995 BD 8E C0   ; Disk II Q7/read mode check ($C08E+X)
        bmi     L0A16           ; 0998 30 7C      ; If write-protected (bit 7 set), jump to $0A16
        lda     $0300           ; 099A AD 00 03   ; Load initial byte from AUX/buffer at $0300
        sta     $CF             ; 099D 85 CF      ; Save in ZP $CF
        lda     #$FF            ; 099F A9 FF      ; Sync/data byte $FF
        sta     $C08F,x         ; 09A1 9D 8F C0   ; Arm Disk II write latch ($C08F+X)
        ora     $C08C,x         ; 09A4 1D 8C C0   ; Read/combine data latch ($C08C+X)
        pha                     ; 09A7 48         ; Short timing delay (push/pull/NOP)
        pla                     ; 09A8 68         ;
        nop                     ; 09A9 EA         ;
        ldy     #$04            ; 09AA A0 04      ; Write 4 sync/header cycles
L09AC:  pha                     ; 09AC 48         ; Timing delay
        pla                     ; 09AD 68         ;
        jsr     LD31B           ; 09AE 20 1B D3   ; Call LC write delay/nibble helper
        dey                     ; 09B1 88         ; Decrement counter
        bne     L09AC           ; 09B2 D0 F8      ; Repeat 4 times
        lda     #$D5            ; 09B4 A9 D5      ; Data field prologue byte 1: $D5
        jsr     LD31A           ; 09B6 20 1A D3   ; Write $D5 to disk
        lda     #$AA            ; 09B9 A9 AA      ; Data field prologue byte 2: $AA
        jsr     LD31A           ; 09BB 20 1A D3   ; Write $AA to disk
        lda     #$AD            ; 09BE A9 AD      ; Data field prologue byte 3: $AD (16-sector data mark)
        jsr     LD31A           ; 09C0 20 1A D3   ; Write $AD to disk
        tya                     ; 09C3 98         ; Y is 0 -> A = 0 (running checksum starts at 0)
        ldy     #$56            ; 09C4 A0 56      ; Y = 86 ($56) auxiliary 2-bit nibbles
        bne     L09CB           ; 09C6 D0 03      ; Always branches to $09CB (Y != 0)
L09C8:  lda     $0300,y         ; 09C8 B9 00 03   ; Load next AUX byte ($0300+Y)
L09CB:  eor     $02FF,y         ; 09CB 59 FF 02   ; XOR with buffer byte at $02FF+Y (rolling checksum)
        tax                     ; 09CE AA         ; Index into 6-and-2 encode table
        lda     $D403,x         ; 09CF BD 03 D4   ; Translate 6-bit value to disk nibble via table at $D403
        ldx     $CE             ; 09D2 A6 CE      ; Restore slot*16 into X
        sta     $C08D,x         ; 09D4 9D 8D C0   ; Write encoded nibble to disk data latch ($C08D+X)
        lda     $C08C,x         ; 09D7 BD 8C C0   ; Strobe/check Disk II latch ($C08C+X)
        dey                     ; 09DA 88         ; Decrement Y toward 0
        bne     L09C8           ; 09DB D0 EB      ; Loop across 86 AUX nibbles
        lda     $CF             ; 09DD A5 CF      ; Load saved checksum/value from $CF
        nop                     ; 09DF EA         ; Timing NOP for Disk II byte cadence
L09E0:  eor     $0200,y         ; 09E0 59 00 02   ; XOR with 256-byte data buffer at $0200+Y
        tax                     ; 09E3 AA         ; Encode table index
        lda     $D403,x         ; 09E4 BD 03 D4   ; Translate nibble via $D403+X
        ldx     $DF61           ; 09E7 AE 61 DF   ; Load slot*16 from $DF61
        sta     $C08D,x         ; 09EA 9D 8D C0   ; Write encoded data nibble to disk ($C08D+X)
        lda     $C08C,x         ; 09ED BD 8C C0   ; Strobe/check latch ($C08C+X)
        lda     $0200,y         ; 09F0 B9 00 02   ; Reload buffer byte for checksum update
        iny                     ; 09F3 C8         ; Advance buffer index Y (0..255)
        bne     L09E0           ; 09F4 D0 EA      ; Loop 256 times
        tax                     ; 09F6 AA         ; Final checksum nibble index
        lda     $D403,x         ; 09F7 BD 03 D4   ; Encode checksum nibble
        ldx     $CE             ; 09FA A6 CE      ; Restore slot*16
        jsr     LD31D           ; 09FC 20 1D D3   ; Write checksum / epilogue via $D31D
        lda     #$03            ; 09FF A9 03      ; Retry/loop count = 3
L0A01:  jsr     LD000           ; 0A01 20 00 D0   ; Call LC routine $D000
        jsr     LD382           ; 0A04 20 82 D3   ; Call LC status/timing routine $D382
        bne     L0A01           ; 0A07 D0 F8      ; Repeat while Z=0
        ldx     $03A1           ; 0A09 AE A1 03   ; Load slot*16 from $03A1
        stx     $03AF           ; 0A0C 8E AF 03   ; Store in $03AF
        jsr     LD382           ; 0A0F 20 82 D3   ; Call $D382
        php                     ; 0A12 08         ; Push status flags
        lda     $C089,x         ; 0A13 BD 89 C0   ; Touch Disk II / LC switch $C089+X

; ----------------------------------------------------------------------------
; Drive selection, track/sector seek & read loop ($0A16-$0AFD)
L0A16:  lda     $03A2           ; 0A16 AD A2 03   ; Load requested track/volume/param from $03A2
        cmp     $03B0           ; 0A19 CD B0 03   ; Compare with previous value at $03B0
        beq     L0A25           ; 0A1C F0 07      ; If unchanged, skip reset
        sta     $03B0           ; 0A1E 8D B0 03   ; Update cached value at $03B0
        plp                     ; 0A21 28         ; Pull flags
        ldy     #$00            ; 0A22 A0 00      ; Y = 0
        php                     ; 0A24 08         ; Push flags
L0A25:  and     #$01            ; 0A25 29 01      ; Isolate bit 0 (drive select bit)
        eor     #$01            ; 0A27 49 01      ; Invert drive bit
        ora     $03A1           ; 0A29 0D A1 03   ; Combine with slot*16 in $03A1
        tay                     ; 0A2C A8         ; Y = slot*16 + drive/switch offset
        cmp     $C08A,y         ; 0A2D D9 8A C0   ; Select Drive 1 / Drive 2 switch ($C08A+Y)
        lsr     a               ; 0A30 4A         ; Shift right
        php                     ; 0A31 08         ; Push carry
        lsr     a               ; 0A32 4A         ; Shift right
        lsr     a               ; 0A33 4A         ; Shift right
        plp                     ; 0A34 28         ; Pull carry
        ror     a               ; 0A35 6A         ; Rotate carry back into bit 7
        sta     $C7             ; 0A36 85 C7      ; Store drive/slot status in ZP $C7
        lda     #$EF            ; 0A38 A9 EF      ; Retry counter = $EF (239)
        sta     $46             ; 0A3A 85 46      ; Store in ZP $46
        lda     #$D8            ; 0A3C A9 D8      ; Outer retry counter = $D8 (216)
        sta     $47             ; 0A3E 85 47      ; Store in ZP $47
        plp                     ; 0A40 28         ; Pull flags
        php                     ; 0A41 08         ; Re-push flags
        bne     L0A4F           ; 0A42 D0 0B      ; Branch if Z=0
        ldy     #$08            ; 0A44 A0 08      ; Step 8 half-tracks (4 tracks)
L0A46:  jsr     LD6A2           ; 0A46 20 A2 D6   ; Step head via LC routine $D6A2
        dey                     ; 0A49 88         ; Decrement step counter
        bne     L0A46           ; 0A4A D0 FA      ; Loop 8 times
        ldx     $03A1           ; 0A4C AE A1 03   ; Reload slot*16 into X
L0A4F:  lda     $03A4           ; 0A4F AD A4 03   ; Load target track from RWTS param $03A4
        jsr     LD26B           ; 0A52 20 6B D2   ; Seek target track via LC routine $D26B
        plp                     ; 0A55 28         ; Pull flags
        bne     L0A78           ; 0A56 D0 20      ; If Z=0, jump to sector read loop at $0A78
        lda     $03AC           ; 0A58 AD AC 03   ; Check retry/mode flag at $03AC
        cmp     #$02            ; 0A5B C9 02      ; Compare with 2
        bne     L0A6F           ; 0A5D D0 10      ; If != 2, check $D382 at $0A6F
L0A5F:  ldy     #$12            ; 0A5F A0 12      ; Delay loop count = $12 (18)
L0A61:  dey                     ; 0A61 88         ; Spin delay
        bne     L0A61           ; 0A62 D0 FD      ;
        inc     $46             ; 0A64 E6 46      ; Increment retry counter $46
        bne     L0A5F           ; 0A66 D0 F7      ; Loop until $46 wraps to 0
        jsr     LD000           ; 0A68 20 00 D0   ; Call LC helper $D000
        inc     $47             ; 0A6B E6 47      ; Increment outer counter $47
        bne     L0A5F           ; 0A6D D0 F0      ; Loop until $47 wraps to 0
L0A6F:  jsr     LD382           ; 0A6F 20 82 D3   ; Check status/timing via $D382
        bne     L0A78           ; 0A72 D0 04      ; If non-zero, proceed to read loop at $0A78
        lda     #$09            ; 0A74 A9 09      ; Error code $09
        bne     L0ACF           ; 0A76 D0 57      ; Jump to exit via $0ACF -> LD259

L0A78:  lda     $03AC           ; 0A78 AD AC 03   ; Load mode/retry byte from $03AC
        ror     a               ; 0A7B 6A         ; Rotate right into carry
        php                     ; 0A7C 08         ; Push carry
        lda     #$FF            ; 0A7D A9 FF      ; Reset last-seen sector marker to $FF
        sta     $03A5           ; 0A7F 8D A5 03   ; Store in $03A5
L0A82:  ldy     #$80            ; 0A82 A0 80      ; Sector scan retry count = $80 (128)
        sty     $DF65           ; 0A84 8C 65 DF   ; Store in $DF65
L0A87:  dec     $DF65           ; 0A87 CE 65 DF   ; Decrement retry counter
        bmi     L0AAC           ; 0A8A 30 20      ; If < 0 (timed out), jump to $0AAC
        jsr     LD000           ; 0A8C 20 00 D0   ; Call LC helper $D000
        ldx     $03A1           ; 0A8F AE A1 03   ; Load slot*16 into X
        jsr     LD324           ; 0A92 20 24 D3   ; Read/decode sector header/data via $D324
        bcs     L0A87           ; 0A95 B0 F0      ; If carry set (read/checksum miss), retry
        lda     $CC             ; 0A97 A5 CC      ; Load matched sector/index from ZP $CC
        cmp     $DF62           ; 0A99 CD 62 DF   ; Compare with target in $DF62
        beq     L0AD2           ; 0A9C F0 34      ; Match -> process sector at $0AD2
        ldy     $C7             ; 0A9E A4 C7      ; Load drive/status index from $C7
        asl     a               ; 0AA0 0A         ; Shift left
        sta     $0478,y         ; 0AA1 99 78 04   ; Update status at $0478+Y
        lda     $DF62           ; 0AA4 AD 62 DF   ; Load $DF62
        dec     $DF64           ; 0AA7 CE 64 DF   ; Decrement recalibrate/retry counter $DF64
        bne     L0AC7           ; 0AAA D0 1B      ; If non-zero, continue at $0AC7
L0AAC:  dec     $DF66           ; 0AAC CE 66 DF   ; Decrement outer retry counter $DF66
        beq     L0ACC           ; 0AAF F0 1B      ; If 0, fail with error $40 at $0ACC
        lda     $DF62           ; 0AB1 AD 62 DF   ; Save $DF62
        pha                     ; 0AB4 48         ;
        lda     #$0A            ; 0AB5 A9 0A      ; Reset $DF64 = 10 ($0A)
        sta     $DF64           ; 0AB7 8D 64 DF   ;
        lda     #$60            ; 0ABA A9 60      ; Status marker $60
        ldy     $C7             ; 0ABC A4 C7      ;
        sta     $0478,y         ; 0ABE 99 78 04   ; Store $60 at $0478+Y
        lda     #$00            ; 0AC1 A9 00      ; A = 0
        jsr     LD26B           ; 0AC3 20 6B D2   ; Seek/recalibrate via $D26B
        pla                     ; 0AC6 68         ; Restore saved value
L0AC7:  jsr     LD26B           ; 0AC7 20 6B D2   ; Step/seek via $D26B
        bpl     L0A82           ; 0ACA 10 B6      ; Loop while N=0
L0ACC:  lda     #$40            ; 0ACC A9 40      ; Error code $40 (read/I/O error)
L0ACE:  plp                     ; 0ACE 28         ; Restore flags
L0ACF:  jmp     LD259           ; 0ACF 4C 59 D2   ; Return via LC RWTS exit handler $D259

; ----------------------------------------------------------------------------
; Sector matched ($0AD2-$0AFD)
L0AD2:  lda     $03A3           ; 0AD2 AD A3 03   ; Load expected/current parameter from $03A3
        pha                     ; 0AD5 48         ; Push to stack
        lda     $CD             ; 0AD6 A5 CD      ; Load status/volume/sector byte from ZP $CD
        sta     $03AE           ; 0AD8 8D AE 03   ; Save in $03AE
        pla                     ; 0ADB 68         ; Pull saved $03A3
        beq     L0AE6           ; 0ADC F0 08      ; If 0, proceed to $0AE6
        cmp     $CD             ; 0ADE C5 CD      ; Compare with ($CD)
        beq     L0AE6           ; 0AE0 F0 04      ; If equal, proceed to $0AE6
        lda     #$20            ; 0AE2 A9 20      ; Error code $20
        bne     L0ACE           ; 0AE4 D0 E8      ; Jump to exit via $0ACE
L0AE6:  plp                     ; 0AE6 28         ; Pull flags
        php                     ; 0AE7 08         ; Re-push flags
        bcs     L0AFD           ; 0AE8 B0 13      ; If C=1, jump to $0AFD
        lda     $CB             ; 0AEA A5 CB      ; Load current sector index from $CB
        cmp     $03A5           ; 0AEC CD A5 03   ; Compare with $03A5
        beq     L0B61           ; 0AEF F0 70      ; If matched, jump ahead to $0B61
        clc                     ; 0AF1 18         ; Clear carry
        adc     #$01            ; 0AF2 69 01      ; Increment sector index
        and     #$0F            ; 0AF4 29 0F      ; Wrap modulo 16 (16 sectors/track)
        cmp     $03A5           ; 0AF6 CD A5 03   ; Compare with $03A5
        beq     L0A87           ; 0AF9 F0 8C      ; If wrapped back to start, retry at $0A87
        sta     $CB             ; 0AFB 85 CB      ; Store next sector index in $CB
L0AFD:  ldy     $CB             ; 0AFD A4 CB      ; Load sector index into Y
        .byte   $B9             ; 0AFF B9         ; Truncated/partial opcode (`lda abs,y`) at end of dump
