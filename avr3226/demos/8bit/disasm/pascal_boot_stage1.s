; da65 V2.19 - Git 77b648461
; Created:    2026-12-13 21:02:14
; Input file: tmp.bin (Apple Pascal boot sector / stage-1 loader at $0801)
; Page:       1

        .setcpu "6502"

; ----------------------------------------------------------------------------
L090B           := $090B        ; Target in upper/next stage (referenced by branch at $08A0)
L092E           := $092E        ; Target in later code/data (referenced by branch at $08E0)
LC65C           := $C65C        ; Disk II 16-sector ROM entry to read a sector
LFBFD           := $FBFD        ; Monitor ROM character output routine
LFC24           := $FC24        ; Monitor ROM clear/newline/tab helper
LFFF8           := $FFF8        ; Indirect jump vector near top of memory ($FFF8-$FFF9)
; ----------------------------------------------------------------------------

; Entry from Disk II boot ROM ($C6F8 -> jmp L0801) with X = slot * 16
        cpx     #$60            ; 0801 E0 60      ; Expecting Slot 6 ($60). Note: da65 disassembled $0800 as
        beq     L0808           ; 0803 F0 03      ; part of $0801? Actually $0800 is sector count/buffer;
        jmp     L08E3           ; 0805 4C E3 08   ; if not slot 6 ($60), jump to error handler at $08E3

; ----------------------------------------------------------------------------
; Read extra boot sectors via Disk II ROM ($C65C)
L0808:  lda     $0800           ; 0808 AD 00 08   ; Check sector count / limit byte at $0800
        cmp     #$04            ; 080B C9 04      ; Compare with 4
        bcs     L0819           ; 080D B0 0A      ; If >= 4, done reading extra sectors -> $0819
        adc     #$02            ; 080F 69 02      ; Increment count by 2 (+ carry)
        sta     $0800           ; 0811 8D 00 08   ; Store updated target/count at $0800
        inc     $3D             ; 0814 E6 3D      ; Advance target sector index ($3D)
        jmp     LC65C           ; 0816 4C 5C C6   ; Read next sector using Disk II ROM routine

; ----------------------------------------------------------------------------
; Initialize search state and scan directory/memory for target name ($08D0)
L0819:  lda     #$00            ; 0819 A9 00      ; Clear A
        sta     $0478           ; 081B 8D 78 04   ; Clear screen/status location $0478
        lda     #$0A            ; 081E A9 0A      ; Outer retry/block counter = 10 ($0A)
        sta     $0E             ; 0820 85 0E      ; Save outer counter in zero page $0E

L0822:  lda     #$80            ; 0822 A9 80      ; High byte $80
        sta     $3F             ; 0824 85 3F      ; Set pointer/param $3F = $80
        sta     $11             ; 0826 85 11      ; Set scan pointer high byte ($11) = $80
        lda     #$00            ; 0828 A9 00      ; Low byte $00
        sta     $10             ; 082A 85 10      ; Set scan pointer low byte ($10) = $00 -> $8000
        lda     #$08            ; 082C A9 08      ; Param $02 = $08
        sta     $02             ; 082E 85 02      ; Store in zero page $02
        lda     #$02            ; 0830 A9 02      ; Param $0F = $02
        sta     $0F             ; 0832 85 0F      ; Store in zero page $0F
        lda     #$00            ; 0834 A9 00      ; A = 0
        jsr     L08FF           ; 0836 20 FF 08   ; Call disk/block load helper at $08FF

        ldx     #$4E            ; 0839 A2 4E      ; X = 78 ($4E) entries/records to check
L083B:  ldy     #$06            ; 083B A0 06      ; Y = 6 (start matching at offset 6)
L083D:  lda     ($10),y         ; 083D B1 10      ; Load byte from candidate record at ($10)+Y
        cmp     L08D0,y         ; 083F D9 D0 08   ; Compare against expected name table at $08D0+Y
        beq     L086B           ; 0842 F0 27      ; If byte matches, advance Y to check rest of name

        ; Advance ($10..$11) by $1A (26 bytes) to next entry
        clc                     ; 0844 18         ; Clear carry before addition
        lda     $10             ; 0845 A5 10      ; Low byte of pointer
        adc     #$1A            ; 0847 69 1A      ; Add $1A (26)
        sta     $10             ; 0849 85 10      ; Store new low byte
        bcc     L084F           ; 084B 90 02      ; Skip high-byte increment if no carry
        inc     $11             ; 084D E6 11      ; Increment high byte of pointer
L084F:  dex                     ; 084F CA         ; Decrement entry loop counter X
        bne     L083B           ; 0850 D0 E9      ; Loop while X != 0
        dec     $0E             ; 0852 C6 0E      ; Decrement outer counter ($0E)
        bne     L0822           ; 0854 D0 CC      ; Retry from $0822 while ($0E) != 0

        ; Match not found: print error message at $08C1 and halt
        jsr     L08F8           ; 0856 20 F8 08   ; Linefeed/cursor prep via $08F8
        lda     $C0E8           ; 0859 AD E8 C0   ; Softswitch access ($C0E8)
        ldx     #$00            ; 085C A2 00      ; Message index X = 0
L085E:  lda     L08C1,x         ; 085E BD C1 08   ; Load error message byte from $08C1+X
        jsr     LFBFD           ; 0861 20 FD FB   ; Print character via Monitor COUT1 ($FBFD)
        inx                     ; 0864 E8         ; Next character index
        cpx     #$15            ; 0865 E0 15      ; Printed all 21 ($15) characters?
        bne     L085E           ; 0867 D0 F5      ; Continue printing until X == $15
L0869:  beq     L0869           ; 0869 F0 FE      ; Halt forever (self-branch loop)

; Matched character Y in name table; continue comparing up to $13 (19) bytes
L086B:  iny                     ; 086B C8         ; Increment character index Y
        cpy     #$13            ; 086C C0 13      ; Reached end of name comparison ($13)?
        bne     L083D           ; 086E D0 CD      ; If not, compare next character

; Target found: arm Language Card write mode and load first upper-memory segment
        lda     $C081           ; 0870 AD 81 C0   ; Language Card read 1 ($C081: ROM read / RAM write sequence)
        lda     $C081           ; 0873 AD 81 C0   ; Language Card read 2 ($C081: arms RAM write enable)
        lda     #$D0            ; 0876 A9 D0      ; High byte $D0
        sta     $3F             ; 0878 85 3F      ; Set destination/param $3F = $D0
        lda     #$30            ; 087A A9 30      ; Value $30
        sta     $02             ; 087C 85 02      ; Store in $02
        ldy     #$00            ; 087E A0 00      ; Y = 0
        lda     ($10),y         ; 0880 B1 10      ; Read start block/param byte 0 from matched entry
        sta     $0F             ; 0882 85 0F      ; Store in $0F
        iny                     ; 0884 C8         ; Y = 1
        lda     ($10),y         ; 0885 B1 10      ; Read byte 1 from matched entry into A
        jsr     L08FF           ; 0887 20 FF 08   ; Load segment into Language Card RAM

; Switch Language Card bank/mode ($C089) and load second segment
        lda     $C089           ; 088A AD 89 C0   ; Select Language Card bank 1 / control ($C089)
        lda     #$D0            ; 088D A9 D0      ; $3F = $D0
        sta     $3F             ; 088F 85 3F      ; Store $D0
        lda     #$10            ; 0891 A9 10      ; $02 = $10
        sta     $02             ; 0893 85 02      ; Store $10
        ldy     #$00            ; 0895 A0 00      ; Y = 0
        lda     ($10),y         ; 0897 B1 10      ; Read byte 0 from matched entry
        clc                     ; 0899 18         ; Clear carry
        adc     #$18            ; 089A 69 18      ; Offset block/sector by +$18 (24)
        sta     $0F             ; 089C 85 0F      ; Store updated value in $0F
        iny                     ; 089E C8         ; Y = 1
        .byte   $B1             ; 089F B1         ; Note: da65 stopped disassembling mid-instruction here;
L08A0:  bpl     L090B           ; 08A0 10 69      ; $B1 $10 is `lda ($10),y` and $69 is operand of `adc`!
        brk                     ; 08A2 00         ; (Disassembly misalignment artifact from split byte)
        jsr     L08FF           ; 08A3 20 FF 08   ; Load second segment via $08FF
        lda     $C080           ; 08A6 AD 80 C0   ; Switch LC to READ=RAM, WRITE-PROTECT ($C080)
        jmp     (LFFF8)         ; 08A9 6C F8 FF   ; Jump indirectly through $FFF8-$FFF9 to start Pascal

; ----------------------------------------------------------------------------
; High-ASCII text / data tables embedded in stage-1 sector ($08AC-$08E2)
L08AC:  cmp     $D3D5           ; 08AC CD D5 D3   ; High-ASCII string bytes ("US..." / error text)
        .byte   $D4             ; 08AF D4
        ldy     #$C2            ; 08B0 A0 C2
        .byte   $CF             ; 08B2 CF
        .byte   $CF             ; 08B3 CF
        .byte   $D4             ; 08B4 D4
        ldy     #$C6            ; 08B5 A0 C6
        .byte   $D2             ; 08B7 D2
        .byte   $CF                             ; 08B8 CF
        cmp     $D3A0           ; 08B9 CD A0 D3
        cpy     $D4CF           ; 08BC CC CF D4
        ldy     #$B6            ; 08BF A0 B6
L08C1:  dec     $A0CF           ; 08C1 CE CF A0   ; 21-byte high-ASCII message printed on boot error ($085E)
        dec     $C9             ; 08C4 C6 C9
        cpy     $A0C5           ; 08C6 CC C5 A0
        .byte   $D3             ; 08C9 D3
        cmp     $D4D3,y         ; 08CA D9 D3 D4
        cmp     $CD             ; 08CD C5 CD
        .byte   $AE             ; 08CF AE
L08D0:  cmp     ($D0,x)         ; 08D0 C1 D0      ; Target filename string ("SYSTEM.APPLE" / Pascal boot file)
        bne     L08A0           ; 08D2 D0 CC
        cmp     $A0             ; 08D4 C5 A0
        .byte   $0C             ; 08D6 0C
        .byte   $53             ; 08D7 53
        eor     $5453,y         ; 08D8 59 53 54
        eor     $4D             ; 08DB 45 4D
        rol     $5041           ; 08DD 2E 41 50
        bvc     L092E           ; 08E0 50 4C
        .byte   $45             ; 08E2 45

; Non-slot-6 fallback error routine
L08E3:  lda     $C088,x         ; 08E3 BD 88 C0   ; Touch LC bank 2 / softswitch with slot offset X
        jsr     L08F8           ; 08E6 20 F8 08   ; Linefeed/cursor prep
        ldx     #$00            ; 08E9 A2 00      ; Index = 0
L08EB:  lda     L08AC,x         ; 08EB BD AC 08   ; Load message byte from $08AC+X
        jsr     LFBFD           ; 08EE 20 FD FB   ; Print character via Monitor COUT1
        inx                     ; 08F1 E8         ; Increment index
        cpx     #$15            ; 08F2 E0 15      ; Loop for 21 ($15) bytes
        bne     L08EB           ; 08F4 D0 F5      ; Continue until done
L08F6:  beq     L08F6           ; 08F6 F0 FE      ; Halt forever

; Helper to emit LF ($0A) via Monitor LFC24
L08F8:  lda     #$0A            ; 08F8 A9 0A      ; Load LF ($0A)
        jmp     LFC24           ; 08FA 4C 24 FC   ; Jump to Monitor routine at $FC24

; ----------------------------------------------------------------------------
        nop                     ; 08FD EA         ; Padding
        nop                     ; 08FE EA         ; Padding
L08FF:  lsr     a               ; 08FF 4A         ; Entry of block/sector loader helper (continues past $08FF)
