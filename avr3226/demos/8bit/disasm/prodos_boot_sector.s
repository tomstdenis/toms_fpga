; ProDOS 2.4.2 boot sector - Stage 1 ($0800-$08FF)
; Re-annotated using stage 2 ($0900+) disassembly

        .setcpu "6502"

; Zero-page usage in Stage 1:
;   $26       = 6-and-2 decode buffer ptr lo (used by stage 2 RWTS)
;   $27       = Target track/sector or block index byte (set from $45 at $09A1)
;   $2B       = Slot * $10 (used by stage 2 Disk II I/O; initialized before/during boot)
;   $3D       = Target sector / checksum parameter (incremented at $0823, set at $0992)
;   $40       = Temp / track / header field
;   $42       = Init counter (set to 1)
;   $43       = Boot slot * $10 (saved from X at entry)
;   $44.$45   = Read buffer ptr (copied from $60.$61 by L0912)
;   $46.$47   = Loop counter (in init loop), then target memory ptr lo/hi (in L08E3)
;   $48.$49   = Pointer to pointer used by L0912's `jmp ($0048)`:
;               - Initially $CxFF (card signature check)
;               - Then $Cx00 (copy 16-sector ROM routine to $0994)
;               - Then $0986 (points L0912 to stage-2 block read routine)
;   $4A.$4B   = Scan ptr while searching $0C00+ for signature/marker;
;               then lo-byte table ptr ($1E00) for loading OS blocks
;   $4C.$4D   = Hi-byte table ptr ($1F00) for loading OS blocks
;   $4E       = Index (Y) into $1E00/$1F00 address tables during L08E3 load loop
;   $60.$61   = Destination buffer ptr passed into L0912 -> $44.$45 ($61 += 2 per block)

; ----------------------------------------------------------------------------
L0912           := $0912        ; Stage 2 wrapper: ($44.$45) = ($60.$61), jmp ($0048)
L2000           := $2000        ; ProDOS kernel entry point once loaded
LA132           := $A132        ; Alternate/legacy entry if carry clear on entry
; ----------------------------------------------------------------------------
        sec                     ; Set carry for normal boot path
        bcs     L0807           ; Branch to stage 1 entry
        jmp     LA132           ; Fallback jump if carry clear

; ----------------------------------------------------------------------------
; Entry: X = slot * $10 (e.g., $60 for slot 6), A = sector/stage state
L0807:  stx     $43             ; Save slot * $10 in $43
        cmp     #$03            ; Check if stage 2 / multi-sector load state >= 3
        php                     ; Save comparison carry flag on stack
        txa                     ; A = slot * $10
        and     #$70            ; Isolate slot bits [6:4]
        lsr     a
        lsr     a
        lsr     a
        lsr     a               ; Shift slot number into bits [2:0] (1..7)
        ora     #$C0            ; Form I/O ROM page $C1..$C7 (e.g., $C6)
        sta     $49             ; $48.$49 high byte = $Cx
        ldy     #$FF
        sty     $48             ; $48.$49 = $CxFF
        plp                     ; Restore comparison carry flag
        iny                     ; Y = 0
        lda     ($48),y         ; Read byte at $CxFF (signature/status byte)
        bne     L085B           ; Non-zero -> skip ROM copy/patch, go to block scan
        bcs     L0831           ; Carry set (A >= 3) -> copy & patch Disk II reader
        lda     #$03            ; First pass: mark sector/state count as 3
        sta     $0800           ; Store 3 at $0800
        inc     $3D             ; Bump $3D parameter/checksum target
        lda     $49             ; Push high byte ($Cx) for RTS-jump
        pha
        lda     #$5B            ; Push ($Cx5C - 1) so RTS jumps to $Cx5C in slot ROM
        pha
        rts                     ; Jump into slot ROM at $Cx5C

; ----------------------------------------------------------------------------
; Copy 16-sector Disk II read routine from slot ROM ($Cx63..$CxEA) to $0994..$0A1C
L0831:  sta     $40             ; Clear $40 (A is 0 from $CxFF)
        sta     $48             ; Set $48.$49 low byte to $00 ($Cx00)
        ldy     #$63            ; Start at offset $63 in slot ROM
L0837:  lda     ($48),y         ; Read byte from $Cx63+Y
        sta     $0994,y         ; Copy to relocated reader at $0994+Y
        iny
        cpy     #$EB            ; Copy until Y == $EB ($63..$EA)
        bne     L0837

; Apply 7-byte patches from stage 2 tables ($091D, $0924, $092B) into $09F2 and $0A7F
        ldx     #$06            ; 7 entries (indices 6 down to 0)
L0843:  ldy     $091D,x         ; Offset Y into $09F2+Y
        lda     $0924,x         ; Patch byte for $09F2+Y
        sta     $09F2,y
        lda     $092B,x         ; Patch byte for $0A7F+X
        sta     $0A7F,x
        dex
        bpl     L0843

        lda     #$09            ; Point $48.$49 to $0986 (stage 2 block-read routine)
        sta     $49
        lda     #$86
L085B:  ldy     #$00
        cmp     #$F9            ; Guard threshold for pointer low byte
        bcs     L0890           ; Jump to error/exit handler if A >= $F9
        sta     $48             ; $48.$49 = $0986 (indirect target for L0912)
        sty     $60             ; Buffer ptr low = $00
        sty     $4A             ; Scan ptr low = $00
        sty     $4C             ; Hi-byte table ptr low = $00
        sty     $4E             ; Block table index Y = 0
        sty     $47             ; Target ptr high = 0
        iny                     ; Y = 1
        sty     $42             ; Init $42 = 1
        iny                     ; Y = 2
        sty     $46             ; Loop counter = 2 (runs 2, 3, 4, 5 -> 4 blocks)
        lda     #$0C            ; Initial buffer page = $0C ($0C00)
        sta     $61             ; $60.$61 = $0C00
        sta     $4B             ; Scan ptr high = $0C ($0C00)

; Read 4 blocks into $0C00, $0E00, $1000, $1200 to locate ProDOS loader metadata
L0879:  jsr     L0912           ; Read block using buffer ($60.$61) via ptr ($48.$49)
        bcs     L08E6           ; Carry set -> read error, jump to L08FF ($093F)
        inc     $61             ; Advance destination buffer by 2 pages (+$0200 / 1 block)
        inc     $61
        inc     $46             ; Increment block loop counter
        lda     $46
        cmp     #$06            ; Done after 4 blocks (2..5)?
        bcc     L0879
        lda     $0C00           ; Check first two bytes at $0C00/$0C01 are zero
        ora     $0C01
L0890:  bne     L08FF           ; Non-zero -> invalid header/error, jump to $093F
        lda     #$04            ; Initial scan offset = 4
        bne     L0898           ; Always branches (A == 4)
L0896:  lda     $4A             ; Resume scan from current $4A low byte
L0898:  clc
        adc     $0C23           ; Step scan offset by stride byte at $0C23
        tay
        bcc     L08AC           ; No page wrap -> keep current $4B
        inc     $4B             ; Wrapped page -> increment $4B high byte
        lda     $4B
        lsr     a               ; Check odd/even page boundary
        bcs     L08AC
        cmp     #$0A            ; Reached scan limit page $0A?
        beq     L08FF           ; Yes -> not found, jump to error handler ($093F)
        ldy     #$04            ; Reset low offset to 4 on new page
L08AC:  sty     $4A             ; Update scan ptr low byte ($4A.$4B)
        lda     $0902           ; Load signature reference from stage 2 header ($0902)
        and     #$0F            ; Low nibble = length/count
        tay
L08B4:  lda     ($4A),y         ; Compare candidate block against $0902+Y
        cmp     $0902,y
        bne     L0896           ; Mismatch -> continue scanning
        dey
        bpl     L08B4
        and     #$F0            ; Check high nibble equals $20
        cmp     #$20
        bne     L08FF           ; Mismatch -> error ($093F)
        ldy     #$10            ; Check marker byte $FF at offset +$10
        lda     ($4A),y
        cmp     #$FF
        bne     L08FF           ; Missing $FF marker -> error ($093F)
        iny                     ; Offset +$11: first target address low byte
        lda     ($4A),y
        sta     $46             ; $46.$47 low = first target address lo
        iny                     ; Offset +$12: first target address high byte
        lda     ($4A),y
        sta     $47             ; $46.$47 high = first target address hi
        lda     #$00
        sta     $4A             ; $4A.$4B = $1E00 (table of target low bytes)
        ldy     #$1E
        sty     $4B
        sty     $61             ; Reset buffer page to $1E ($1E00)
        iny                     ; Y = $1F
        sty     $4D             ; $4C.$4D = $1F00 (table of target high bytes)

; Load remaining ProDOS image segments using ($1E00+Y) lo and ($1F00+Y) hi tables
L08E3:  jsr     L0912           ; Read next block/segment
L08E6:  bcs     L08FF           ; Carry set -> I/O error, jump to $093F
        inc     $61             ; Advance buffer page by 2 (+$0200)
        inc     $61
        ldy     $4E             ; Index Y into $1E00 / $1F00 tables
        inc     $4E             ; Advance table index for next iteration
        lda     ($4A),y         ; Next target address low byte from $1E00+Y
        sta     $46
        lda     ($4C),y         ; Next target address high byte from $1F00+Y
        sta     $47
        ora     ($4A),y         ; Both low and high == 0 marks end of table
        bne     L08E3           ; Non-zero -> load next segment
        jmp     L2000           ; Start ProDOS at $2000

; ----------------------------------------------------------------------------
; Error exit: $4C followed by $3F $09 at start of stage 2 forms `JMP $093F`
L08FF:  .byte   $4C             ; 08FF 4C